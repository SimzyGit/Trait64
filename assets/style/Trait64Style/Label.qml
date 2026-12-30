// SPDX-License-Identifier: AGPL-3.0-or-later
// L'étiquette de Qt, en texte simple : celles qui mettent en forme le demandent.
import QtQuick
import QtQuick.Templates as T

T.Label {
    textFormat: Text.PlainText
    color: palette.windowText
    linkColor: palette.link
}
