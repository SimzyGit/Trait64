// SPDX-License-Identifier: AGPL-3.0-or-later
// Choisir parmi les moteurs installés : celui de l'analyse affichée, et celui des bilans, qui
// peut être un autre. Une clé désigne un profil (« p: » et son nom) ou un programme (« f: » et
// son chemin) : un rang changerait dès qu'un profil est retiré.
#include "controller.h"
#include <QFileInfo>
#include <QSet>

namespace {
bool runs(const QString &path) { return QFileInfo(path).isExecutable(); }
QString realPath(const QString &path) { return QFileInfo(path).canonicalFilePath(); }
QString engineTitle(const QString &path) {
    auto name = QFileInfo(path).fileName();
    if (name.endsWith(".exe", Qt::CaseInsensitive))
        name.chop(4);
    if (name.startsWith("lib") && name.endsWith(".so"))
        name = name.mid(3, name.size() - 6);
    return name.left(1).toUpper() + name.mid(1);
}
// Relue du fichier de réglages, une option « 1500 » est un texte et non plus un nombre.
bool sameOptions(const QVariantMap &a, const QVariantMap &b) {
    if (a.size() != b.size())
        return false;
    for (auto it = a.cbegin(); it != a.cend(); ++it)
        if (!b.contains(it.key()) || b[it.key()].toString() != it.value().toString())
            return false;
    return true;
}
} // namespace

const QStringList &Controller::foundEngines() const {
    // Les dossiers du système ne changent guère : une recherche par lancement suffit.
    if (!foundEngines_)
        foundEngines_ = detectEngines(false);
    return *foundEngines_;
}
QVariantList Controller::engineChoices() const {
    const auto current = realPath(settings_.value("enginePath").toString());
    const auto options = settings_.value("uciOptions").toMap();
    QVariantList list;
    const auto remote = [&](const QString &path) { return path.startsWith(dataPath_ + "/moteurs-distants/"); };
    QSet<QString> files, names;
    int chosen = -1;
    bool exact = false;
    const auto add = [&](const QString &key, const QString &name, const QString &file, bool same) {
        const auto path = realPath(file);
        if (path == current && !exact && (chosen < 0 || same)) {
            chosen = int(list.size());
            exact = same;
        }
        files.insert(path);
        list << QVariantMap{{"key", key}, {"name", name}, {"path", file}, {"saved", key.startsWith("p:")},
                            {"remote", remote(file)}, {"current", false}};
    };
    for (const auto &value : settings_.value("engineProfiles").toList()) {
        const auto profile = value.toMap();
        const auto name = profile["name"].toString(), path = profile["enginePath"].toString();
        if (names.contains(name) || !runs(path))
            continue;
        names.insert(name);
        add("p:" + name, name, path, sameOptions(profile["uciOptions"].toMap(), options));
    }
    for (const auto &path : QStringList(settings_.value("enginePath").toString()) + foundEngines())
        if (runs(path) && !files.contains(realPath(path)))
            add("f:" + path, engineTitle(path), path, true);
    if (chosen >= 0) {
        auto entry = list[chosen].toMap();
        entry["current"] = true;
        list[chosen] = entry;
    }
    return list;
}
// Les réglages que désigne une clé ; ceux de l'analyse si elle est vide ou ne mène plus à rien.
QVariantMap Controller::engineSetup(const QString &key) const {
    QVariantMap own;
    for (const auto &name : QStringList{"enginePath", "multiPV", "syzygyPath", "uciOptions"})
        if (settings_.contains(name))
            own[name] = settings_.value(name);
    own["threads"] = engineThreads();
    own["hash"] = engineHashMb();
    const auto remote = [&](const QString &path) { return path.startsWith(dataPath_ + "/moteurs-distants/"); };
    if (key.startsWith("p:")) {
        for (const auto &value : settings_.value("engineProfiles").toList()) {
            auto profile = value.toMap();
            const auto path = profile["enginePath"].toString();
            if (profile["name"].toString() != key.mid(2) || !runs(path))
                continue;
            // L'effort demandé à cet ordinateur vaut pour tous ses moteurs ; un moteur distant
            // garde les fils de sa propre machine.
            if (!remote(path)) {
                profile["threads"] = std::min(profile.value("threads", own["threads"]).toInt(), engineThreads());
                profile["hash"] = std::min(profile.value("hash", own["hash"]).toInt(), engineHashMb());
            }
            return profile;
        }
    } else if (const auto path = key.mid(2); key.startsWith("f:") && runs(path) && realPath(path) != realPath(own["enginePath"].toString())) {
        own["enginePath"] = path;
        own.remove("uciOptions");
    }
    return own;
}
void Controller::useEngine(const QString &key) {
    if (trainingActive() || playing_)
        return;
    const auto wanted = engineSetup(key);
    const auto path = wanted["enginePath"].toString();
    if (!runs(path)) {
        emit message(tr("Choisissez un moteur UCI dans les paramètres."), true);
        return;
    }
    keepCurrentEngine();
    setPreference("enginePath", path); // efface les options de l'ancien moteur
    settings_.setValue("uciOptions", wanted["uciOptions"].toMap());
    if (const auto tables = wanted["syzygyPath"].toString(); !tables.isEmpty())
        setPreference("syzygyPath", tables);
    emit preferencesChanged();
    forgetEngineLines();
    startEngine();
    emit engineChanged();
}
// Un moteur choisi dans ses fichiers s'ajoute aux autres : celui d'avant reste dans la liste.
void Controller::addEngineFile(const QString &url) {
    keepCurrentEngine();
    setPreference("enginePath", url);
}
// Un moteur réglé à la main, sans profil, disparaîtrait de la liste dès qu'on en choisit un autre.
void Controller::keepCurrentEngine() {
    const auto path = settings_.value("enginePath").toString();
    const auto options = settings_.value("uciOptions").toMap();
    if (!runs(path) || (options.isEmpty() && foundEngines().contains(path)))
        return;
    QSet<QString> names;
    for (const auto &value : settings_.value("engineProfiles").toList()) {
        const auto profile = value.toMap();
        if (realPath(profile["enginePath"].toString()) == realPath(path) && sameOptions(profile["uciOptions"].toMap(), options))
            return;
        names.insert(profile["name"].toString());
    }
    const auto title = engineTitle(path).left(70);
    auto name = title;
    for (int i = 2; names.contains(name); ++i)
        name = title + " " + QString::number(i);
    saveEngineProfile(name);
}
QString Controller::renameEngine(const QString &key, const QString &name) {
    const auto wanted = name.simplified().left(80);
    if (wanted.isEmpty())
        return tr("Donnez un nom à ce moteur.");
    auto list = settings_.value("engineProfiles").toList();
    int found = -1;
    for (int i = 0; i < list.size(); ++i) {
        const auto profile = list[i].toMap();
        if (key == "p:" + profile["name"].toString())
            found = i;
        else if (profile["name"].toString() == wanted)
            return tr("Un autre moteur porte déjà ce nom.");
    }
    if (found < 0) {
        const auto path = key.mid(2);
        if (!key.startsWith("f:") || !runs(path))
            return tr("Ce moteur n’est plus là.");
        auto profile = engineSetup(key);
        profile["name"] = wanted;
        found = int(list.size());
        list << profile;
    } else {
        auto profile = list[found].toMap();
        profile["name"] = wanted;
        list[found] = profile;
    }
    settings_.setValue("engineProfiles", list);
    for (const auto &role : {"reviewEngine", "playEngine"})
        if (settings_.value(role).toString() == key)
            settings_.setValue(role, "p:" + wanted);
    emit preferencesChanged();
    return {};
}
void Controller::forgetEngine(const QString &key) {
    const auto list = settings_.value("engineProfiles").toList();
    for (int i = 0; i < list.size(); ++i)
        if (key == "p:" + list[i].toMap()["name"].toString()) {
            for (const auto &role : {"reviewEngine", "playEngine"})
                if (settings_.value(role).toString() == key)
                    settings_.remove(role);
            removeEngineProfile(i);
            return;
        }
}
void Controller::measureEngine(const QString &key) {
    stopMeasure();
    const auto setup = engineSetup(key);
    speed_ = {{"key", key}, {"running", true}, {"rows", QVariantList()}, {"best", 0}};
    if (reviewing_ || analysisQueue_.state()["running"].toBool() || playing_) {
        speed_["running"] = false;
        speed_["error"] = tr("Un autre calcul est en cours : la mesure serait fausse.");
        emit engineSpeedChanged();
        return;
    }
    if (analysis_)
        toggleAnalysis();
    // Un moteur distant garde les fils de sa machine : il n'y a qu'une mesure à faire.
    if (setup["enginePath"].toString().startsWith(dataPath_ + "/moteurs-distants/"))
        speedLeft_ = {setup["threads"].toInt()};
    else {
        const int cores = std::max(1, int(std::thread::hardware_concurrency()));
        speedLeft_ = {1};
        for (const int count : {cores / 4, cores / 2, cores - 1})
            if (count > speedLeft_.last())
                speedLeft_ << std::min(count, 32);
    }
    emit engineSpeedChanged();
    nextMeasure();
}
void Controller::stopMeasure() {
    speedLeft_.clear();
    gauge_.shutdown();
    if (speed_.value("running").toBool()) {
        speed_["running"] = false;
        emit engineSpeedChanged();
    }
}
void Controller::nextMeasure() {
    if (speedLeft_.isEmpty()) {
        gauge_.shutdown();
        // Plus de fils ne se justifient que s'ils rapportent : 10 % au moins.
        double best = 0;
        for (const auto &value : speed_.value("rows").toList()) {
            const auto row = value.toMap();
            if (row["nps"].toDouble() > best * 1.1) {
                best = row["nps"].toDouble();
                speed_["best"] = row["threads"];
            }
        }
        speed_["running"] = false;
        emit engineSpeedChanged();
        return;
    }
    const auto setup = engineSetup(speed_.value("key").toString());
    auto options = setup["uciOptions"].toMap();
    options["UCI_LimitStrength"] = false;
    gauge_.start(setup["enginePath"].toString(), speedLeft_.first(), setup["hash"].toInt(), 1, 20, {}, options);
    // Un milieu de partie ordinaire : ni mat proche, ni finale vite lue dans les tables.
    const QString fen = "r1bq1rk1/pp2bppp/2n1pn2/2pp4/3P1B2/2PBPN2/PP1N1PPP/R2QK2R w KQ - 0 8";
    gauge_.analyse(fen, "position fen " + fen, true, 2500);
}
