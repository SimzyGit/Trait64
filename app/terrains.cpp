// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bilan par structure de pions et par type de position, pour un profil et pour un
// adversaire ; et, entre les deux, ce qu'il faut viser et ce qu'il faut éviter.
#include "controller.h"
#include "terrains.h"
#include <QtConcurrent>
#include <algorithm>

QString Controller::terrainName(int index) const {
    // Dans l'ordre de formations.h, puis de terrains.h.
    const QStringList names{tr("Pion isolé en d"), tr("Pions pendants"), tr("Carlsbad"), tr("Étau Maróczy"),
                            tr("Stonewall"), tr("Chaîne de la Française"), tr("Est-indienne fermée"), tr("Benoni"),
                            tr("Hérisson"), tr("Scheveningen"), tr("Sicilienne avec e5"), tr("Dragon"),
                            tr("Caro-Kann et Slave"), tr("Française d’échange"), tr("Pions doublés en c"),
                            tr("Centre ouvert"), tr("Roques opposés"), tr("Roi resté au centre"),
                            tr("Dames échangées tôt"), tr("Plus de pions isolés"), tr("Plus de pions doublés"),
                            tr("Pion passé"), tr("Paire de fous"), tr("Centre fermé"),
                            tr("Fous de couleurs opposées"), tr("Finale de pions"), tr("Finale de tours"),
                            tr("Finale de pièces légères"), tr("Finale de dames")};
    Q_ASSERT(names.size() == t64::terrainCount);
    return names.value(index);
}

QString Controller::terrainLabel(const QVariantMap &row) const {
    const auto name = terrainName(row["index"].toInt());
    const auto role = row["role"].toString();
    return role == "own" ? tr("%1, pour lui").arg(name) : role == "against" ? tr("%1, contre lui").arg(name) : name;
}

// Un point faible de l'adversaire là où l'on s'en sort bien : on y va. L'inverse : on évite.
// La structure qu'il joue mal contre lui se prend soi-même, d'où l'échange des rôles.
QVariantMap Controller::terrainPlan(const QVariantMap &mine, const QVariantMap &his) {
    const auto find = [&](const QVariantMap &row) {
        const auto role = row["role"].toString();
        const auto wanted = role == "own" ? "against" : role == "against" ? "own" : "both";
        for (const auto &value : mine["rows"].toList())
            if (const auto own = value.toMap(); own["index"] == row["index"] && own["role"] == wanted)
                return own;
        return QVariantMap();
    };
    struct Choice {
        double weight;
        QVariantMap row;
    };
    std::vector<Choice> aim, avoid;
    for (const auto &value : his["rows"].toList()) {
        auto row = value.toMap();
        if (row["games"].toInt() < 5 || row["index"].toInt() == t64::PassedPawn)
            continue;
        const auto own = find(row);
        const int gap = row["gap"].toInt(), ownGap = own["gap"].toInt();
        row["mine"] = own;
        const double weight = row["weight"].toDouble() - own["weight"].toDouble();
        if (gap <= -4 && ownGap >= -2)
            aim.push_back({-weight, row});
        else if (gap >= 4 && ownGap <= 2)
            avoid.push_back({weight, row});
    }
    const auto best = [](std::vector<Choice> &choices) {
        std::ranges::sort(choices, std::greater{}, &Choice::weight);
        QVariantList rows;
        for (size_t i = 0; i < std::min<size_t>(4, choices.size()); ++i)
            rows << choices[i].row;
        return rows;
    };
    return {{"aim", best(aim)}, {"avoid", best(avoid)}};
}

// `profileIndex` négatif : l'adversaire en préparation, face au premier profil.
void Controller::requestTerrains(int profileIndex) {
    const bool opponent = profileIndex < 0;
    const auto names = opponent ? opponent_.value("names").toStringList() : profileNames(profileIndex);
    const auto mine = opponent ? profileNames(0) : QStringList();
    if (names.isEmpty()) {
        emit terrainsReady(profileIndex, {{"games", 0}});
        return;
    }
    const int asked = ++terrainAsked_;
    terrainStop_->store(true); // la demande précédente s'arrête au prochain paquet
    terrainStop_ = std::make_shared<std::atomic_bool>(false);
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, profileIndex, asked] {
        watcher->deleteLater();
        if (asked == terrainAsked_)
            emit terrainsReady(profileIndex, watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), names, mine, stop = terrainStop_]() -> QVariantMap {
        try {
            t64::Database db(path, t64::Database::readOnceKib);
            auto report = db.terrainReport(names, 20000, stop.get());
            if (!mine.isEmpty())
                report.insert(terrainPlan(db.terrainReport(mine, 20000, stop.get()), report));
            return report;
        } catch (const std::exception &e) {
            return {{"games", 0}, {"error", QString::fromUtf8(e.what())}};
        }
    }));
}

void Controller::requestEndings(int profileIndex) {
    const auto names = profileNames(profileIndex);
    const int asked = ++endingAsked_;
    endingStop_->store(true);
    if (names.isEmpty()) {
        emit endingsReady(profileIndex, {{"games", 0}});
        return;
    }
    endingStop_ = std::make_shared<std::atomic_bool>(false);
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, profileIndex, asked] {
        watcher->deleteLater();
        if (asked != endingAsked_)
            return;
        auto report = watcher->result();
        report["openings"] = withOpeningNames(report["openings"].toList());
        emit endingsReady(profileIndex, report);
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), names, stop = endingStop_]() -> QVariantMap {
        try {
            return t64::Database(path, t64::Database::readOnceKib).endingReport(names, stop);
        } catch (const std::exception &e) {
            return {{"games", 0}, {"error", QString::fromUtf8(e.what())}};
        }
    }));
}
