pragma Singleton
import QtQuick

QtObject {
    id: root

    property bool darkMode: true

    readonly property color bg:              darkMode ? "#1B1A1F" : "#ECE7E2"
    readonly property color barBg:           darkMode ? "#16151A" : "#E4DDD6"
    readonly property color cardBg:          darkMode ? "#2F2D34" : "#FFFFFF"
    readonly property color cardInnerBorder: darkMode ? "#2F2D34" : "#2B2A30"
    readonly property color cardHalo:        darkMode ? "#2F2D34" : "#FFFFFF"
    readonly property color cardOuterBorder: darkMode ? "#ECE7E2" : "#D9D1CA"
    readonly property color insetBg:         darkMode ? "#1F1E23" : "#F5F1ED"
    readonly property color inputBg:         darkMode ? "#1F1E23" : "#FFFFFF"
    readonly property color modalOverlay:    darkMode ? Qt.rgba(12/255, 11/255, 16/255, 0.78) : Qt.rgba(43/255, 42/255, 48/255, 0.48)

    readonly property color ink:             darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color muted:           darkMode ? "#B8ACA5" : "#6E625C"
    readonly property color descText:        darkMode ? "#D6CCC5" : "#4A403B"
    readonly property color sfx:             darkMode ? "#E0AE95" : "#6B4A3F"
    readonly property color sakura:          "#F6C3C3"
    readonly property color blush:           darkMode ? "#D9696F" : "#E58C8C"
    readonly property color cocoa:           "#6B4A3F"
    readonly property color dangerRed:       "#D9534F"

    readonly property color ringOff:         darkMode ? "#8A8089" : "#B5ABA4"
    readonly property color ringOn:          darkMode ? "#F6C3C3" : "#E58C8C"
    readonly property color dialBgOff:       darkMode ? "#47434F" : "#2B2A30"
    readonly property color dialBgOn:        darkMode ? "#F6C3C3" : "#2B2A30"
    readonly property color dialInnerBorder: darkMode ? "#2F2D34" : "#FFFFFF"
    readonly property color dialIconOff:     "#ECE7E2"
    readonly property color dialIconOn:      darkMode ? "#1B1A1F" : "#F6C3C3"
    readonly property color cordTipBg:       darkMode ? "#2F2D34" : "#ECE7E2"

    readonly property color logoBg:          darkMode ? "#ECE7E2" : "#FFFFFF"
    readonly property color logoInnerBorder: darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color logoOuterBorder: darkMode ? "#2F2D34" : "#D9D1CA"

    readonly property color btnOffBg:        "#F6C3C3"
    readonly property color btnOffFg:        darkMode ? "#1B1A1F" : "#2B2A30"
    readonly property color btnOffBorder:    darkMode ? "#F6C3C3" : "#2B2A30"
    readonly property color btnOffShade:     darkMode ? "#A8696F" : "#2B2A30"

    readonly property color btnOnBg:         darkMode ? "#2F2D34" : "#FFFFFF"
    readonly property color btnOnFg:         darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color btnOnBorder:     darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color btnOnShade:      darkMode ? "#ECE7E2" : "#2B2A30"

    readonly property color pillBg:          darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color pillFg:          darkMode ? "#1B1A1F" : "#ECE7E2"
    readonly property color pillHover:       darkMode ? "#F6C3C3" : "#443F49"

    readonly property color modeActiveBg:    darkMode ? "#ECE7E2" : "#2B2A30"
    readonly property color modeActiveFg:    darkMode ? "#1B1A1F" : "#FFFFFF"
    readonly property color modeIdleBg:      darkMode ? "#2F2D34" : "#FFFFFF"
    readonly property color modeIdleFg:      darkMode ? "#ECE7E2" : "#2B2A30"

    readonly property color divider:         darkMode ? Qt.rgba(236/255, 231/255, 226/255, 0.14) : Qt.rgba(43/255, 42/255, 48/255, 0.14)
    readonly property color hoverTint:       darkMode ? Qt.rgba(236/255, 231/255, 226/255, 0.10) : Qt.rgba(43/255, 42/255, 48/255, 0.08)

    readonly property string fontFamily:     "M PLUS Rounded 1c"
    readonly property string handwrittenFont:"Yomogi"
    readonly property string monoFont:       "DM Mono"
}
