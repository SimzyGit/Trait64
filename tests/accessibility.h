// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'entendrait un lecteur d'écran : tout ce qui se clique, se coche ou se remplit doit
// porter un nom. On parcourt l'arbre d'accessibilité tel que Qt le donne à Orca, NVDA ou TalkBack.
#pragma once
#include <QPointer>
#include <QAccessible>
#include <QObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStringList>
#include <QTest>
#include <algorithm>

inline void collectSilent(QAccessibleInterface *node, QStringList &found, int depth = 0) {
    if (!node || depth > 80)
        return;
    const auto state = node->state();
    if (state.invisible)
        return;
    switch (node->role()) {
    case QAccessible::Button:
    case QAccessible::ButtonMenu:
    case QAccessible::CheckBox:
    case QAccessible::RadioButton:
    case QAccessible::ComboBox:
    case QAccessible::SpinBox:
    case QAccessible::Slider:
    case QAccessible::EditableText:
    case QAccessible::PageTab:
    case QAccessible::MenuItem:
    case QAccessible::ListItem:
    case QAccessible::Link:
        // « |◀ » ou « ⋯ » se voient, mais ne se lisent pas.
        if (std::ranges::none_of(node->text(QAccessible::Name) + node->text(QAccessible::Description),
                                 [](QChar c) { return c.isLetterOrNumber(); }) &&
            node->rect().width() > 0) {
            QString path;
            for (auto *object = node->object(); object && path.count('/') < 5; object = object->parent())
                path = '/' + (object->objectName().isEmpty() ? QString(object->metaObject()->className()).section('_', 0, 0) : object->objectName()) + path;
            found << qAccessibleRoleString(node->role()) + QString(" ") + path;
        }
        break;
    default:
        break;
    }
    for (int i = 0; i < node->childCount(); ++i)
        collectSilent(node->child(i), found, depth + 1);
}
inline QStringList silentControls(QObject *root) {
    QStringList found;
    collectSilent(QAccessible::queryAccessibleInterface(root), found);
    found.removeDuplicates();
    return found;
}
// Tab de commande en commande : on ne reste jamais coincé, et ce qui a le focus se voit.
// Rend la description du premier défaut, rien si le tour se fait.
inline QString keyboardTrap(QQuickWindow *window, int most = 60) {
    QList<QQuickItem *> seen;
    for (int i = 0; i < most; ++i) {
        auto *before = window->activeFocusItem();
        QTest::keyClick(window, Qt::Key_Tab);
        auto *item = window->activeFocusItem();
        if (!item)
            return "Tab ne mène nulle part";
        if (item == before)
            return seen.size() > 1 ? QString("Tab reste sur %1 %2").arg(item->metaObject()->className(), item->objectName()) : QString();
        if (seen.contains(item))
            return {};
        const auto shown = [item = QPointer<QQuickItem>(item)] { return item && item->isVisible() && item->width() * item->height() > 0; };
        // Une fenêtre qui s'ouvre sur une machine lente n'est pas encore posée.
        if (!QTest::qWaitFor(shown, 2000))
            return QString("Tab mène à une commande invisible, %1 %2").arg(item->metaObject()->className(), item->objectName());
        seen << item;
    }
    return {};
}
