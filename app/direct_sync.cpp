// SPDX-License-Identifier: AGPL-3.0-or-later
#include "direct_sync.h"
#include "controller.h"
#include "direct_link.h"
#include "sealed.h"
#include "sync_data.h"
#include "syncbundle.h"

namespace t64 {
DirectSync::DirectSync(Controller &controller) : QObject(&controller), controller_(controller), link_(new DirectLink(this)) {
    patience_.setSingleShot(true);
    connect(&patience_, &QTimer::timeout, this, [this] { drop(tr("Personne ne s’est connecté : le code a expiré.")); });
    connect(link_, &DirectLink::received, this, [this] {
        patience_.stop();
        merge("incoming.t64z", false);
    });
    connect(link_, &DirectLink::fetched, this, [this] { merge("incoming.t64z", true); });
    connect(link_, &DirectLink::sent, this, [this] {
        folder_.reset();
        show({{"stage", "done"}});
    });
    connect(link_, &DirectLink::failed, this, [this] {
        drop(tr("L’autre appareil ne répond pas. Vérifiez que les deux sont sur le même réseau et que le code est encore affiché."));
    });
}

void DirectSync::show(const QVariantMap &state) {
    state_ = state;
    emit changed();
}

void DirectSync::drop(const QString &error) {
    patience_.stop();
    link_->close();
    folder_.reset();
    show({{"stage", ""}, {"error", error}});
}

void DirectSync::close() { drop({}); }

bool DirectSync::isLink(const QString &text) { return bool(DirectLink::parse(text)); }

bool DirectSync::ready() {
    if (controller_.busy()) {
        drop(tr("Un traitement est déjà en cours."));
        return false;
    }
    folder_ = std::make_unique<QTemporaryDir>();
    return folder_->isValid();
}

void DirectSync::open() {
    const auto address = homeAddress();
    if (address.isEmpty())
        return drop(tr("Cet appareil n’est relié à aucun réseau local."));
    if (!ready())
        return;
    code_ = freshInvitation();
    show({{"stage", "working"}});
    const auto bundle = folder_->filePath("outgoing.t64z");
    controller_.runSync(
        [bundle, code = code_, data = controller_.dataPath(), path = controller_.databasePath(),
         local = controller_.localSyncSettings()]() -> QVariantMap {
            try {
                Database db(path);
                if (const auto error = writeSyncBundle(bundle, gatherSync(db, data, {}, local), code); !error.isEmpty())
                    return {{"error", error}};
                return {{"quiet", true}};
            } catch (const std::exception &e) {
                return {{"error", QString::fromUtf8(e.what())}};
            }
        },
        [this, address, bundle](const QVariantMap &r) {
            if (!folder_) // refermé entre-temps : rien à annoncer
                return drop({});
            if (r.contains("error"))
                return drop(r["error"].toString());
            const auto link = link_->serve(address, code_, bundle, folder_->filePath("incoming.t64z"));
            if (link.isEmpty())
                return drop(tr("Impossible d’ouvrir une connexion sur le réseau local."));
            patience_.start(10 * 60 * 1000);
            show({{"stage", "waiting"}, {"link", link}, {"image", Controller::qrImage(link)}});
        });
}

void DirectSync::join(const QString &text) {
    const auto from = DirectLink::parse(text);
    if (!from)
        return drop(tr("Ce code n’est pas celui d’une synchronisation directe."));
    if (!ready())
        return;
    code_ = from.code;
    show({{"stage", "working"}});
    link_->fetch(from, folder_->filePath("incoming.t64z"));
}

// Fond le paquet reçu ; l'invité rend ensuite le tout, l'hôte s'arrête là.
void DirectSync::merge(const QString &file, bool answer) {
    if (!folder_)
        return; // refermé entre-temps
    if (controller_.busy())
        return drop(tr("Un traitement est déjà en cours."));
    show({{"stage", "working"}});
    const auto incoming = folder_->filePath(file), outgoing = folder_->filePath("answer.t64z");
    controller_.runSync(
        [=, code = code_, data = controller_.dataPath(), path = controller_.databasePath(),
         local = controller_.localSyncSettings()]() -> QVariantMap {
            try {
                SyncFiles files;
                if (const auto error = readSyncBundle(incoming, code, &files); !error.isEmpty())
                    return {{"error", error}};
                Database db(path);
                const auto out = mergeSync(db, data, files);
                if (answer)
                    if (const auto error = writeSyncBundle(outgoing, gatherSync(db, data, {}, local, out["remote"].toMap()), code);
                        !error.isEmpty())
                        return {{"error", error}};
                return out;
            } catch (const std::exception &e) {
                return {{"error", QString::fromUtf8(e.what())}};
            }
        },
        [this, answer, outgoing](const QVariantMap &r) {
            if (!folder_) // refermé entre-temps : rien à annoncer
                return drop({});
            if (r.contains("error"))
                return drop(r["error"].toString());
            if (answer)
                return link_->send(outgoing);
            link_->close();
            folder_.reset();
            show({{"stage", "done"}});
        });
}
} // namespace t64
