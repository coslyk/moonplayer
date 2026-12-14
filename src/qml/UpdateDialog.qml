/* Copyright 2013-2020 Yikun Liu <cos.lyk@gmail.com>
 *
 * This program is free software: you can redistribute it
 * and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be
 * useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see http://www.gnu.org/licenses/.
 */

import QtQuick 2.7
import QtQuick.Controls 2.3
import QtQuick.Layouts 1.3
import com.github.coslyk.moonplayer 1.0

Dialog {
    id: updateDialog

    width: 600
    height: 220
    modal: true
    closePolicy: Popup.NoAutoClose

    header: RowLayout {
        Label {
            text: qsTr("Update plugins")
            font.pointSize: 16
            font.bold: true
            Layout.fillWidth: true
            Layout.topMargin: 16
            Layout.leftMargin: 16
        }
        Button {
            visible: !Updater.running
            implicitWidth: 16
            implicitHeight: 16
            Layout.topMargin: 16
            Layout.rightMargin: 16
            background: Rectangle { color: SkinColor.closeButton; radius: 8; anchors.fill: parent }
            onClicked: updateDialog.close()
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            wrapMode: Text.WordWrap
            text: Updater.statusText
        }

        Label {
            visible: Updater.errorText.length > 0
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            wrapMode: Text.WordWrap
            color: "#fa564d"
            text: Updater.errorText
        }

        ProgressBar {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            from: 0
            to: 100
            value: Updater.progress
            indeterminate: Updater.indeterminate
        }

        Item { Layout.fillHeight: true }
    }

    Connections {
        target: Updater
        function onStarted() { updateDialog.open(); }
    }
}
