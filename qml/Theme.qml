pragma Singleton
import QtQuick

QtObject {
    id: root

    // Balanced Frosted Acrylic Glass Palette matching yuyudns-seffaf.html
    readonly property color windowGlass:     Qt.rgba(26/255, 28/255, 36/255, 0.52)
    readonly property color windowBorder:    Qt.rgba(1, 1, 1, 0.18)
    readonly property color barBg:           Qt.rgba(10/255, 11/255, 16/255, 0.42)
    readonly property color panelGlass:      Qt.rgba(1, 1, 1, 0.075)
    readonly property color panelBorder:     Qt.rgba(1, 1, 1, 0.14)

    readonly property color btnBg:           Qt.rgba(1, 1, 1, 0.09)
    readonly property color btnHover:        Qt.rgba(1, 1, 1, 0.16)
    readonly property color btnActive:       Qt.rgba(1, 1, 1, 0.05)
    readonly property color btnBorder:       Qt.rgba(1, 1, 1, 0.15)
    readonly property color divider:         Qt.rgba(1, 1, 1, 0.10)

    readonly property color accent:          "#4cc2ff"
    readonly property color accentHover:     "#6ccdff"
    readonly property color accentDarkText:  "#00263a"
    readonly property color accentGreen:     "#4cd98a"
    readonly property color accentGreenText: "#7ee0a9"
    readonly property color accentAmber:     "#f59e0b"
    readonly property color dangerRed:       "#c42b1c"

    readonly property color textPrimary:     "#f3f3f5"
    readonly property color textSecondary:   "#cbced8"
    readonly property color textMuted:       "#9a9ca5"

    readonly property string fontFamily:     "Segoe UI Variable Text"
    readonly property string monoFont:       "Cascadia Mono"
}
