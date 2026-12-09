pragma Singleton
import QtQuick

QtObject {
    id: root

    readonly property color bgBase:       "#070b14"
    readonly property color bgSidebar:    "#0a101d"
    readonly property color bgCard:       "#0f1728"
    readonly property color bgCardHover:  "#141f35"
    readonly property color bgInput:      "#090e1a"

    readonly property color borderDim:    "#1b2740"
    readonly property color borderBright: "#283a5e"

    readonly property color accent:       "#00e5ff"
    readonly property color accentGreen:  "#10b981"
    readonly property color accentAmber:  "#f59e0b"
    readonly property color accentRed:    "#ef4444"
    readonly property color accentPurple: "#8b5cf6"

    readonly property color textPrimary:   "#f1f5f9"
    readonly property color textSecondary: "#94a3b8"
    readonly property color textMuted:     "#64748b"

    readonly property int radiusSm: 6
    readonly property int radiusMd: 10
    readonly property int radiusLg: 14

    readonly property string fontFamily: "Segoe UI"
}
