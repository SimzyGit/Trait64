// SPDX-License-Identifier: AGPL-3.0-or-later
// Un Repeater pour les listes posées directement dans un ColumnLayout, RowLayout, GridLayout
// ou StackLayout. Qt 6.4 y garde un pointeur vers une ligne détruite tant que la mise en page
// n'est pas refaite ; un redimensionnement entre-temps fermait le logiciel. La mise en page
// est donc refaite avant que la ligne ne soit détruite.
import QtQuick

Repeater {
    onItemRemoved: controller.settleLayout(parent)
}
