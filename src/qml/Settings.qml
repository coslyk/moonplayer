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
import Qt.labs.settings 1.0 as QSettings
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import com.github.coslyk.moonplayer

Item {
    id: settingsRoot
    property bool initialized: false

    // Player settings
    QSettings.Settings {
        id: playerSettings
        category: "player"
        property alias color_scheme: darkModeComboBox.currentIndex
        property alias theme: themeComboBox.currentIndex
        property alias url_open_mode: openUrlComboBox.currentIndex
        property alias autoplay: autoplayCheckBox.checked
        property alias stop_screensaver: stopScreensaverCheckBox.checked
    }
    
    // Video settings
    QSettings.Settings {
        id: videoSettings
        category: "video"
        property alias hwdec: hwdecComboBox.currentIndex
    }
    
    // Danmaku settings
    QSettings.Settings {
        id: danmakuSettings
        category: "danmaku"
        property alias alpha: alphaSpinBox.value
        property alias dm: dmSpinBox.value
        property alias ds: dsSpinBox.value
        property alias font_family: fontDialog.selectedFont.family
        property alias font_size: fontDialog.selectedFont.pointSize
    }
    
    // Network settings
    QSettings.Settings {
        id: networkSettings
        category: "network"
        property alias limit_cache: limitCacheCheckBox.checked
        property alias forward_cache: forwardCacheSpinBox.value
        property alias backward_cache: backwardCacheSpinBox.value
        property alias proxy_type: proxyModeComboBox.currentIndex
        property alias proxy: proxyInput.text
        property alias proxy_only_for_parsing: proxyParsingOnlyCheckBox.checked
        property string cookies_from_browser: ""
        onProxyChanged: accessManager.setupProxy(proxy_type, proxy, proxy_only_for_parsing)
        onProxy_typeChanged: accessManager.setupProxy(proxy_type, proxy, proxy_only_for_parsing)
        onProxy_only_for_parsingChanged: accessManager.setupProxy(proxy_type, proxy, proxy_only_for_parsing)
    }
    
    // Downloader settings
    QSettings.Settings {
        id: downloaderSettings
        category: "downloader"
        property url save_to: Utils.movieLocation()
        property alias max_threads: maxThreadsSpinBox.value
    }

    Connections {
        target: Utils
        function onColorSchemeChanged() {
            SkinColor.platformColorScheme = Utils.colorScheme;
        }
    }

    // Apply skin settings at init
    Component.onCompleted: {
        SkinColor.theme = playerSettings.theme;
        SkinColor.colorScheme = playerSettings.color_scheme;
        SkinColor.platformColorScheme = Utils.colorScheme;
        settingsRoot.initialized = true;
    }

    // Headers of setting sections
    component SectionLabel: Label {
        font.bold: true
        font.pointSize: 16
        Layout.columnSpan: 2
    }

    ScrollView {
        anchors.fill: parent
        clip: true
        
        GridLayout {
            columns: 2
            columnSpacing: 10
            
            // Interface
            SectionLabel { text: qsTr("Interface") }

            Label { text: qsTr("Theme") + " (*):" }
            ComboBox {
                id: themeComboBox
                // FluentWinUI3 is a Windows 11 style and may be missing from
                // Linux distributions' Qt Quick Controls packages.
                model: Qt.platform.os === "windows" ? [ "Classic", "Material", "Win10", "Win11" ]
                                                    : [ "Classic", "Material", "Win10" ]
                currentIndex: 1
            }

            Label { text: qsTr("Dark mode") + ":" }
            ComboBox {
                id: darkModeComboBox
                model: [ qsTr("Follow system"), qsTr("Light"), qsTr("Dark") ]
                currentIndex: 2
                enabled: themeComboBox.currentIndex !== 0
                onCurrentIndexChanged: {
                    if (settingsRoot.initialized) {
                        SkinColor.colorScheme = currentIndex;
                        Utils.setColorScheme(currentIndex);
                    }
                }
            }
            
            Label { text: qsTr("(*): Restart needed"); Layout.columnSpan: 2 }
            
            // Play
            SectionLabel { text: qsTr("Play"); Layout.topMargin: 20 }

            Label { text: qsTr("Open URL:") }
            ComboBox {
                id: openUrlComboBox
                model: [ qsTr("Question"), qsTr("Play"), qsTr("Download") ]
            }

            CheckBox {
                id: autoplayCheckBox
                text: qsTr("Play videos after being added to playlist")
                checked: true
                Layout.columnSpan: 2
            }

            CheckBox {
                id: stopScreensaverCheckBox
                text: qsTr("Prevent the screen from turning off while playing")
                checked: true
                Layout.columnSpan: 2
            }

            // Video and audio
            SectionLabel { text: qsTr("Video"); Layout.topMargin: 20 }

            Label { text: qsTr("Decode") + " (*):" }
            ComboBox {
                id: hwdecComboBox
                model: [ "auto", "vaapi", "vdpau", "nvdec" ]
            }
            
            Label { text: qsTr("(*): Restart needed"); Layout.columnSpan: 2 }

            // Danmaku
            SectionLabel { text: qsTr("Danmaku"); Layout.topMargin: 20 }
            
            Label { text: qsTr("Font:"); Layout.columnSpan: 2 }
            Button {
                id: fontButton
                text: fontDialog.selectedFont.family + "," + fontDialog.selectedFont.pointSize
                Layout.columnSpan: 2
                onClicked: fontDialog.open()
            }
            FontDialog {
                id: fontDialog
                title: qsTr("Please choose a font for Danmaku")
            }
            
            Label { text: qsTr("Alpha (%):"); Layout.columnSpan: 2 }
            SpinBox { id: alphaSpinBox; from: 0; to: 100; value: 100; Layout.columnSpan: 2 }
            
            Label { text: qsTr("Duration of scrolling comment:") + " (*)"; Layout.columnSpan: 2 }
            SpinBox { id: dmSpinBox; from: 0; to: 100; value: 0; Layout.columnSpan: 2 }
            
            Label { text: qsTr("Duration of still comment:"); Layout.columnSpan: 2 }
            SpinBox { id: dsSpinBox; from: 0; to: 100; value: 6; Layout.columnSpan: 2 }
            
            Label { text: "(*): " + qsTr("Set to 0 to let MoonPlayer choose automatically."); Layout.columnSpan: 2 }

            // Cache
            SectionLabel { text: qsTr("Cache"); Layout.topMargin: 20 }

            CheckBox {
                id: limitCacheCheckBox
                text: qsTr("Limit cache size (Restart needed)")
                Layout.columnSpan: 2
            }

            Label { text: qsTr("Forward (MB):"); enabled: limitCacheCheckBox.checked }
            SpinBox {
                id: forwardCacheSpinBox
                from: 1
                to: 200
                value: 50
                implicitWidth: 140
                enabled: limitCacheCheckBox.checked
            }

            Label { text: qsTr("Backward (MB):"); enabled: limitCacheCheckBox.checked }
            SpinBox {
                id: backwardCacheSpinBox
                from: 1
                to: 200
                value: 50
                implicitWidth: 140
                enabled: limitCacheCheckBox.checked
            }

            // Proxy
            SectionLabel { text: qsTr("Proxy"); Layout.topMargin: 20 }

            Label { text: qsTr("Proxy mode:"); Layout.columnSpan: 2 }
            ComboBox {
                id: proxyModeComboBox
                model: [ "no", "http", "socks5" ]
                Layout.columnSpan: 2
            }
            
            Label { text: qsTr("Proxy:"); Layout.columnSpan: 2 }
            TextField {
                id: proxyInput
                selectByMouse: true
                Layout.columnSpan: 2
                Layout.fillWidth: true
                color: !text.match(/^[A-Za-z0-9\.]+:\d+$/) ? "red" : SkinColor.darkMode ? "white" : "black"
            }
            
            Label {
                text: qsTr("Note: Socks5 is not supported by online videos.")
                wrapMode: Text.WordWrap
                Layout.columnSpan: 2
            }
            
            CheckBox {
                id: proxyParsingOnlyCheckBox
                text: qsTr("Use proxy only for parsing videos")
                Layout.columnSpan: 2
            }

            // Cookies
            SectionLabel { text: qsTr("Cookies"); Layout.topMargin: 20 }

            Label { text: qsTr("Cookies from browser:"); Layout.columnSpan: 2 }
            ComboBox {
                id: cookiesFromBrowserComboBox
                model: [ qsTr("Disabled"), "chrome", "chromium", "edge", "firefox", "brave", "opera", "vivaldi", "whale", "safari" ]
                Layout.columnSpan: 2
                currentIndex: {
                    const index = model.indexOf(networkSettings.cookies_from_browser);
                    return index >= 0 ? index : 0;
                }
                onActivated: networkSettings.cookies_from_browser = currentIndex === 0 ? "" : model[currentIndex]
            }

            // Downloader
            SectionLabel { text: qsTr("Downloader"); Layout.topMargin: 20 }
            
            Label { text: qsTr("Maximum number of threads:"); Layout.columnSpan: 2 }
            SpinBox { id: maxThreadsSpinBox; from: 0; to: 100; value: 5; Layout.columnSpan: 2 }
            
            Label { text: qsTr("Save to:"); Layout.columnSpan: 2 }
            Button {
                id: saveToButton
                text: downloaderSettings.save_to.toString().replace("file://", "")
                Layout.columnSpan: 2
                onClicked: folderDialog.open()
                // Flatpak version is sandboxed and has no permission to access other folders
                enabled: Utils.environmentVariable("FLATPAK_SANDBOX_DIR") == ""
            }
            FolderDialog {
                id: folderDialog
                title: "Please choose a folder"
                currentFolder: Utils.movieLocation()
                onAccepted: downloaderSettings.save_to = selectedFolder
            }

            // Website settings
            SectionLabel { text: qsTr("Website settings"); Layout.topMargin: 20 }
            Label { text: qsTr("Quality choice:"); Layout.columnSpan: 2 }
            ComboBox {
                id: qualityComboBox
                model: WebsiteSettings.websites
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Remove")
                Layout.columnSpan: 2
                onClicked: {
                    if (qualityComboBox.currentIndex !== -1)
                        WebsiteSettings.remove(WebsiteSettings.websites[qualityComboBox.currentIndex]);
                }
            }
        }
    }
}
