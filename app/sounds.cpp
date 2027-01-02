// SPDX-License-Identifier: AGPL-3.0-or-later
// Aucune bibliothèque audio embarquée : Qt Multimedia amenait FFmpeg, GStreamer et des
// dizaines de mégaoctets pour quelques bruits de bois. Chaque système sait jouer un court
// fichier WAV ; on s'en sert. Sous Linux, le client PulseAudio vit dans un module à part,
// chargé au premier coup : un système qui ne l'a pas démarre quand même, muet.
#include "sounds.h"
#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#ifdef Q_OS_WIN
// windows.h d'abord : mmsystem.h en dépend. La ligne vide garde cet ordre au formatage.
#include <windows.h>

#include <mmsystem.h>
#elif defined(Q_OS_MACOS)
#include <AudioToolbox/AudioToolbox.h>
#include <QStandardPaths>
#include <atomic>
#include <thread>
#else
#include <QCoreApplication>
#include <QLibrary>
#endif

namespace t64 {
BoardSound soundFor(std::string_view san) {
    if (san.find('#') != std::string_view::npos)
        return BoardSound::Mate;
    if (san.find('+') != std::string_view::npos)
        return BoardSound::Check;
    if (san.find('=') != std::string_view::npos)
        return BoardSound::Promote;
    if (san.rfind("O-O", 0) == 0)
        return BoardSound::Castle;
    return san.find('x') != std::string_view::npos ? BoardSound::Capture : BoardSound::Move;
}
QStringList soundThemes() {
    return {"bois",        "feutre",        "clic",        "marbre",           "retro",
            "club",        "verre",         "lichess-sfx", "lichess-piano",    "lichess-nes",
            "lichess-futuriste", "pychess", "xboard"};
}
namespace {
const char *const names[] = {"move", "capture", "check", "castle", "promote", "mate"};
// Dans un dossier personnel, les noms acceptés pour chaque son, dans l'ordre : ceux de
// Trait64, puis ceux de Lichess (« Move », « Checkmate ») et de Chess.com (« move-self »,
// « move-check », « game-end »), puis un son voisin. Les sons standard de Lichess et ceux
// de Chess.com ne sont pas libres : on ne les livre pas, l'utilisateur pose les siens.
const QStringList aliases[] = {{"move", "move-self"},
                               {"capture"},
                               {"check", "move-check", "move", "move-self"},
                               {"castle", "move", "move-self"},
                               {"promote", "promotion", "move", "move-self"},
                               {"mate", "checkmate", "game-end", "victory", "check", "move-check"}};
// Un MP3 (les jeux de Lichess et de Chess.com sont en MP3) décodé en WAV PCM 16 bits.
QByteArray mp3ToWav(const QByteArray &mp3) {
    mp3dec_t decoder;
    mp3dec_init(&decoder);
    mp3dec_frame_info_t info{};
    std::array<mp3d_sample_t, MINIMP3_MAX_SAMPLES_PER_FRAME> frame{};
    QByteArray pcm;
    int channels = 0, rate = 0;
    const auto *data = reinterpret_cast<const uint8_t *>(mp3.constData());
    for (qsizetype at = 0; at < mp3.size();) {
        const int samples = mp3dec_decode_frame(&decoder, data + at, int(mp3.size() - at), frame.data(), &info);
        if (info.frame_bytes <= 0)
            break;
        at += info.frame_bytes;
        if (samples <= 0)
            continue;
        if (!channels) {
            channels = info.channels;
            rate = info.hz;
        }
        if (info.channels != channels)
            continue;
        pcm.append(reinterpret_cast<const char *>(frame.data()), qsizetype(samples) * channels * 2);
    }
    if (pcm.isEmpty() || channels < 1 || rate < 8000)
        return {};
    QByteArray wav;
    const auto put32 = [&](quint32 v) { wav.append(reinterpret_cast<const char *>(&v), 4); };
    const auto put16 = [&](quint16 v) { wav.append(reinterpret_cast<const char *>(&v), 2); };
    wav.append("RIFF");
    put32(quint32(36 + pcm.size()));
    wav.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(quint16(channels));
    put32(quint32(rate));
    put32(quint32(rate * channels * 2));
    put16(quint16(channels * 2));
    put16(16);
    wav.append("data");
    put32(quint32(pcm.size()));
    return wav + pcm;
}
// Un WAV PCM 16 bits : le seul que scaled() sache régler et que tous les systèmes jouent.
bool pcm16(const QByteArray &wav) {
    if (wav.size() < 44 || !wav.startsWith("RIFF") || wav.mid(8, 4) != "WAVE")
        return false;
    for (qsizetype at = 12; at + 8 <= wav.size();) {
        quint32 length = 0;
        std::memcpy(&length, wav.constData() + at + 4, 4);
        if (std::memcmp(wav.constData() + at, "fmt ", 4) == 0 && length >= 16 && at + 24 <= wav.size()) {
            quint16 format = 0, bits = 0;
            std::memcpy(&format, wav.constData() + at + 8, 2);
            std::memcpy(&bits, wav.constData() + at + 22, 2);
            return format == 1 && bits == 16;
        }
        at += 8 + qsizetype(length + (length & 1));
    }
    return false;
}
// Le fichier d'un son dans un dossier choisi par l'utilisateur, ou rien.
QByteArray customClip(const QString &folder, BoardSound sound) {
    const QDir dir(folder);
    const auto files = dir.entryList({"*.wav", "*.WAV", "*.mp3", "*.MP3"}, QDir::Files);
    for (const auto &name : aliases[int(sound)])
        for (const auto &file : files)
            if (QFileInfo(file).completeBaseName().compare(name, Qt::CaseInsensitive) == 0) {
                QFile in(dir.filePath(file));
                // Un bruit de coup tient en quelques centaines de kilo-octets.
                if (in.size() > 4 * 1024 * 1024 || !in.open(QIODevice::ReadOnly))
                    continue;
                auto bytes = in.readAll();
                if (QFileInfo(file).suffix().compare("mp3", Qt::CaseInsensitive) == 0)
                    bytes = mp3ToWav(bytes);
                if (pcm16(bytes))
                    return bytes;
            }
    return {};
}
// Les échantillons PCM 16 bits du bloc « data », multipliés par volume / 100.
QByteArray scaled(QByteArray wav, int volume) {
    if (volume >= 100 || wav.size() < 12)
        return wav;
    for (qsizetype at = 12; at + 8 <= wav.size();) {
        quint32 length = 0;
        std::memcpy(&length, wav.constData() + at + 4, 4);
        const qsizetype body = at + 8;
        if (qsizetype(length) > wav.size() - body)
            break;
        if (std::memcmp(wav.constData() + at, "data", 4) == 0) {
            auto *samples = reinterpret_cast<qint16 *>(wav.data() + body);
            for (qsizetype i = 0; i < qsizetype(length) / 2; ++i)
                samples[i] = qint16(samples[i] * volume / 100);
            break;
        }
        at = body + qsizetype(length + (length & 1));
    }
    return wav;
}

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
// Le module PulseAudio, cherché à côté de l'exécutable ou dans lib/trait64.
QFunctionPointer soundModule(const char *symbol) {
    static QLibrary *module = []() -> QLibrary * {
        const auto here = QCoreApplication::applicationDirPath();
        for (const auto &folder : {here, here + "/../lib/trait64", here + "/../lib"}) {
            auto *candidate = new QLibrary(folder + "/t64sound");
            if (candidate->load())
                return candidate;
            delete candidate;
        }
        return nullptr;
    }();
    return module ? module->resolve(symbol) : nullptr;
}
#endif
} // namespace

QByteArray soundClip(BoardSound sound, const QString &theme, int volume) {
    // Lus une fois et gardés : PlaySound et PulseAudio lisent la mémoire pendant que le
    // son joue. Une entrée par jeu, son et volume ; il n'y en a jamais qu'une poignée.
    static QHash<QString, QByteArray> cache;
    // Un chemin absolu désigne un dossier de sons personnels : relu à chaque modification,
    // et complété par le bois pour ce qui manque.
    const bool custom = QDir::isAbsolutePath(theme) && !theme.startsWith(':');
    const auto chosen = custom || soundThemes().contains(theme) ? theme : QStringLiteral("bois");
    const int level = std::clamp(volume, 0, 100);
    const auto stamp = custom ? QFileInfo(theme).lastModified().toMSecsSinceEpoch() : 0;
    const auto key = QString("%1/%2/%3/%4").arg(chosen, names[int(sound)]).arg(level).arg(stamp);
    if (const auto found = cache.constFind(key); found != cache.cend())
        return *found;
    auto wav = custom ? customClip(chosen, sound) : QByteArray();
    if (wav.isEmpty()) {
        QFile file(QString(":/assets/sounds/%1/%2.wav").arg(custom ? "bois" : chosen, names[int(sound)]));
        if (file.open(QIODevice::ReadOnly))
            wav = file.readAll();
    }
    const auto clip = scaled(std::move(wav), level);
    cache.insert(key, clip);
    return clip;
}

bool playSound(BoardSound sound, const QString &theme, int volume) {
    // Sans écran il n'y a personne pour entendre, et pas toujours de carte son.
    if (QGuiApplication::platformName() == "offscreen" || volume <= 0)
        return false;
    const auto clip = soundClip(sound, theme, volume);
    if (clip.isEmpty())
        return false;
#ifdef Q_OS_WIN
    // Le cache garde ces octets en vie : PlaySound les lit pendant qu'il joue.
    return PlaySoundA(clip.constData(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#elif defined(Q_OS_MACOS)
    // AudioToolbox ne joue qu'un fichier : chaque son, à chaque volume, est posé une fois
    // dans le cache, sous l'empreinte de ses octets (un dossier personnel a des « / »).
    static QHash<QString, SystemSoundID> ids;
    const auto key = QString::number(qHash(clip), 16);
    auto id = ids.value(key, 0);
    if (!id) {
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/sounds";
        QDir().mkpath(folder);
        const auto path = QString("%1/%2.wav").arg(folder, key);
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.write(clip);
        file.close();
        const auto bytes = path.toUtf8();
        if (auto url = CFURLCreateFromFileSystemRepresentation(
                nullptr, reinterpret_cast<const UInt8 *>(bytes.constData()), bytes.size(), false)) {
            AudioServicesCreateSystemSoundID(url, &id);
            CFRelease(url);
        }
        ids.insert(key, id);
    }
    if (!id)
        return false;
    AudioServicesPlaySystemSound(id);
    return true;
#else
    using Play = void (*)(const char *, int);
    static const auto play = reinterpret_cast<Play>(soundModule("t64_sound_play"));
    if (play)
        play(clip.constData(), int(clip.size()));
    return play != nullptr;
#endif
}

bool recordAudio(int rate, const std::function<bool(const char *, int)> &chunk) {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    const int bytes = rate / 10 * 2; // un dixième de seconde
#endif
#ifdef Q_OS_WIN
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, DWORD(rate), DWORD(rate * 2), 2, 16, 0};
    HWAVEIN input = nullptr;
    if (!event || waveInOpen(&input, WAVE_MAPPER, &format, DWORD_PTR(event), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        if (event)
            CloseHandle(event);
        return false;
    }
    // Trois tampons tournent : pendant qu'on lit l'un, Windows remplit les autres.
    std::array<std::vector<char>, 3> buffers;
    std::array<WAVEHDR, 3> headers{};
    for (std::size_t i = 0; i < headers.size(); ++i) {
        buffers[i].resize(bytes);
        headers[i].lpData = buffers[i].data();
        headers[i].dwBufferLength = DWORD(bytes);
        waveInPrepareHeader(input, &headers[i], sizeof(WAVEHDR));
        waveInAddBuffer(input, &headers[i], sizeof(WAVEHDR));
    }
    waveInStart(input);
    for (bool going = true; going;) {
        WaitForSingleObject(event, 500);
        for (auto &header : headers)
            if (going && (header.dwFlags & WHDR_DONE)) {
                going = chunk(header.lpData, int(header.dwBytesRecorded));
                header.dwFlags &= ~DWORD(WHDR_DONE);
                waveInAddBuffer(input, &header, sizeof(WAVEHDR));
            }
    }
    waveInReset(input);
    for (auto &header : headers)
        waveInUnprepareHeader(input, &header, sizeof(WAVEHDR));
    waveInClose(input);
    CloseHandle(event);
    return true;
#elif defined(Q_OS_MACOS)
    struct Capture {
        const std::function<bool(const char *, int)> *chunk;
        std::atomic_bool going{true};
    } capture{&chunk};
    AudioStreamBasicDescription format{};
    format.mSampleRate = rate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    format.mBytesPerPacket = format.mBytesPerFrame = 2;
    format.mFramesPerPacket = format.mChannelsPerFrame = 1;
    format.mBitsPerChannel = 16;
    // Sans boucle d'événements donnée, AudioToolbox rappelle depuis son propre fil.
    const auto callback = [](void *user, AudioQueueRef queue, AudioQueueBufferRef buffer, const AudioTimeStamp *,
                             UInt32, const AudioStreamPacketDescription *) {
        auto *c = static_cast<Capture *>(user);
        if (c->going && !(*c->chunk)(static_cast<const char *>(buffer->mAudioData), int(buffer->mAudioDataByteSize)))
            c->going = false;
        if (c->going)
            AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
    };
    AudioQueueRef queue = nullptr;
    if (AudioQueueNewInput(&format, callback, &capture, nullptr, nullptr, 0, &queue) != noErr)
        return false;
    for (int i = 0; i < 3; ++i) {
        AudioQueueBufferRef buffer = nullptr;
        if (AudioQueueAllocateBuffer(queue, UInt32(bytes), &buffer) == noErr)
            AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
    }
    if (AudioQueueStart(queue, nullptr) != noErr) {
        AudioQueueDispose(queue, true);
        return false;
    }
    while (capture.going)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    AudioQueueStop(queue, true);
    AudioQueueDispose(queue, true);
    return true;
#else
    using Record = int (*)(int, int (*)(const char *, int, void *), void *);
    static const auto record = reinterpret_cast<Record>(soundModule("t64_sound_record"));
    const auto forward = [](const char *data, int size, void *user) {
        return int((*static_cast<const std::function<bool(const char *, int)> *>(user))(data, size));
    };
    return record && record(rate, forward, const_cast<void *>(static_cast<const void *>(&chunk)));
#endif
}

bool playAudio(int rate, const std::function<bool(char *, int)> &fill) {
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    const int bytes = rate / 10 * 2;
#endif
#ifdef Q_OS_WIN
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, DWORD(rate), DWORD(rate * 2), 2, 16, 0};
    HWAVEOUT output = nullptr;
    if (!event || waveOutOpen(&output, WAVE_MAPPER, &format, DWORD_PTR(event), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        if (event)
            CloseHandle(event);
        return false;
    }
    std::array<std::vector<char>, 3> buffers;
    std::array<WAVEHDR, 3> headers{};
    bool going = true;
    for (std::size_t i = 0; i < headers.size(); ++i) {
        buffers[i].resize(bytes);
        headers[i].lpData = buffers[i].data();
        headers[i].dwBufferLength = DWORD(bytes);
        waveOutPrepareHeader(output, &headers[i], sizeof(WAVEHDR));
        going = going && fill(buffers[i].data(), bytes);
        waveOutWrite(output, &headers[i], sizeof(WAVEHDR));
    }
    while (going) {
        WaitForSingleObject(event, 500);
        for (auto &header : headers)
            if (going && (header.dwFlags & WHDR_DONE)) {
                going = fill(header.lpData, bytes);
                waveOutWrite(output, &header, sizeof(WAVEHDR));
            }
    }
    waveOutReset(output);
    for (auto &header : headers)
        waveOutUnprepareHeader(output, &header, sizeof(WAVEHDR));
    waveOutClose(output);
    CloseHandle(event);
    return true;
#elif defined(Q_OS_MACOS)
    struct Playing {
        const std::function<bool(char *, int)> *fill;
        int bytes;
        std::atomic_bool going{true};
    } playing{&fill, bytes};
    AudioStreamBasicDescription format{};
    format.mSampleRate = rate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kLinearPCMFormatFlagIsPacked;
    format.mBytesPerPacket = format.mBytesPerFrame = 2;
    format.mFramesPerPacket = format.mChannelsPerFrame = 1;
    format.mBitsPerChannel = 16;
    const AudioQueueOutputCallback callback = [](void *user, AudioQueueRef queue, AudioQueueBufferRef buffer) {
        auto *p = static_cast<Playing *>(user);
        if (p->going && !(*p->fill)(static_cast<char *>(buffer->mAudioData), p->bytes))
            p->going = false;
        buffer->mAudioDataByteSize = UInt32(p->bytes);
        if (p->going)
            AudioQueueEnqueueBuffer(queue, buffer, 0, nullptr);
    };
    AudioQueueRef queue = nullptr;
    if (AudioQueueNewOutput(&format, callback, &playing, nullptr, nullptr, 0, &queue) != noErr)
        return false;
    for (int i = 0; i < 3; ++i) {
        AudioQueueBufferRef buffer = nullptr;
        if (AudioQueueAllocateBuffer(queue, UInt32(bytes), &buffer) == noErr)
            callback(&playing, queue, buffer);
    }
    if (AudioQueueStart(queue, nullptr) != noErr) {
        AudioQueueDispose(queue, true);
        return false;
    }
    while (playing.going)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    AudioQueueStop(queue, true);
    AudioQueueDispose(queue, true);
    return true;
#else
    using Stream = int (*)(int, int (*)(char *, int, void *), void *);
    static const auto stream = reinterpret_cast<Stream>(soundModule("t64_sound_stream"));
    const auto forward = [](char *data, int size, void *user) {
        return int((*static_cast<const std::function<bool(char *, int)> *>(user))(data, size));
    };
    return stream && stream(rate, forward, const_cast<void *>(static_cast<const void *>(&fill)));
#endif
}
} // namespace t64
