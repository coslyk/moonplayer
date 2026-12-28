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
import QtQuick.Controls
import QtQuick.Layouts
import com.github.coslyk.moonplayer

ScrollView {
    id: videoOptionsDialog
    
    property MpvObject mpvObject: null
    property bool isMaterialUI: Utils.environmentVariable("QT_QUICK_CONTROLS_STYLE") == "Material"
    property bool isWin11UI: Utils.environmentVariable("QT_QUICK_CONTROLS_STYLE") == "FluentWinUI3"
    clip: true

    // Common configuration of equalizer sliders
    component EqualizerSlider: Slider {
        from: -10
        to: 10
        value: 0
        stepSize: 1
        snapMode: Slider.SnapAlways
        Layout.fillWidth: true
    }

    ColumnLayout {
        // Disable video
        Label {
            text: qsTr("Video")
            font.bold: true
        }
        RowLayout {
            Button {
                text: qsTr("Enable")
                onClicked: mpvObject.setProperty("vid", "auto")
            }
            Button {
                text: qsTr("Disable")
                onClicked: mpvObject.setProperty("vid", "no")
            }
        }

        // Equalizer
        Label {
            text: qsTr("Equalizer")
            font.bold: true
        }

        GridLayout {
            columns: 3
            rowSpacing: isMaterialUI ? -10 : 10

            // Brightness
            Label { text: qsTr("Brightness") }
            EqualizerSlider {
                id: brightnessSlider
                onValueChanged: mpvObject.setProperty("brightness", Math.floor(value))
            }
            Label { text: brightnessSlider.value }

            // Contrast
            Label { text: qsTr("Contrast") }
            EqualizerSlider {
                id: contrastSlider
                onValueChanged: mpvObject.setProperty("contrast", Math.floor(value))
            }
            Label { text: contrastSlider.value }

            // Saturation
            Label { text: qsTr("Saturation") }
            EqualizerSlider {
                id: saturationSlider
                onValueChanged: mpvObject.setProperty("saturation", Math.floor(value))
            }
            Label { text: saturationSlider.value }

            // Gamma
            Label { text: qsTr("Gamma") }
            EqualizerSlider {
                id: gammaSlider
                onValueChanged: mpvObject.setProperty("gamma", Math.floor(value))
            }
            Label { text: gammaSlider.value }

            // Hue
            Label { text: qsTr("Hue") }
            EqualizerSlider {
                id: hueSlider
                onValueChanged: mpvObject.setProperty("hue", Math.floor(value))
            }
            Label { text: hueSlider.value }
        }

        // Video aspect
        Label {
            text: qsTr("Video aspect")
            font.bold: true
        }

        GridLayout {
            columns: 3
            rowSpacing: isMaterialUI ? -5 : 5
            Layout.fillWidth: isWin11UI
            Button { text: qsTr("Default"); Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 0) }
            Button { text: "4:3"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 4 / 3) }
            Button { text: "16:9"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 16 / 9) }
            Button { text: "16:10"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 16 / 10) }
            Button { text: "1.85:1"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 1.85) }
            Button { text: "2.35:1"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("video-aspect", 2.35) }
        }

        // Speed
        Label {
            text: qsTr("Speed")
            font.bold: true
        }

        GridLayout {
            columns: 3
            rowSpacing: isMaterialUI ? -5 : 5
            Layout.fillWidth: isWin11UI
            Button { text: "0.5x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 0.5) }
            Button { text: "0.75x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 0.75) }
            Button { text: "1x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 1) }
            Button { text: "1.25x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 1.25) }
            Button { text: "1.5x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 1.5) }
            Button { text: "2x"; Layout.fillWidth: isWin11UI; onClicked: mpvObject.setProperty("speed", 2) }
        }

        // Audio
        Label {
            text: qsTr("Audio")
            font.bold: true
        }

        RowLayout {
            Label { text: qsTr("Track:") }
            ComboBox {
                id: audioTrackComboBox
                model: mpvObject.audioTracks
            }
            Button {
                text: qsTr("Set")
                onClicked: mpv.setProperty("aid", audioTrackComboBox.currentIndex)
            }
        }
    }
}
