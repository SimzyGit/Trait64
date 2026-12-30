// SPDX-License-Identifier: AGPL-3.0-or-later
// Le démarrage : une seule fenêtre par dossier de données, un journal, un affichage de secours
// quand la carte graphique fait tomber le logiciel, et jamais de fermeture sans explication.
#pragma once
#include <QLocalServer>
#include <QLockFile>
#include <QObject>
#include <functional>

namespace t64 {
class Startup : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString detail READ detail CONSTANT)
    Q_PROPERTY(QString folder READ folder CONSTANT)
    Q_PROPERTY(QString copies READ copies NOTIFY copiesChanged)
public:
    explicit Startup(const QString &data);
    ~Startup() override;
    // Faux si une autre fenêtre est déjà ouverte sur ce dossier : elle vient alors au premier
    // plan. On attend quelques secondes celle qui finit de se fermer ; un lancement qui prend la
    // suite d'un autre (`successor`, mise à jour) attend plus longtemps, sans la rappeler.
    // `target` : le fichier ou le lien à ouvrir, que l'on confie alors à cette autre fenêtre.
    bool acquire(bool successor, const QString &target = {});
    void onShow(const std::function<void(const QString &target)> &show) { show_ = show; }
    // Combien de lancements de suite sont tombés avant d'avoir tenu quelques secondes.
    int crashes() const { return crashes_; }
    void settled(); // le logiciel tient : ce lancement est réussi
    // La fenêtre d'explication. Vrai s'il faut réessayer.
    bool explain(const QString &error);

    QString kind() const { return kind_; }
    QString detail() const { return detail_; }
    QString folder() const { return data_; }
    QString copies() const; // la place que rendraient les sauvegardes automatiques, vide s'il n'y en a pas
    Q_INVOKABLE void freeSpace();
    Q_INVOKABLE void openFolder() const;
    Q_INVOKABLE void retry();
signals:
    void copiesChanged();

private:
    QString serverName() const;
    QString marker() const { return data_ + "/demarrage.en-cours"; }
    QString data_, kind_, detail_;
    QLockFile lock_;
    QLocalServer server_;
    std::function<void(const QString &)> show_;
    int crashes_ = 0;
    bool retry_ = false, owned_ = false;
};
// Coupe le programme si la fermeture n'est pas finie après `ms` : une lecture de la base ne
// s'interrompt pas toujours, et un programme sans fenêtre empêcherait le lancement suivant.
// SQLite est fait pour cela, la séance et les réglages sont déjà écrits.
void limitShutdown(int ms);
} // namespace t64
