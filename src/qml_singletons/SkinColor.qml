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
 
pragma Singleton

import QtQuick 2.7

QtObject {
    // Palette object
    property var sysPalette: SystemPalette { colorGroup: SystemPalette.Active }

    // theme from settings, 0 == Classic, 1 == Material, 2 == Win10, 3 == Win11
    property int theme: 1

    // Color scheme setting, matches Qt::ColorScheme:
    // 0 == Follow system, 1 == Light, 2 == Dark
    property int colorScheme: 2

    // Effective platform color scheme reported by QStyleHints:
    // 0 == Unknown, 1 == Light, 2 == Dark
    property int platformColorScheme: 0

    // System dark mode: prefer platform value, fall back to palette if unknown
    readonly property bool systemDark: platformColorScheme === 2 ? true
                                       : platformColorScheme === 1 ? false
                                       : (sysPalette.window.hsvValue < 0.3)

    // Dark mode, classic theme must follow system's settings
    readonly property bool darkMode: theme === 0 ? systemDark
                                     : colorScheme === 2 ? true
                                     : colorScheme === 1 ? false
                                     : systemDark

    // Colors for titlebar
    property color titlebar: darkMode ? "#E6404040" : "#d8e0e0e0"
    property color closeButton: "#fa564d"
    property color maxButton: "#ffbf39"
    property color minButton: "#53cb43"

    // Colors for controlbar and sidebar
    property color controlbar: theme === 3 ? (darkMode ? "#d02b2b2b" : "#d0f9f9f9")
                               : theme === 0 ? sysPalette.window
                               : darkMode ? "#d0303030" : "#d0e0e0e0"
    property color sidebar: theme === 3 ? (darkMode ? "#f02b2b2b" : "#f0f9f9f9")
                            : theme === 0 ? sysPalette.window
                            : darkMode ? "#f0303030" : "#f0e0e0e0"

    // Colors for window background
    property color windowBackground: theme === 3 ? (darkMode ? "#202020" : "#f3f3f3")
                                     : darkMode || theme === 0 ? "black" : "#fafafa"

    // Colors for listView
    property color listItemHovered: theme === 3 ? (darkMode ? "#2e2e2e" : "#eaeaea")
                                    : darkMode ? "#888888" : "#eeeeee"
    property color listItemSelected: theme === 3 ? (darkMode ? "#0078d4" : "#cce4f7")
                                   : darkMode ? "steelblue" : "lightsteelblue"
    property color listItemCurrentActive: theme === 3 ? (darkMode ? "#3a3a3a" : "#e5e5e5")
                                         : darkMode ? "grey" : "lightgrey"

    // Colors for file dialog
    property color fileItem: darkMode ? "grey" : "lightgrey"
    property color folderItem: darkMode ? "darkgoldenrod" : "wheat"
}
