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

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import com.github.coslyk.moonplayer

Item {
    id: playlist

    property bool isWin11UI: Utils.environmentVariable("QT_QUICK_CONTROLS_STYLE") == "FluentWinUI3"

    signal openFileRequested()
    signal openUrlRequested()

    function itemColor(index) {
        if (index === listView.currentIndex)
            return SkinColor.listItemSelected;
        if (index === PlaylistModel.playingIndex)
            return SkinColor.listItemCurrentActive;
        return "transparent";
    }

    GridLayout {
        anchors.fill: parent
        columns: 3

        Label {
            text: qsTr("Playlist")
            font.pointSize: 16
            font.bold: true
            Layout.columnSpan: 3
        }

        ScrollView {
            Layout.columnSpan: 3
            Layout.fillWidth: true
            Layout.fillHeight: true

            ListView {
                id: listView

                model: PlaylistModel
                delegate: Rectangle {
                    width: 150
                    height: 20
                    radius: 4
                    clip: true
                    color: itemColor(index)
                    Label { text: title }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: listView.currentIndex = index
                        onDoubleClicked: PlaylistModel.playItem(index)
                    }
                }
            }
        }

        Button {
            id: addButton
            text: qsTr("Add")
            Layout.fillWidth: isWin11UI
            onClicked: {
                addMenu.x = addButton.x
                addMenu.y = addButton.y - addMenu.height
                addMenu.open()
            }
        }

        Button {
            id: delButton
            text: qsTr("Del")
            Layout.fillWidth: isWin11UI
            onClicked: PlaylistModel.removeItem(listView.currentIndex)
        }

        Button {
            id: clearButton
            text: qsTr("Clear")
            Layout.fillWidth: isWin11UI
            onClicked: PlaylistModel.clear()
        }
    }

    Menu {
        id: addMenu
        width: 100
        MenuItem {
            text: qsTr("File...")
            onTriggered: openFileRequested()
        }
        MenuItem {
            text: qsTr("Url...")
            onTriggered: openUrlRequested()
        }
    }
}
