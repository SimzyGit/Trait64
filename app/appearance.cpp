// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "hardware.h"
#include "scheduling.h"
#include "sounds.h"
#include <limits>
#include <QQuickItem>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QQmlEngine>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <thread>

void Controller::unleashEngineOnce() {
    // Les anciens réglages par défaut bridaient le moteur : profondeur 24, table de
    // 4 Go au plus. Ils ont été écrits tels quels dans les préférences et dans les
    // profils de moteur ; un nouveau défaut ne les atteindrait pas. On relève, une
    // seule fois, ceux qui valent encore exactement l'ancien défaut — un réglage que
    // l'utilisateur a choisi lui-même n'est pas touché.
    if (settings_.value("engine/unleashed").toBool())
        return;
    const int oldHash = t64::legacyHashMb(), newHash = t64::recommendedHashMb(t64::EngineShare::Full);
    const auto lift = [&](QVariantMap &values) {
        bool changed = false;
        if (values.value("analysisDepth").toInt() == 24) {
            values["analysisDepth"] = 0;
            changed = true;
        }
        if (values.contains("hash") && values.value("hash").toInt() == oldHash && newHash > oldHash) {
            values["hash"] = newHash;
            changed = true;
        }
        return changed;
    };
    QVariantMap own;
    for (const auto *key : {"analysisDepth", "hash"})
        if (settings_.contains(key))
            own[key] = settings_.value(key);
    if (lift(own))
        for (auto it = own.cbegin(); it != own.cend(); ++it)
            settings_.setValue(it.key(), it.value());
    auto profiles = settings_.value("engineProfiles").toList();
    bool any = false;
    for (auto &entry : profiles) {
        auto profile = entry.toMap();
        if (lift(profile)) {
            entry = profile;
            any = true;
        }
    }
    if (any)
        settings_.setValue("engineProfiles", profiles);
    settings_.setValue("engine/unleashed", true);
}
void Controller::calmEngineOnce() {
    // Le moteur prenait d'office tous les cœurs sauf un et le quart de la mémoire. Qui n'a rien
    // choisi passe au réglage équilibré ; qui avait réglé d'autres valeurs les garde.
    if (settings_.value("engine/balanced").toBool())
        return;
    const auto calm = [](const QVariant &threads, const QVariant &hash) {
        return (!threads.isValid() || threads.toInt() == t64::recommendedThreads(t64::EngineShare::Full)) &&
               (!hash.isValid() || hash.toInt() == t64::recommendedHashMb(t64::EngineShare::Full));
    };
    if (calm(settings_.value("threads"), settings_.value("hash"))) {
        settings_.remove("threads");
        settings_.remove("hash");
    }
    auto profiles = settings_.value("engineProfiles").toList();
    for (auto &entry : profiles)
        if (auto profile = entry.toMap(); calm(profile["threads"], profile["hash"])) {
            profile["threads"] = t64::recommendedThreads();
            profile["hash"] = t64::recommendedHashMb();
            entry = profile;
        }
    if (!profiles.isEmpty())
        settings_.setValue("engineProfiles", profiles);
    settings_.setValue("engine/balanced", true);
}
namespace {
struct Level {
    const char *name;
    t64::EngineShare effort;
    int depth; // 0 : sans limite
};
constexpr Level kLevels[] = {{"light", t64::EngineShare::Light, 22}, {"balanced", t64::EngineShare::Balanced, 0}, {"full", t64::EngineShare::Full, 0}};
} // namespace
// Le niveau que disent les trois réglages, ou rien s'ils ont été choisis un à un.
QString Controller::effortLevel(int threads, int hash, int depth) {
    for (const auto &level : kLevels)
        if (threads == t64::recommendedThreads(level.effort) && hash == t64::recommendedHashMb(level.effort) && depth == level.depth)
            return level.name;
    return {};
}
void Controller::setEffort(const QString &name) {
    for (const auto &level : kLevels)
        if (name == level.name) {
            setPreference("threads", t64::recommendedThreads(level.effort));
            setPreference("hash", t64::recommendedHashMb(level.effort));
            setPreference("analysisDepth", level.depth);
            // Un moteur déjà lancé garderait ses anciens fils jusqu'au prochain démarrage.
            if (engine_.running())
                startEngine();
        }
}

// Pour un vieil ordinateur : le moteur se fait petit, rien ne bouge, rien ne se télécharge tout
// seul. Les réglages d'avant sont gardés, et reviennent quand on décoche.
void Controller::setEconomy(bool on) {
    const QVariantMap frugal{{"threads", 1}, {"hash", 64}, {"multiPV", 1}, {"analysisDepth", 20}, {"importWorkers", 1}, {"reduceMotion", true}, {"boardTilt", 0},
                             {"enginePaths", false}, {"portraitsOnline", false}, {"watchNovelties", false}, {"assistedAnalysis", false}};
    auto before = settings_.value("economyBefore").toMap();
    if (on && before.isEmpty()) {
        const auto now = preferences();
        for (auto it = frugal.cbegin(); it != frugal.cend(); ++it)
            before[it.key()] = now[it.key()];
        settings_.setValue("economyBefore", before);
    } else if (!on)
        settings_.remove("economyBefore");
    const auto &wanted = on ? frugal : before;
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it)
        setPreference(it.key(), it.value());
    if (engine_.running())
        startEngine();
}

const QList<QPair<QString, QString>> &Controller::defaultShortcuts() {
    static const QList<QPair<QString, QString>> list{{"newGame", "Ctrl+N"},
                                                     {"open", "Ctrl+O"},
                                                     {"save", "Ctrl+S"},
                                                     {"commands", "Ctrl+K"},
                                                     {"back", "Left"},
                                                     {"forward", "Right"},
                                                     {"start", "Home"},
                                                     {"end", "End"},
                                                     {"previousVariation", "Up"},
                                                     {"nextVariation", "Down"},
                                                     {"previousGame", "Alt+Left"},
                                                     {"nextGame", "Alt+Right"},
                                                     {"flip", "F"},
                                                     {"threat", "M"},
                                                     {"typeMove", "Ctrl+L"},
                                                     {"boardOnly", "Ctrl+B"},
                                                     {"focus", "F9"},
                                                     {"fullScreen", "F11"},
                                                     {"presentation", "F5"},
                                                     {"describe", "Ctrl+Shift+D"},
                                                     {"autoplay", "Space"},
                                                     {"deleteMove", "Del"},
                                                     {"undo", "Ctrl+Z"},
                                                     {"redo", "Ctrl+Shift+Z"}};
    return list;
}
QString Controller::keyName(int key, int modifiers) const {
    switch (key) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
    case Qt::Key_unknown:
        return {};
    default:
        break;
    }
    const auto keep = Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier;
    return QKeySequence(QKeyCombination(Qt::KeyboardModifiers(modifiers) & keep, Qt::Key(key)))
        .toString(QKeySequence::PortableText);
}
QString Controller::setShortcut(const QString &action, const QString &sequence) {
    const auto &defaults = defaultShortcuts();
    const auto known =
        std::find_if(defaults.begin(), defaults.end(), [&](const auto &d) { return d.first == action; });
    if (known == defaults.end())
        return tr("Action inconnue.");
    auto chosen = settings_.value("shortcuts").toMap();
    QString wanted = sequence.trimmed().isEmpty() ? known->second : sequence.trimmed();
    const QKeySequence parsed(wanted, QKeySequence::PortableText);
    if (parsed.isEmpty() || parsed.count() != 1)
        return tr("Combinaison illisible : « %1 ».").arg(sequence);
    wanted = parsed.toString(QKeySequence::PortableText);
    // Une combinaison ne déclenche qu'une action : sinon aucune des deux ne répond.
    for (const auto &[other, fallback] : defaults)
        if (other != action && chosen.value(other, fallback).toString() == wanted)
            return tr("« %1 » sert déjà ailleurs.").arg(wanted);
    if (wanted == known->second)
        chosen.remove(action);
    else
        chosen[action] = wanted;
    settings_.setValue("shortcuts", chosen);
    emit preferencesChanged();
    return {};
}
void Controller::resetShortcuts() {
    settings_.remove("shortcuts");
    emit preferencesChanged();
}
// Seules les clés qui changent sont réécrites : leurs liaisons, et elles seules, se
// réévaluent.
void Controller::syncPreferences() {
    const auto turn = ++synced_;
    const auto fresh = preferences();
    for (auto it = fresh.cbegin(); it != fresh.cend() && turn == synced_; ++it)
        if (preferencesMap_->value(it.key()) != it.value())
            preferencesMap_->insert(it.key(), it.value());
}
QVariantMap Controller::preferences() const {
    QVariantMap defaults{{"enginePath", ""},
                         {"coordinatesBest", 0},
                         {"premove", true},
                         {"distinctColors", false},
                         {"hiddenTabs", QVariantList()},
                         {"fairyPath", QString()},
                         {"nightAnalysis", false},
                         {"nightRepertoires", false},
                         {"nightDoubts", 0},
                         {"endgameTables", false},
                         {"economy", false},
                         {"gamepad", false},
                         {"noteSnippets", QStringList()},
                         {"reviewNewGames", false},
                         {"nightHour", 2},
                         {"nightEnd", 7},
                         {"nightPower", true},
                         {"witnessEngine", ""},
                         {"nightGames", 50},
                         {"uciOptions", QVariantMap()},
                         // Mesurées sur la machine : une valeur fixe n'utilisait qu'une
                         // fraction d'un processeur moderne, et personne ne songe à la régler.
                         {"threads", t64::recommendedThreads()},
                         {"hash", t64::recommendedHashMb()},
                         {"multiPV", 3},
                         {"skill", 12},
                         {"playElo", 0},
                         {"humanElo", 0},
                         {"playStyle", "engine"},
                         {"playPersona", ""},
                         {"playRule", ""},
                         {"playRepertoire", 0},
                         {"followAtStartup", true},
                         {"moveTime", 1000},
                         {"analysisDepth", 0},
                         {"importWorkers", t64::recommendedImportWorkers()},
                         {"syzygyPath", ""},
                         // Le dossier d'études que l'explorateur rouvre : on travaille
                         // toujours dans le même, et le retrouver à chaque fois est une corvée.
                         {"studyFolder", ""},
                         {"bookFolder", ""},
                         {"bookPath", ""},
                         {"lightTheme", true},
                         // « manual » : le thème choisi ; « system » et « evening » le suivent tout seuls.
                         {"themeMode", "manual"},
                         {"playCoach", false},
                         {"playFeedback", false},
                         {"playTakeBacks", -1},
                         {"childMode", false},
                         {"homeOrder", QStringList()},
                         {"homeHidden", QStringList()},
                         {"childStars", 0},
                         {"recallTarget", 90},
                         {"matesFound", QStringList()},
                         {"challengeBest", QVariantMap()},
                         {"haptics", true},
                         {"softwareRendering", false},
                         {"fontFamily", QFontDatabase::families().contains("IBM Plex Sans")
                                            ? QString("IBM Plex Sans")
                                            : QGuiApplication::font().family()},
                         {"fontScale", 1.0},
                         {"uiScale", 1.0},
                         {"sidebarCompact", false},
                         // Le style de l'interface : « chessbase » (ruban et onglets),
                         // « croissant » (barre latérale et menus, à la manière d'En
                         // Croissant) ou « custom », un profil composé par l'utilisateur.
                         {"interfaceStyle",
                          settings_.value("classicInterface").toBool() ? "croissant" : "trait64"},
                         {"interfaceProfile", ""},
                         {"ribbonMinimized", false},
                         // Le grand ruban sur trois rangées ; sinon une seule ligne de commandes.
                         {"ribbonFull", false},
                         {"density", "comfortable"},
                         {"figurines", false},
                         {"syncAtStartup", false},
                         {"syncDaily", true},
                         {"fideMonthly", false},
                         {"treeScope", "all"},
                         {"highContrast", false},
                         {"boardTilt", 0},
                         {"reduceMotion", false},
                         {"language", "auto"},
                         {"analysisPanelRatio", .58},
                         {"notebookLayout", "table"},
                         // Les panneaux de l'analyse, déplacés à la souris (DockStack.qml) :
                         // un texte JSON, vide pour la disposition d'origine.
                         {"dockLayout", ""},
                         {"workMode", "analysis"},
                         {"workDock_analysis", ""},
                         {"workDock_preparation", ""},
                         {"workDock_training", ""},
                         {"workDock_tournament", ""},
                         {"coordinates", true},
                         {"boardScale", 1.0},
                         {"evalBar", true},
                         {"pieceStyle", "cburnett"},
                         // Le chemin reste celui du jeu qui sert : les échiquiers le
                         // lisent tel quel. La liste tient les jeux installés à côté.
                         {"customPiecePath", ""},
                         {"customPieceSets", QVariantList()},
                         // Un échiquier gris-bleu, accordé au thème de bureau.
                         {"boardLight", "#dfe5ea"},
                         {"boardDark", "#8aa1b1"},
                         {"boardHighlight", "#d6c36b"},
                         {"backgroundColor", ""},
                         {"accentColor", "#ef997a"},
                         {"legalMoves", true},
                         {"lastMove", true},
                         {"engineArrows", true},
                         {"enginePaths", false},
                         {"boardPortraits", true},
                         {"portraitsOnline", false}, // rien ne part vers Internet sans accord
                         {"showHanging", false},
                         // Les coups suivants d'une bifurcation, en flèches, comme sur Lichess.
                         {"variationArrows", true},
                         {"showAttacks", false},
                         {"showXray", false},
                         {"smartReview", true},
                         {"reviewEngine", ""}, // vide : celui de l'analyse
                         {"playEngine", ""},
                         {"watchNovelties", true},
                         {"assistedAnalysis", false},
                         // Le bilan lancé de lui-même à la fin d'une partie jouée.
                         {"reviewAfterGame", true},
                         // Envoie la position à Lichess : désactivé tant qu'on ne l'a pas choisi.
                         {"cloudEval", false},
                         {"treeEval", false},
                         {"sounds", true},
                         {"announceMoves", false},
                         {"autoFlip", true},
                         {"soundTheme", "bois"},
                         {"soundVolume", 80},
                         {"wheelMoves", false},
                         {"blindfold", false},
                         {"dailyGoal", 10},
                         {"workGoal", 0}, // minutes par semaine ; 0 : pas d'objectif
                         {"puzzleFade", false},
                         {"reminderOn", false},
                         {"programme", QVariantMap()},
                         {"week", QVariantMap()},
                         {"nextRound", QVariantMap()},
                         {"toolbar", QStringList()},
                         {"phoneBar", QStringList()},
                         {"reminderHour", 18},
                         {"moveSpeed", 140},
                         {"autoBackup", true},
                         {"lastBackup", settings_.value("backup/last")},
                         {"engineProfiles", QVariantList()}};
    for (auto it = defaults.begin(); it != defaults.end(); ++it)
        it.value() = settings_.value(it.key(), it.value());
    defaults["dataPath"] = dataPath_;
#ifdef Q_OS_ANDROID
    defaults["touch"] = true; // des commandes à la taille du doigt
#else
    defaults["touch"] = qEnvironmentVariableIntValue("T64_MOBILE") == 1;
#endif
    // Posées après la fusion : ce sont des constats sur la machine, pas des réglages.
    // L'interface s'en sert pour dire ce qu'elle a trouvé plutôt qu'un nombre nu.
    defaults["effort"] = effortLevel(defaults["threads"].toInt(), defaults["hash"].toInt(), defaults["analysisDepth"].toInt());
    defaults["cpuCores"] = int(std::max(1u, std::thread::hardware_concurrency()));
    defaults["memoryMb"] = double(t64::installedMemoryMb());
    static const auto fonts = QFontDatabase::families();
    for (const auto &key : {"fontScale", "uiScale", "analysisPanelRatio"}) {
        const double value = defaults[key].toDouble();
        const bool ratio = key == QString("analysisPanelRatio");
        defaults[key] = std::isfinite(value) ? std::clamp(value, ratio ? .3 : .9,
                                                          ratio                         ? .75
                                                          : key == QString("fontScale") ? 1.5
                                                                                        : 1.25)
                        : ratio              ? .58
                                             : 1.0;
    }
    // Part de la place disponible qu'occupe l'échiquier. En deçà de la moitié il devient
    // illisible, et au-delà de sa case il déborderait sur la notation.
    const double board = defaults["boardScale"].toDouble();
    defaults["boardScale"] = std::isfinite(board) ? std::clamp(board, .5, 1.0) : 1.0;
    if (!fonts.contains(defaults["fontFamily"].toString()))
        defaults["fontFamily"] = QGuiApplication::font().family();
    defaults["fontFamilies"] = fonts;
    QColor bg(defaults["backgroundColor"].toString());
    if (!bg.isValid())
        // Clair : un gris à peine chaud, panneaux blancs dessus.
        // Sombre : un graphite à peine teinté.
        bg = QColor(defaults["lightTheme"].toBool() ? "#eeedea" : "#1c1c1b");
    auto linear = [](double x) { return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    const double luminance =
        .2126 * linear(bg.redF()) + .7152 * linear(bg.greenF()) + .0722 * linear(bg.blueF());
    const bool light = luminance > .179;
    // Blend toward the opposite brightness, including pure black where lighter() cannot work.
    auto blend = [&](double factor) {
        QColor to = light ? QColor("#000000") : QColor("#ffffff");
        return QColor::fromRgbF(bg.redF() * (1 - factor) + to.redF() * factor,
                                bg.greenF() * (1 - factor) + to.greenF() * factor,
                                bg.blueF() * (1 - factor) + to.blueF() * factor)
            .name();
    };
    defaults["background"] = bg.name();
    // Light theme: white panes on a grey window, like classic desktop chess software.
    const auto towardWhite = [&](double factor) {
        return QColor::fromRgbF(bg.redF() + (1 - bg.redF()) * factor,
                                bg.greenF() + (1 - bg.greenF()) * factor,
                                bg.blueF() + (1 - bg.blueF()) * factor)
            .name();
    };
    defaults["panel"] = light ? towardWhite(.92) : blend(.045);
    defaults["raised"] = blend(.085);
    // Les trois couleurs qui portent un sens, les mêmes partout ; plus claires sur fond sombre.
    defaults["good"] = light ? "#2f7d46" : "#66b57f";
    defaults["bad"] = light ? "#b3392c" : "#e5796c";
    defaults["caution"] = light ? "#9a5f08" : "#d8a648";
    defaults["textScale"] = defaults["fontScale"].toDouble() * defaults["uiScale"].toDouble();
    defaults["line"] = blend(light ? .13 : .17);
    defaults["foreground"] = light ? "#20242a" : "#e8e4dc";
    defaults["muted"] = light ? "#5f6368" : "#a29d93";
    if (defaults["highContrast"].toBool()) {
        defaults["foreground"] = light ? "#000000" : "#ffffff";
        defaults["muted"] = light ? "#202020" : "#eeeeee";
        defaults["line"] = light ? "#656565" : "#b0b0b0";
    }
    // Le bord d'une carte posée sur le fond : sa couleur suffit à la détacher, sauf en
    // contraste renforcé.
    defaults["edge"] = defaults["highContrast"].toBool() ? defaults["line"] : QVariant("transparent");
    const bool compact = defaults["density"] == "compact";
    defaults["rowHeight"] = compact ? 22 : 28;
    defaults["controlHeight"] = compact ? 26 : 30;
    // L'échiquier par défaut se met au thème : en sombre, des cases claires de papier
    // éclairaient l'écran à elles seules. Un échiquier choisi par l'utilisateur ne bouge pas.
    if (!light && !settings_.contains("boardLight") && !settings_.contains("boardDark")) {
        defaults["boardLight"] = "#b9c3cc";
        defaults["boardDark"] = "#5f7686";
        if (!settings_.contains("boardHighlight"))
            defaults["boardHighlight"] = "#a99449";
    }
    if (!settings_.contains("accentColor"))
        // Le bleu des logiciels d'analyse, plus clair en thème sombre pour rester lisible.
        defaults["accentColor"] = light ? "#1f5fa8" : "#73a9e0";
    // Ce que montre l'interface, déduit du style ; un profil personnalisé dit tout lui-même.
    const auto style = defaults["interfaceStyle"].toString();
    // « trait64 » : une barre latérale pour aller d'une page à l'autre et, en haut, une seule
    // ligne avec les commandes de la page ouverte.
    QVariantMap shown{{"showRibbon", style == "chessbase"},
                      {"showCommandBar", style == "trait64"},
                      {"showMenuBar", style == "croissant"},
                      {"showSidebar", style != "chessbase"},
                      {"showPageTabs", style == "chessbase"},
                      {"startPage", style == "chessbase" ? 0 : 9}};
    const auto profiles = settings_.value("interfaceProfiles").toList();
    if (style == "custom")
        for (const auto &row : profiles)
            if (const auto p = row.toMap(); p["name"] == defaults["interfaceProfile"])
                for (auto it = shown.begin(); it != shown.end(); ++it)
                    it.value() = p.value(it.key(), it.value());
    // Sans navigation, on ne pourrait plus changer de fenêtre : les onglets reviennent.
    if (!shown["showRibbon"].toBool() && !shown["showMenuBar"].toBool() && !shown["showSidebar"].toBool())
        shown["showPageTabs"] = true;
    defaults.insert(shown);
    defaults["interfaceProfiles"] = profiles;
    // Les raccourcis en vigueur : ceux d'origine, recouverts par ceux que l'on a choisis.
    QVariantMap keys;
    const auto chosen = settings_.value("shortcuts").toMap();
    for (const auto &[action, fallback] : defaultShortcuts())
        keys[action] = chosen.value(action, fallback);
    defaults["shortcuts"] = keys;
    return defaults;
}
void Controller::saveLayout(const QVariantMap &layout) {
    const auto name = layout.value("name").toString().simplified().left(60);
    if (name.isEmpty()) {
        emit message(tr("Donnez un nom à la disposition."), true);
        return;
    }
    auto list = layouts();
    QVariantMap clean{{"name", name},
                      {"ratio", std::clamp(layout.value("ratio").toDouble(), 0.2, 0.85)},
                      {"dock", layout.value("dock").toString().left(8192)},
                      {"boardOnly", layout.value("boardOnly").toBool()}};
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const QVariant &row) { return row.toMap()["name"].toString() == name; }),
               list.end());
    list.prepend(clean);
    while (list.size() > 12)
        list.removeLast();
    settings_.setValue("layouts", list);
    emit layoutsChanged();
    emit message(tr("Disposition « %1 » enregistrée.").arg(name));
}
// Un profil d'interface : les barres affichées, la page de démarrage, la disposition des
// panneaux et le thème, sous un nom. L'enregistrer le rend actif.
void Controller::saveInterfaceProfile(const QVariantMap &profile) {
    const auto name = profile.value("name").toString().simplified().left(40);
    if (name.isEmpty()) {
        emit message(tr("Donnez un nom au profil."), true);
        return;
    }
    QVariantMap clean{{"name", name}};
    for (const char *key : {"showRibbon", "showMenuBar", "showSidebar", "showPageTabs", "lightTheme"})
        clean[key] = profile.value(key).toBool();
    clean["startPage"] = QList<int>{0, 1, 2, 9}.contains(profile.value("startPage").toInt())
                             ? profile.value("startPage").toInt()
                             : 0;
    clean["dock"] = profile.value("dock").toString().left(8192);
    for (const char *key : {"accentColor", "backgroundColor", "boardLight", "boardDark"})
        if (const QColor color(profile.value(key).toString()); color.isValid())
            clean[key] = color.name();
    auto list = settings_.value("interfaceProfiles").toList();
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const QVariant &row) { return row.toMap()["name"].toString() == name; }),
               list.end());
    list.append(clean);
    while (list.size() > 12)
        list.removeFirst();
    settings_.setValue("interfaceProfiles", list);
    settings_.setValue("interfaceStyle", "custom");
    settings_.setValue("interfaceProfile", name);
    emit preferencesChanged();
    emit message(tr("Profil d’interface « %1 » enregistré.").arg(name));
}
// Le thème du profil s'applique avec lui ; ses barres sont lues par preferences().
void Controller::applyInterfaceProfile(const QString &name) {
    for (const auto &row : settings_.value("interfaceProfiles").toList()) {
        const auto p = row.toMap();
        if (p["name"] != name)
            continue;
        settings_.setValue("interfaceStyle", "custom");
        settings_.setValue("interfaceProfile", name);
        settings_.setValue("lightTheme", p["lightTheme"]);
        for (const char *key : {"accentColor", "backgroundColor", "boardLight", "boardDark"})
            if (p.contains(key))
                settings_.setValue(key, p[key]);
        emit preferencesChanged();
        return;
    }
}
void Controller::removeInterfaceProfile(const QString &name) {
    auto list = settings_.value("interfaceProfiles").toList();
    list.erase(std::remove_if(list.begin(), list.end(),
                              [&](const QVariant &row) { return row.toMap()["name"].toString() == name; }),
               list.end());
    settings_.setValue("interfaceProfiles", list);
    if (settings_.value("interfaceProfile").toString() == name) {
        settings_.setValue("interfaceStyle", "trait64");
        settings_.remove("interfaceProfile");
    }
    emit preferencesChanged();
}
void Controller::removeLayout(int index) {
    auto list = layouts();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    settings_.setValue("layouts", list);
    emit layoutsChanged();
}
void Controller::setPreference(const QString &key, const QVariant &value) {
    try {
        const QMap<QString, QPair<int, int>> limits{{"threads", {1, 1024}},     {"hash", {16, 262144}},
                                                    {"multiPV", {1, 100}},      {"skill", {0, 20}},
                                                    {"playElo", {0, 4000}},     {"humanElo", {0, 2600}},     {"coordinatesBest", {0, 1000}},     {"moveTime", {100, 10000}},
                                                    {"analysisDepth", {0, 99}}, {"dailyGoal", {1, 1000}}, {"workGoal", {0, 3000}}, {"playTakeBacks", {-1, 5}}, {"reminderHour", {0, 23}}, {"moveSpeed", {0, 800}}, {"recallTarget", {70, 97}}, {"nightHour", {0, 23}}, {"nightEnd", {0, 23}}, {"boardTilt", {0, 40}}, {"nightGames", {1, 500}}, {"nightDoubts", {0, 100000}},
                                                    {"importWorkers", {1, 8}},  {"soundVolume", {0, 100}},
                                                    {"playRepertoire", {0, std::numeric_limits<int>::max()}}};
        QVariant clean = value;
        if (limits.contains(key)) {
            bool ok;
            int n = value.toInt(&ok);
            if (!ok)
                throw std::runtime_error("Nombre invalide.");
            clean = std::clamp(n, limits[key].first, limits[key].second);
        } else if (key == "fontScale" || key == "uiScale" || key == "analysisPanelRatio" || key == "boardScale") {
            bool ok = false;
            const double number = value.toDouble(&ok);
            if (!ok || !std::isfinite(number))
                throw std::runtime_error("Échelle invalide.");
            // La taille de l'échiquier n'était pas dans cette liste : le curseur de
            // l'apparence et Ctrl + molette sur l'échiquier étaient ignorés sans un mot.
            clean = key == "analysisPanelRatio" ? std::clamp(number, .3, .75)
                    : key == "boardScale"       ? std::clamp(number, .5, 1.0)
                                                : std::clamp(number, .9, key == "fontScale" ? 1.5 : 1.25);
        } else if (key == "playStyle") {
            clean = QStringList{"human", "maia"}.contains(value.toString()) ? value.toString() : QString("engine");
        } else if (key == "treeScope") {
            clean = QStringList{"mine", "white", "black"}.contains(value.toString()) ? value.toString() : QString("all");
        } else if (key == "playRule") {
            clean = QStringList{"tiring", "generous", "attacker", "trapper", "defender"}.contains(value.toString()) ? value.toString() : QString();
        } else if (key == "reviewEngine" || key == "playEngine" || key == "witnessEngine") {
            clean = value.toString().left(4096);
        } else if (key == "playPersona") {
            clean = value.toString().simplified().left(100);
        } else if (key == "fontFamily") {
            clean = QFontDatabase::families().contains(value.toString()) ? value.toString()
                                                                         : QGuiApplication::font().family();
        } else if (key == "workMode") {
            clean = QStringList{"analysis", "preparation", "training", "tournament"}.contains(value.toString()) ? value.toString() : "analysis";
        } else if (key == "dockLayout" || key.startsWith("workDock_")) {
            // {left, right, bottom} : des piles, chacune [{panels : [noms connus], current}].
            // Un texte mal formé ou un panneau inconnu ne passe pas : l'interface
            // retomberait sur une disposition qu'elle ne sait pas dessiner.
            const auto text = value.toString();
            if (!text.isEmpty()) {
                static const QStringList known{"notation", "tree",  "games",  "book",  "online",
                                               "notes",    "graph", "engine", "board2", "human"};
                const auto doc = QJsonDocument::fromJson(text.toUtf8());
                if (text.size() > 8192 || !doc.isObject())
                    return;
                for (const auto &zone : doc.object())
                    for (const auto &stack : zone.toArray())
                        for (const auto &panel : stack.toObject()["panels"].toArray())
                            if (!known.contains(panel.toString()))
                                return;
            }
        } else if (key == "notebookLayout") {
            if (!QStringList{"table", "flow"}.contains(value.toString()))
                return;
        } else if (key == "soundTheme") {
            // Un jeu livré, ou le dossier de sons personnels choisi par l'utilisateur.
            if (!t64::soundThemes().contains(value.toString())) {
                clean = QDir::cleanPath(localPath(value.toString()));
                if (!QDir::isAbsolutePath(clean.toString()) || !QFileInfo(clean.toString()).isDir())
                    return;
            }
        } else if (key == "noteSnippets") {
            QStringList snippets;
            for (const auto &text : value.toStringList())
                if (const auto kept = text.trimmed().left(200); !kept.isEmpty() && snippets.size() < 40)
                    snippets << kept;
            clean = snippets;
        } else if (key == "matesFound") {
            auto found = value.toStringList();
            found.removeDuplicates();
            clean = QStringList(found.mid(0, 100));
        } else if (key == "challengeBest") {
            if (value.toMap().size() > 20)
                return;
            clean = value.toMap();
        } else if (key == "programme") {
            // {event, start, date, rhythm, minutes, done} ; les dates passent par le calendrier.
            clean = value.toMap();
            for (const auto &day : {"start", "date"})
                if (!value.toMap().isEmpty() && !QDate::fromString(value.toMap()[day].toString(), Qt::ISODate).isValid())
                    return;
        } else if (key == "week") {
            // {minutes : sept nombres, du lundi au dimanche ; done : « 2026-12-23:mind »}
            const auto wanted = value.toMap();
            QVariantList minutes;
            for (const auto &day : wanted["minutes"].toList())
                minutes << std::clamp(day.toInt(), 0, 240);
            const auto done = wanted["done"].toStringList();
            if (minutes.size() != 7 || done.size() > 200)
                return;
            clean = QVariantMap{{"minutes", minutes}, {"done", done}};
        } else if (key == "themeMode") {
            if (!QStringList{"manual", "system", "evening"}.contains(value.toString()))
                return;
        } else if (key == "hiddenTabs") {
            // L'accueil et l'analyse restent : sans eux, plus rien ne mène au reste.
            QVariantList pages;
            for (const auto &page : value.toList())
                if (const int n = page.toInt(); n >= 0 && n <= 8 && n != 2 && !pages.contains(n))
                    pages << n;
            clean = pages;
        } else if (key == "nextRound") {
            const auto next = value.toMap();
            if (!next.isEmpty() && !QDateTime::fromString(next["when"].toString(), Qt::ISODate).isValid())
                return;
            clean = next.isEmpty() ? QVariantMap()
                                   : QVariantMap{{"when", next["when"].toString()},
                                                 {"round", std::clamp(next["round"].toInt(), 1, 30)},
                                                 {"event", next["event"].toString().simplified().left(80)},
                                                 {"opponent", next["opponent"].toString().simplified().left(80)},
                                                 {"colour", next["colour"].toString().left(5)}};
        } else if (key == "toolbar" || key == "phoneBar") {
            static const QRegularExpression name("^\\w{1,40}$");
            QStringList commands;
            for (const auto &command : value.toStringList())
                if (name.match(command).hasMatch() && commands.size() < 12 && !commands.contains(command))
                    commands << command;
            clean = commands;
        } else if (key == "homeOrder" || key == "homeHidden") {
            QStringList cards;
            for (const auto &card : value.toStringList())
                if (card.size() < 20 && cards.size() < 12 && !cards.contains(card))
                    cards << card;
            clean = cards;
        } else if (key == "interfaceStyle") {
            if (!QStringList{"trait64", "chessbase", "croissant", "custom"}.contains(value.toString()))
                return;
        } else if (key == "density") {
            if (!QStringList{"comfortable", "compact"}.contains(value.toString()))
                return;
        } else if (key == "language") {
            if (!QStringList{"auto", "fr", "en", "es", "de", "it", "pt", "nl", "ru", "uk", "pl", "cs", "tr", "el", "uz", "zh"}.contains(value.toString()))
                return;
        } else if (QStringList{"sidebarCompact", "ribbonMinimized", "ribbonFull", "figurines", "syncAtStartup", "syncDaily", "fideMonthly", "followAtStartup", "highContrast", "reduceMotion",
                               "lightTheme", "coordinates", "legalMoves", "lastMove", "engineArrows", "enginePaths", "boardPortraits", "portraitsOnline",
                               "showHanging", "showAttacks", "showXray", "smartReview", "assistedAnalysis", "sounds", "announceMoves", "wheelMoves",
                               "autoFlip", "blindfold", "autoBackup", "playCoach", "playFeedback", "puzzleFade", "childMode", "haptics", "softwareRendering", "reviewAfterGame", "reviewNewGames", "watchNovelties", "reminderOn", "cloudEval", "treeEval", "variationArrows", "premove", "distinctColors",
                               "nightRepertoires", "endgameTables", "economy", "gamepad"}
                       .contains(key))
            clean = value.toBool();
        else if (QStringList{"boardLight", "boardDark", "boardHighlight", "backgroundColor", "accentColor"}
                     .contains(key)) {
            if (key == "backgroundColor" && value.toString().isEmpty())
                clean = "";
            else {
                QColor color(value.toString());
                if (!color.isValid())
                    throw std::runtime_error("Couleur invalide : utilisez #RRGGBB.");
                color.setAlpha(255);
                clean = color.name();
            }
        } else if (key == "pieceStyle") {
            if (!QStringList{"cburnett", "merida", "spatial", "pixel", "unicode", "custom", "fantasy", "celtic",
                             "chessnut", "relief", "rhosgfx", "kiwen-suwi", "mpchess", "totoy", "papercut"}.contains(
                    value.toString()))
                return;
            if (value == "custom" && settings_.value("customPiecePath").toString().isEmpty())
                return;
        } else if (key == "enginePath" || key == "syzygyPath" || key == "bookPath" || key == "studyFolder" ||
                   key == "bookFolder") {
            clean = localPath(value.toString());
            if (clean.toString().contains('\n') || clean.toString().contains('\r'))
                throw std::runtime_error("Chemin invalide.");
        } else
            return;
        // Choisir un thème ou un fond à la main met fin au suivi automatique.
        if (key == "lightTheme" || (key == "backgroundColor" && !clean.toString().isEmpty()))
            settings_.setValue("themeMode", "manual");
        if (key == "enginePath" && settings_.value(key) != clean) {
            settings_.setValue("uciOptions", QVariantMap());
            emit engineChanged();
        }
        settings_.setValue(key, clean);
        if (key == "language") {
            translator_->setLanguage(clean.toString());
            refreshNotation();
            detectOpening();
            emit changed();
        }
        if (key == "figurines" || key == "showHanging" || key == "showAttacks" || key == "assistedAnalysis") {
            refresh();
        }
        if (key == "cloudEval" && analysis_) {
            requestCloud(engineFen_);
            emit engineChanged();
        }
        if (key == "enginePath")
            emit engineChanged();
        if (key == "witnessEngine") {
            askWitness();
            emit engineChanged();
        }
        if (key == "bookPath") {
            openBook();
            refresh();
        }
        emit preferencesChanged();
        if (key.startsWith("reminder"))
            updateReminder();
        if (key == "themeMode")
            followTheme();
        if (key == "recallTarget")
            t64::recallTarget = clean.toInt() / 100.;
        if (key == "childMode") {
            childStop();
            if (clean.toBool() && !settings_.value("playCoach").toBool())
                setPreference("playCoach", true);
            refresh();
        }
        if (key == "playCoach" || key == "playFeedback")
            watchPlay();
        if (key == "fairyPath")
            emit variantGameChanged();
        if (key == "gamepad")
            gamepad_.setActive(clean.toBool());
        if (key == "economy")
            setEconomy(clean.toBool());
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Une seule table pour les deux usages : l'interface listait les noms de son côté, si
// bien qu'une palette ajoutée ici pouvait n'apparaître nulle part. Une liste et non une
// table associative : l'ordre est voulu — les claires d'abord, les sombres ensuite.
static const std::vector<std::pair<QString, QStringList>> &boardPresetTable() {
    static const std::vector<std::pair<QString, QStringList>> presets{
        {"Trait64", {"#dfe5ea", "#8aa1b1", "#d6c36b"}},
        // L'échiquier d'origine, vert de feutre, jusqu'à la version 0.5.0-beta.3.
        {"Feutre", {"#ebe3d1", "#7f9585", "#d2ae5a"}},
        {"Ardoise bleue", {"#e9dfcb", "#71838c", "#d6a166"}},
        {"Sauge", {"#dce4d3", "#718c7c", "#c9ba55"}},
        {"Noyer", {"#f0d9b5", "#b58863", "#dac35e"}},
        {"Océan", {"#dee7eb", "#6487a3", "#a3bb52"}},
        {"Lavande", {"#ece4f4", "#8b779e", "#d8bd70"}},
        {"Rose", {"#f5e2dc", "#b77980", "#cbba63"}},
        {"Ardoise", {"#e5e7e8", "#727b86", "#8dbac2"}},
        {"Contraste", {"#ffffff", "#494949", "#e2ab31"}},
        {"Sable", {"#eee6cf", "#9e986f", "#bdad4b"}},
        // Les trois plateaux que les joueurs citent le plus volontiers en ligne : le vert
        // des tournois, le marbre et le bois clair.
        {"Tournoi", {"#eeeed2", "#769656", "#f6f669"}},
        {"Marbre", {"#ecebe7", "#a7a49c", "#d9c26a"}},
        {"Érable", {"#f3dcb2", "#c48f58", "#d8b84f"}},
        // Les premiers sont clairs : sur un thème sombre, l'échiquier éclairait
        // l'écran à lui seul. Ceux-ci tiennent dans la pénombre.
        {"Nuit", {"#9aa3ad", "#4a5560", "#7f6f3f"}},
        {"Forêt", {"#b9c4ac", "#4f6350", "#8a8b42"}},
        {"Café", {"#c9b39a", "#6b4f3a", "#9b7b3c"}},
        {"Encre", {"#aab2c4", "#454d66", "#6f6a9c"}},
        {"Brique", {"#dcc4b4", "#8c5544", "#b58243"}},
        {"Jade", {"#cfe0d8", "#527a6c", "#9aa84f"}},
        {"Papier", {"#f4f1ea", "#b6b0a2", "#c8b05a"}}};
    return presets;
}
QVariantList Controller::boardPresets() const {
    QVariantList list;
    for (const auto &[name, c] : boardPresetTable())
        list.append(QVariantMap{{"name", name}, {"light", c[0]}, {"dark", c[1]}, {"highlight", c[2]}});
    return list;
}
void Controller::applyBoardPreset(const QString &name) {
    const auto &presets = boardPresetTable();
    const auto found = std::find_if(presets.cbegin(), presets.cend(),
                                    [&](const auto &entry) { return entry.first == name; });
    if (found == presets.cend())
        return;
    const auto c = found->second;
    settings_.setValue("boardLight", c[0]);
    settings_.setValue("boardDark", c[1]);
    settings_.setValue("boardHighlight", c[2]);
    emit preferencesChanged();
}
void Controller::retranslateUi(QObject *window) {
    if (auto *engine = qmlEngine(window))
        engine->retranslate();
}
namespace {
const char *const themeColors[] = {"backgroundColor", "accentColor", "boardLight", "boardDark", "boardHighlight"};
}
void Controller::exportTheme(const QString &url) {
    try {
        const auto now = preferences();
        QJsonObject theme{{"trait64Theme", 1},
                          {"lightTheme", now["lightTheme"].toBool()},
                          {"highContrast", now["highContrast"].toBool()}};
        for (const char *key : themeColors)
            theme[key] = now[key].toString();
        QSaveFile file(localPath(url));
        if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(theme).toJson()) < 0 || !file.commit())
            throw std::runtime_error(file.errorString().toStdString());
        emit message(tr("Thème enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::importTheme(const QString &url) {
    try {
        QFile file(localPath(url));
        if (!file.open(QIODevice::ReadOnly) || file.size() > 65536)
            throw std::runtime_error("Ce fichier n’est pas un thème Trait64.");
        const auto theme = QJsonDocument::fromJson(file.readAll()).object();
        if (theme["trait64Theme"].toInt() < 1)
            throw std::runtime_error("Ce fichier n’est pas un thème Trait64.");
        // Le fichier vient d'ailleurs : seules des couleurs valides entrent dans les réglages.
        for (const char *key : themeColors) {
            const QColor color(theme[key].toString());
            settings_.setValue(key, color.isValid() ? color.name() : QString());
            if (!color.isValid() && key != QLatin1String("backgroundColor"))
                settings_.remove(key);
        }
        settings_.setValue("lightTheme", theme["lightTheme"].toBool());
        settings_.setValue("highContrast", theme["highContrast"].toBool());
        emit preferencesChanged();
        emit message(tr("Thème appliqué."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::resetAppearance() {
    for (const auto &key :
         QStringList{"fontFamily", "fontScale", "uiScale", "sidebarCompact", "interfaceStyle", "interfaceProfile", "ribbonMinimized", "ribbonFull", "density", "highContrast", "reduceMotion",
                     "analysisPanelRatio", "dockLayout", "moveSpeed", "lightTheme", "pieceStyle", "boardLight",
                     "boardDark", "boardHighlight", "backgroundColor", "accentColor", "coordinates",
                     "legalMoves", "lastMove", "engineArrows", "enginePaths", "boardPortraits"})
        settings_.remove(key);
    emit preferencesChanged();
}
void Controller::importPieceSet(const QString &folder) {
    QString destination;
    try {
        const QDir src(localPath(folder));
        QStringList names;
        for (QChar c : QString("wb"))
            for (QChar p : QString("KQRBNP")) {
                QString name = QString(c) + p + ".svg";
                QFileInfo f(src.filePath(name));
                if (!f.isFile() || f.size() > 1024 * 1024 || !QImageReader(f.filePath()).canRead())
                    throw std::runtime_error("Le dossier doit contenir 12 SVG lisibles : wK, wQ, wR, wB, wN, "
                                             "wP et bK, bQ, bR, bB, bN, bP.");
                names << name;
            }
        destination = dataPath_ + "/pieces/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        QDir().mkpath(destination);
        for (const auto &name : names)
            if (!QFile::copy(src.filePath(name), destination + "/" + name))
                throw std::runtime_error("Copie du jeu de pièces impossible.");
        // Un nom lisible plutôt qu'un identifiant : c'est celui du dossier choisi, et
        // c'est sous ce nom que le joueur retrouvera son jeu dans la liste.
        auto label = src.dirName().simplified().left(40);
        if (label.isEmpty())
            label = "Jeu personnel";
        auto installed = settings_.value("customPieceSets").toList();
        if (installed.size() >= 24)
            throw std::runtime_error("Vingt-quatre jeux de pièces installés : retirez-en un.");
        installed.append(QVariantMap{{"name", label}, {"path", destination}});
        settings_.setValue("customPieceSets", installed);
        settings_.setValue("customPiecePath", destination);
        settings_.setValue("pieceStyle", "custom");
        emit preferencesChanged();
        emit message(tr("Jeu de pièces « %1 » installé.").arg(label));
    } catch (const std::exception &e) {
        if (!destination.isEmpty())
            QDir(destination).removeRecursively();
        fail(e);
    }
}
// Avant que plusieurs jeux soient possibles, un seul chemin était retenu : sans cette
// reprise, le jeu déjà installé continuerait de s'afficher sans figurer dans la liste,
// donc sans pouvoir être retiré ni remis en service.
void Controller::adoptLoneCustomPieceSet() {
    const auto path = settings_.value("customPiecePath").toString();
    if (path.isEmpty() || !settings_.value("customPieceSets").toList().isEmpty())
        return;
    settings_.setValue("customPieceSets",
                       QVariantList{QVariantMap{{"name", QStringLiteral("Jeu personnel")}, {"path", path}}});
}
void Controller::useCustomPieceSet(int index) {
    const auto installed = settings_.value("customPieceSets").toList();
    if (index < 0 || index >= installed.size())
        return;
    settings_.setValue("customPiecePath", installed[index].toMap()["path"]);
    settings_.setValue("pieceStyle", "custom");
    emit preferencesChanged();
}
void Controller::removeCustomPieceSet(int index) {
    auto installed = settings_.value("customPieceSets").toList();
    if (index < 0 || index >= installed.size())
        return;
    const auto path = installed.takeAt(index).toMap()["path"].toString();
    // On n'efface que ce que nous avons nous-mêmes copié : un chemin venu d'ailleurs
    // désignerait un dossier du joueur, qui n'a pas à disparaître.
    if (path.startsWith(dataPath_ + "/pieces/"))
        QDir(path).removeRecursively();
    settings_.setValue("customPieceSets", installed);
    // Le jeu retiré était peut-être celui qui servait : on reprend un jeu fourni
    // plutôt que de laisser l'échiquier chercher des fichiers qui n'existent plus.
    if (settings_.value("customPiecePath").toString() == path) {
        settings_.setValue("customPiecePath",
                           installed.isEmpty() ? QVariant("") : installed[0].toMap()["path"]);
        if (installed.isEmpty())
            settings_.setValue("pieceStyle", "cburnett");
    }
    emit preferencesChanged();
    emit message(tr("Jeu de pièces retiré."));
}

void Controller::settleLayout(QObject *layout) {
    // Dans la file avant la destruction de la ligne, que Repeater y met juste après ce signal.
    if (auto *item = qobject_cast<QQuickItem *>(layout))
        QMetaObject::invokeMethod(item, [item] { item->ensurePolished(); }, Qt::QueuedConnection);
}
