// SPDX-License-Identifier: AGPL-3.0-or-later
// Un moteur qui tourne ailleurs : le gros ordinateur calcule, le portable affiche. SSH porte
// déjà l'UCI d'une machine à l'autre, chiffré et avec les clés de l'utilisateur ; il suffit
// donc d'un petit lanceur que Trait64 démarre comme n'importe quel moteur.
#include "controller.h"
#include <QDir>
#include <QRegularExpression>
#include <QSaveFile>

bool Controller::addRemoteEngine(const QString &host, const QString &command, int threads, int hash) {
    try {
        // Les deux champs finissent dans une ligne de commande : rien que des noms et des
        // chemins, ni guillemets, ni point-virgule, ni option déguisée en nom d'ordinateur.
        static const QRegularExpression machine("^(?:[A-Za-z0-9_][A-Za-z0-9._-]*@)?([A-Za-z0-9][A-Za-z0-9._-]*)(?::([0-9]{1,5}))?$"),
            program("^[A-Za-z0-9_./~][A-Za-z0-9_./~ :\\\\+-]*$");
        const auto place = machine.match(host.trimmed());
        const auto engine = command.trimmed().isEmpty() ? QString("stockfish") : command.trimmed();
        if (!place.hasMatch())
            throw std::runtime_error(tr("Indiquez l’ordinateur comme pour SSH : nom@adresse, ou nom@adresse:port.").toStdString());
        if (!program.match(engine).hasMatch())
            throw std::runtime_error(tr("Indiquez le chemin du moteur sur l’autre ordinateur, sans guillemets.").toStdString());
        const auto port = place.captured(2);
        const auto target = host.trimmed().section(':', 0, 0);
        const QDir folder(dataPath_ + "/moteurs-distants");
        if (!folder.mkpath("."))
            throw std::runtime_error("Dossier des moteurs inaccessible.");
        // BatchMode : sans clé, SSH échoue aussitôt au lieu d'attendre un mot de passe que
        // personne ne verrait.
        const auto options = QString("-T -o BatchMode=yes -o ConnectTimeout=4 -o ServerAliveInterval=15") +
                             (port.isEmpty() ? QString() : " -p " + port);
        const auto name = target + "-" + QString(engine).replace(QRegularExpression("[^A-Za-z0-9.-]+"), "-");
#ifdef Q_OS_WIN
        const auto path = folder.filePath(name + ".cmd");
        const auto script = QString("@ssh %1 %2 \"%3\"\r\n").arg(options, target, engine);
#else
        const auto path = folder.filePath(name + ".sh");
        const auto script = QString("#!/bin/sh\nexec ssh %1 %2 '%3'\n").arg(options, target, engine);
#endif
        QSaveFile file(path);
        const auto bytes = script.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit() ||
            !QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner))
            throw std::runtime_error(file.errorString().toStdString());
        auto profiles = settings_.value("engineProfiles").toList();
        profiles.removeIf([&](const QVariant &profile) { return profile.toMap()["enginePath"] == path; });
        profiles << QVariantMap{{"name", engine.section('/', -1) + " — " + target},
                                {"enginePath", path},
                                {"threads", std::clamp(threads, 1, 1024)},
                                {"hash", std::clamp(hash, 16, 4096)},
                                {"multiPV", 3},
                                {"skill", 20},
                                {"moveTime", 1000},
                                {"analysisDepth", 0},
                                {"syzygyPath", ""},
                                {"uciOptions", QVariantMap()}};
        settings_.setValue("engineProfiles", profiles);
        emit preferencesChanged();
        emit message(tr("Moteur ajouté à vos profils. Chargez-le, puis lancez l’analyse pour vérifier la connexion."));
        return true;
    } catch (const std::exception &e) {
        fail(e);
        return false;
    }
}
