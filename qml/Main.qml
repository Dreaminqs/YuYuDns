import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YuYuDNS

ApplicationWindow {
    id: window
    width: 960
    height: 680
    minimumWidth: 900
    minimumHeight: 650
    visible: true
    title: "YuYuDNS"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: "transparent"

    property bool forceQuitting: false
    property bool showDnsModal: false
    property bool showToolsModal: false
    property bool showChangelogModal: false
    property bool showUpdateModal: false
    property bool showCloseModal: false
    readonly property bool activelyVisible: window.visible
                                            && window.visibility !== Window.Minimized
                                            && window.visibility !== Window.Hidden

    function currentProfile() {
        var list = dnsEngine.dnsProfiles;
        var idx = dnsEngine.selectedProfileIndex;
        if (list && idx >= 0 && idx < list.length) {
            return list[idx];
        }
        return {
            name: "Cloudflare",
            primaryIp: "1.1.1.1",
            secondaryIp: "1.0.0.1",
            latencyMs: -1
        };
    }

    function modeDescription() {
        var m = dnsEngine.connectionMode;
        if (m === 3) return I18n.t("descFull");
        if (m === 0) return I18n.t("descHttps");
        if (m === 1) return I18n.t("descQuic");
        return I18n.t("descLocal");
    }

    function formattedAdapterDns() {
        var raw = dnsEngine.activeAdapterDns;
        if (!raw || raw === "") return "DHCP";
        return raw.replace(/,\s*/g, " · ");
    }

    onClosing: function(close) {
        if (!forceQuitting && (dnsEngine.connected || dnsEngine.connecting)) {
            close.accepted = false;
            window.showCloseModal = true;
        } else {
            dnsEngine.prepareForQuit();
        }
    }

    Connections {
        target: updateManager
        function onUpdateCheckFinished(updateAvailable, version, silent) {
            if (updateAvailable) {
                window.showUpdateModal = true;
            }
        }
    }

    Connections {
        target: trayManager
        function onRequestRestoreWindow() {
            trayManager.restoreTargetWindow();
        }
        function onRequestQuit() {
            window.forceQuitting = true;
            dnsEngine.prepareForQuit();
            Qt.quit();
        }
    }

    // Reusable Glass Button matching .b and .b.a / .b.g in yuyudns-seffaf.html
    component GlassButton: Rectangle {
        id: gbtn
        property string text: ""
        property bool accentFill: false
        property bool ghost: false
        property color textColorOverride: "transparent"
        property int pixelSize: 14
        signal clicked()

        implicitHeight: 44
        implicitWidth: btnLabel.implicitWidth + 36
        radius: 8

        color: {
            if (accentFill) {
                return gArea.pressed ? "#3ab3f0" : (gArea.containsMouse ? Theme.accentHover : Theme.accent);
            }
            if (ghost) {
                return gArea.containsMouse ? Qt.rgba(1, 1, 1, 0.10) : "transparent";
            }
            if (gArea.pressed) return Theme.btnActive;
            return gArea.containsMouse ? Theme.btnHover : Theme.btnBg;
        }

        border.width: ghost ? 0 : 1
        border.color: accentFill ? Theme.accent : Theme.btnBorder

        // Subtle top highlight / bottom shadow edge
        Rectangle {
            visible: !gbtn.ghost && !gbtn.accentFill
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 6
            anchors.rightMargin: 6
            height: 1
            color: Qt.rgba(0, 0, 0, 0.18)
        }

        Text {
            id: btnLabel
            anchors.centerIn: parent
            text: gbtn.text
            font.family: Theme.fontFamily
            font.pixelSize: gbtn.pixelSize
            font.weight: Font.DemiBold
            color: {
                if (gbtn.textColorOverride.a > 0) return gbtn.textColorOverride;
                if (gbtn.accentFill) return Theme.accentDarkText;
                if (gbtn.ghost) return "#cfd1d8";
                return gArea.pressed ? "#c9cbd2" : Theme.textPrimary;
            }
        }

        MouseArea {
            id: gArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: gbtn.clicked()
        }
    }

    // Reusable Pill Switch matching input[type=checkbox] (44x24) in yuyudns-seffaf.html
    component GlassSwitch: Rectangle {
        id: sw
        property bool checked: false
        signal toggled(bool newValue)

        width: 44
        height: 24
        radius: 12
        color: checked ? Theme.accent : "transparent"
        border.width: 1
        border.color: checked ? Theme.accent : Theme.textMuted

        Behavior on color { ColorAnimation { duration: 150 } }

        Rectangle {
            width: 14
            height: 14
            radius: 7
            y: 5
            x: sw.checked ? 25 : 5
            color: sw.checked ? Theme.accentDarkText : "#cfd1d8"
            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: sw.toggled(!sw.checked)
        }
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Frosted Glass Root Container (960x680)
    // ═══════════════════════════════════════════════════════════════════════
    Rectangle {
        id: glassFrame
        anchors.fill: parent
        radius: trayManager.windowMaximized ? 0 : 10
        color: Qt.rgba(26/255, 28/255, 36/255, dnsEngine.glassOpacity)
        border.color: Theme.windowBorder
        border.width: trayManager.windowMaximized ? 0 : 1
        clip: true

        // ───────────────────────────────────────────────────────────────────
        // 1. Top Title Bar (48px - Native Aero Snap HTCAPTION handled in Win32)
        // ───────────────────────────────────────────────────────────────────
        Rectangle {
            id: topBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 48
            color: Theme.barBg

            // Left Brand Logo Badge (36x36 Frosted Avatar Pill) + Title
            Row {
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 11

                Rectangle {
                    width: 36
                    height: 36
                    radius: 10
                    anchors.verticalCenter: parent.verticalCenter
                    color: Qt.rgba(1, 1, 1, 0.13)
                    border.width: 1
                    border.color: Qt.rgba(76/255, 194/255, 255/255, 0.34)
                    clip: true

                    AnimatedImage {
                        id: headerGifLogo
                        anchors.fill: parent
                        anchors.margins: 2
                        visible: dnsEngine.customLogoUrl !== ""
                        source: dnsEngine.customLogoUrl
                        playing: visible && window.activelyVisible
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }

                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        visible: dnsEngine.customLogoUrl === ""
                        source: "qrc:/qt/qml/YuYuDNS/assets/header_logo.png"
                        sourceSize: Qt.size(128, 128)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                    }
                }

                Text {
                    text: "YuYuDNS"
                    color: "#eef0f6"
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            // Right Window Controls (48x48)
            Row {
                id: winControlsRow
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom

                // Minimize
                Rectangle {
                    width: 48
                    height: parent.height
                    color: minMa.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"
                    Rectangle {
                        width: 11
                        height: 1.4
                        color: "#e6e7eb"
                        anchors.centerIn: parent
                    }
                    MouseArea {
                        id: minMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: trayManager.minimizeWindow()
                    }
                }

                // Maximize / Restore
                Rectangle {
                    width: 48
                    height: parent.height
                    color: maxMa.containsMouse ? Qt.rgba(1, 1, 1, 0.12) : "transparent"

                    Canvas {
                        id: maxIconCanvas
                        width: 12
                        height: 12
                        anchors.centerIn: parent
                        property bool isMax: trayManager.windowMaximized
                        onIsMaxChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            ctx.strokeStyle = "#e6e7eb";
                            ctx.lineWidth = 1.2;
                            if (isMax) {
                                // Restore icon (overlapping windows)
                                ctx.strokeRect(3.5, 1.5, 7.0, 7.0);
                                ctx.clearRect(1.0, 3.5, 7.5, 7.5);
                                ctx.strokeRect(1.5, 3.5, 7.0, 7.0);
                            } else {
                                // Single maximize square
                                ctx.strokeRect(1.5, 1.5, 9.0, 9.0);
                            }
                        }
                    }

                    MouseArea {
                        id: maxMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: trayManager.toggleMaximizeWindow()
                    }
                }

                // Close
                Rectangle {
                    width: 48
                    height: parent.height
                    color: closeMa.containsMouse ? Theme.dangerRed : "transparent"
                    Canvas {
                        width: 10
                        height: 10
                        anchors.centerIn: parent
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            ctx.strokeStyle = "#e6e7eb";
                            ctx.lineWidth = 1.2;
                            ctx.beginPath();
                            ctx.moveTo(0, 0); ctx.lineTo(10, 10);
                            ctx.moveTo(10, 0); ctx.lineTo(0, 10);
                            ctx.stroke();
                        }
                    }
                    MouseArea {
                        id: closeMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: window.close()
                    }
                }
            }
        }

        // ───────────────────────────────────────────────────────────────────
        // 2. Main Two-Column Content Area
        // ───────────────────────────────────────────────────────────────────
        RowLayout {
            anchors.top: topBar.bottom
            anchors.bottom: footerBar.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 28
            spacing: 36

            // ═══════════════════════════════════════════════════════════════
            // LEFT COLUMN: Shield Power Panel (300px)
            // ═══════════════════════════════════════════════════════════════
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                radius: 14
                color: Theme.panelGlass
                border.color: dnsEngine.connected
                              ? Qt.rgba(76/255, 217/255, 138/255, 0.35)
                              : Theme.panelBorder
                border.width: 1

                Column {
                    anchors.centerIn: parent
                    spacing: 6

                    // 200x200 Dotted Ring + Inner Circle + 120x120 Glass Power Button
                    Item {
                        width: 200
                        height: 200
                        anchors.horizontalCenter: parent.horizontalCenter

                        Canvas {
                            id: ringCanvas
                            anchors.fill: parent
                            property bool isOn: dnsEngine.connected
                            property bool isWait: dnsEngine.connecting
                            onIsOnChanged: requestPaint()
                            onIsWaitChanged: requestPaint()

                            RotationAnimator on rotation {
                                running: dnsEngine.connecting && window.activelyVisible
                                loops: Animation.Infinite
                                from: 0
                                to: 360
                                duration: 9000
                            }

                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.reset();
                                var cx = 100, cy = 100;

                                // Outer dotted circle r=92 matching stroke-dasharray="1.5 7.2" stroke-width="4"
                                var dotCount = 66;
                                ctx.fillStyle = isOn
                                                ? "rgba(76, 217, 138, 0.55)"
                                                : (isWait ? "rgba(76, 194, 255, 0.50)" : "rgba(255, 255, 255, 0.22)");
                                for (var i = 0; i < dotCount; i++) {
                                    var ang = (i / dotCount) * Math.PI * 2;
                                    var dx = cx + Math.cos(ang) * 92;
                                    var dy = cy + Math.sin(ang) * 92;
                                    ctx.beginPath();
                                    ctx.arc(dx, dy, 2.0, 0, Math.PI * 2);
                                    ctx.fill();
                                }

                                // Inner translucent circle r=76
                                ctx.beginPath();
                                ctx.arc(cx, cy, 76, 0, Math.PI * 2);
                                ctx.fillStyle = isOn ? "rgba(76, 217, 138, 0.07)" : "rgba(255, 255, 255, 0.05)";
                                ctx.fill();
                                ctx.lineWidth = 1;
                                ctx.strokeStyle = isOn ? "rgba(76, 217, 138, 0.28)" : "rgba(255, 255, 255, 0.14)";
                                ctx.stroke();
                            }
                        }

                        // 120x120 Center Circular Power Button
                        Rectangle {
                            id: orbBtn
                            x: 40
                            y: 40
                            width: 120
                            height: 120
                            radius: 60
                            clip: true
                            color: orbMouse.pressed
                                   ? Qt.rgba(1, 1, 1, 0.07)
                                   : (orbMouse.containsMouse ? Qt.rgba(1, 1, 1, 0.15) : Qt.rgba(1, 1, 1, 0.10))
                            border.width: 1
                            border.color: dnsEngine.connected
                                          ? Qt.rgba(76/255, 217/255, 138/255, 0.50)
                                          : Qt.rgba(1, 1, 1, 0.20)

                            AnimatedImage {
                                anchors.centerIn: parent
                                width: 82
                                height: 82
                                visible: dnsEngine.showLogoInOrb && dnsEngine.customLogoUrl !== ""
                                source: dnsEngine.customLogoUrl
                                playing: visible && window.activelyVisible
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Image {
                                anchors.centerIn: parent
                                width: 82
                                height: 82
                                visible: dnsEngine.showLogoInOrb && dnsEngine.customLogoUrl === ""
                                source: "qrc:/qt/qml/YuYuDNS/assets/logo.png"
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Canvas {
                                width: 46
                                height: 46
                                anchors.centerIn: parent
                                visible: !dnsEngine.showLogoInOrb
                                property color strokeCol: dnsEngine.connected
                                                          ? Theme.accentGreen
                                                          : (dnsEngine.connecting ? Theme.accentAmber : Theme.accent)
                                onStrokeColChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    ctx.strokeStyle = strokeCol;
                                    ctx.lineWidth = 3.2;
                                    ctx.lineCap = "round";

                                    // Top vertical stem: M12 3v8.5 (scaled 24->46)
                                    var s = 46.0 / 24.0;
                                    ctx.beginPath();
                                    ctx.moveTo(12 * s, 3.2 * s);
                                    ctx.lineTo(12 * s, 11.5 * s);
                                    ctx.stroke();

                                    // Arc: a8 8 0 1 0 11.4 0
                                    ctx.beginPath();
                                    ctx.arc(12 * s, 12.6 * s, 7.8 * s, -Math.PI * 0.26, Math.PI * 1.26, false);
                                    ctx.stroke();
                                }
                            }

                            MouseArea {
                                id: orbMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.toggleConnection()
                            }
                        }
                    }

                    Item { width: 1; height: 6 }

                    // Main Status Heading (26px Bold)
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: dnsEngine.connected
                              ? I18n.t("shieldOn")
                              : (dnsEngine.connecting ? I18n.t("shieldConnecting") : I18n.t("shieldOff"))
                        color: dnsEngine.connected ? Theme.accentGreenText : Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: 26
                        font.weight: Font.Bold
                    }

                    // Status Subtitle (13px)
                    Text {
                        width: 252
                        anchors.horizontalCenter: parent.horizontalCenter
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: dnsEngine.connected
                              ? (dnsEngine.uptimeString + (dnsEngine.coloCity !== "" ? (" · " + dnsEngine.coloCity) : ""))
                              : (dnsEngine.connecting ? dnsEngine.statusText : I18n.t("readySubtitle"))
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }

                    Item { width: 1; height: 8 }

                    // Primary Connect / Disconnect Button (220px)
                    GlassButton {
                        width: 220
                        anchors.horizontalCenter: parent.horizontalCenter
                        accentFill: !dnsEngine.connected && !dnsEngine.connecting
                        text: (dnsEngine.connected || dnsEngine.connecting)
                              ? I18n.t("disconnectBtn")
                              : I18n.t("connectBtn")
                        onClicked: dnsEngine.toggleConnection()
                    }

                    Item { width: 1; height: 12 }

                    // Bottom Exit IP & Latency Key-Value Rows (220px)
                    Column {
                        width: 220
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 8

                        RowLayout {
                            width: parent.width
                            Text {
                                text: I18n.t("exitIp")
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: (dnsEngine.connected && dnsEngine.exitIp !== "") ? dnsEngine.exitIp : "—"
                                color: Theme.textSecondary
                                font.family: Theme.monoFont
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }

                        RowLayout {
                            width: parent.width
                            Text {
                                text: I18n.t("latency")
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: (dnsEngine.connected && dnsEngine.currentLatencyMs > 0)
                                      ? (dnsEngine.currentLatencyMs + " ms")
                                      : "— ms"
                                color: (dnsEngine.connected && dnsEngine.currentLatencyMs > 0)
                                       ? Theme.accentGreenText
                                       : Theme.textSecondary
                                font.family: Theme.monoFont
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }
                    }
                }
            }

            // ═══════════════════════════════════════════════════════════════
            // RIGHT COLUMN: Controls & Settings
            // ═══════════════════════════════════════════════════════════════
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                // ── Section 1: Bağlantı Modu (Segmented Control) ──
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 9

                    Text {
                        text: I18n.t("connModeHeader")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        height: 52
                        radius: 10
                        color: Qt.rgba(0, 0, 0, 0.30)
                        border.color: Qt.rgba(1, 1, 1, 0.10)
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 4
                            spacing: 4

                            Repeater {
                                model: [
                                    { modeVal: 3, labelKey: "segFull" },
                                    { modeVal: 0, labelKey: "segHttps" },
                                    { modeVal: 1, labelKey: "segQuic" },
                                    { modeVal: 2, labelKey: "segLocal" }
                                ]

                                delegate: Rectangle {
                                    id: segPill
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: 7
                                    readonly property bool active: dnsEngine.connectionMode === modelData.modeVal
                                    color: active
                                           ? Qt.rgba(1, 1, 1, 0.17)
                                           : (segMa.containsMouse ? Qt.rgba(1, 1, 1, 0.07) : "transparent")
                                    border.width: active ? 1 : 0
                                    border.color: Qt.rgba(1, 1, 1, 0.22)

                                    Text {
                                        anchors.centerIn: parent
                                        text: I18n.t(modelData.labelKey)
                                        color: segPill.active ? "#ffffff" : (segMa.containsMouse ? "#e6e7eb" : Theme.textSecondary)
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        id: segMa
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: dnsEngine.connectionMode = modelData.modeVal
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: window.modeDescription()
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                    }
                }

                // Divider .hr
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                // ── Section 2: DNS Sunucusu & Canlı DoH Sorgusu ──
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 9

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: I18n.t("dnsHeader")
                            color: Theme.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                        }
                        Item { Layout.fillWidth: true }

                        GlassButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 13
                            textColorOverride: Theme.accent
                            text: dnsEngine.benchmarking ? I18n.t("benchmarking") : I18n.t("benchmarkAll")
                            onClicked: {
                                if (!dnsEngine.benchmarking) {
                                    dnsEngine.runDnsBenchmark();
                                    window.showDnsModal = true;
                                }
                            }
                        }
                    }

                    // 60px DNS Provider Selector Button
                    Rectangle {
                        Layout.fillWidth: true
                        height: 60
                        radius: 8
                        color: dnsSelMa.pressed
                               ? Theme.btnActive
                               : (dnsSelMa.containsMouse ? Theme.btnHover : Theme.btnBg)
                        border.color: Theme.btnBorder
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 14

                            Column {
                                Layout.fillWidth: true
                                spacing: 3

                                Row {
                                    spacing: 8
                                    Text {
                                        text: window.currentProfile().name
                                        color: Theme.textPrimary
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                    }
                                    Rectangle {
                                        visible: window.currentProfile().latencyMs > 0
                                        height: 18
                                        width: latTxt.implicitWidth + 12
                                        radius: 9
                                        color: Qt.rgba(76/255, 217/255, 138/255, 0.16)
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: latTxt
                                            anchors.centerIn: parent
                                            text: window.currentProfile().latencyMs + " ms"
                                            color: Theme.accentGreenText
                                            font.family: Theme.monoFont
                                            font.pixelSize: 11
                                        }
                                    }
                                }

                                Text {
                                    text: window.currentProfile().primaryIp + " · " + window.currentProfile().secondaryIp + " · DoH"
                                    color: Theme.textSecondary
                                    font.family: Theme.monoFont
                                    font.pixelSize: 12
                                }
                            }

                            Text {
                                text: I18n.t("changeBtn")
                                color: Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }

                            Canvas {
                                width: 14
                                height: 14
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    ctx.strokeStyle = "#cbced8";
                                    ctx.lineWidth = 2.2;
                                    ctx.lineCap = "round";
                                    ctx.lineJoin = "round";
                                    ctx.beginPath();
                                    ctx.moveTo(3, 5);
                                    ctx.lineTo(7, 9);
                                    ctx.lineTo(11, 5);
                                    ctx.stroke();
                                }
                            }
                        }

                        MouseArea {
                            id: dnsSelMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: window.showDnsModal = true
                        }
                    }

                    // DoH Query Input + Sorgula Button
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Layout.fillWidth: true
                            height: 44
                            radius: 8
                            color: Qt.rgba(0, 0, 0, 0.30)
                            border.color: Qt.rgba(1, 1, 1, 0.16)
                            border.width: 1
                            clip: true

                            // 2px #4cc2ff bottom underline matching yuyudns-seffaf.html
                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 2
                                color: Theme.accent
                            }

                            Text {
                                visible: dohInput.text.length === 0
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                verticalAlignment: Text.AlignVCenter
                                text: I18n.t("domainPlaceholder")
                                color: Theme.textMuted
                                font.family: Theme.monoFont
                                font.pixelSize: 13
                                elide: Text.ElideRight
                            }

                            TextInput {
                                id: dohInput
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                verticalAlignment: TextInput.AlignVCenter
                                text: ""
                                color: Theme.textPrimary
                                font.family: Theme.monoFont
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                selectByMouse: true
                                onAccepted: dnsEngine.testDohDomain(dohInput.text)
                            }
                        }

                        GlassButton {
                            text: I18n.t("queryBtn")
                            onClicked: dnsEngine.testDohDomain(dohInput.text)
                        }
                    }

                    Text {
                        visible: dnsEngine.dohTestResult !== ""
                        Layout.fillWidth: true
                        text: dnsEngine.dohTestResult
                        color: dnsEngine.dohTestLatencyMs > 0 ? Theme.accentGreenText : Theme.textSecondary
                        font.family: Theme.monoFont
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }

                // Divider .hr
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                // ── Section 3: Windows Ağ Kartı · Wi-Fi ──
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 9

                    Text {
                        text: I18n.t("adapterHeaderPrefix") + (dnsEngine.activeAdapterName !== "" ? dnsEngine.activeAdapterName.toUpperCase() : "WI-FI")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                    }

                    Text {
                        Layout.fillWidth: true
                        text: dnsEngine.systemActionMessage !== ""
                              ? dnsEngine.systemActionMessage
                              : (I18n.t("currentDnsPrefix") + window.formattedAdapterDns())
                        color: dnsEngine.systemActionMessage !== ""
                               ? (dnsEngine.systemActionSuccess ? Theme.accentGreenText : Theme.accentAmber)
                               : Theme.textSecondary
                        font.family: Theme.monoFont
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        GlassButton {
                            Layout.fillWidth: true
                            text: I18n.t("applyDnsBtn")
                            onClicked: dnsEngine.applySystemAdapterDns()
                        }

                        GlassButton {
                            Layout.fillWidth: true
                            text: I18n.t("resetDhcpBtn")
                            onClicked: dnsEngine.resetSystemAdapterDns()
                        }
                    }
                }

                // Divider .hr
                Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                // ── Section 4: Campus / Gov Direct Bypass Switch ──
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    Column {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            text: I18n.t("campusTitle")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: I18n.t("campusDesc")
                            color: Theme.textSecondary
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                    }

                    GlassSwitch {
                        checked: dnsEngine.bypassCampusDomains
                        onToggled: function(v) { dnsEngine.bypassCampusDomains = v; }
                    }
                }
            }
        }

        // ───────────────────────────────────────────────────────────────────
        // 3. Bottom Status Footer Bar (48px)
        // ───────────────────────────────────────────────────────────────────
        Rectangle {
            id: footerBar
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 48
            color: Theme.barBg

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 16

                // Proxy & DoH Ports
                Text {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: "Proxy " + dnsEngine.localProxyEndpoint + " · DoH " + dnsEngine.localDohEndpoint
                    color: Theme.textSecondary
                    font.family: Theme.monoFont
                    font.pixelSize: 12
                }

                // Right Changelog, Tools & Language Buttons
                Item {
                    implicitWidth: changelogBtn.implicitWidth
                    implicitHeight: 34

                    GlassButton {
                        id: changelogBtn
                        ghost: true
                        implicitHeight: 34
                        implicitWidth: 92
                        pixelSize: 12
                        text: I18n.t("changelogBtn")
                        onClicked: {
                            window.showChangelogModal = true;
                            updateManager.fetchChangelog(false);
                        }
                    }

                    Rectangle {
                        visible: updateManager.updateAvailable
                        width: 7
                        height: 7
                        radius: 4
                        color: Theme.accent
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 5
                        anchors.rightMargin: 6
                    }
                }

                GlassButton {
                    ghost: true
                    implicitHeight: 36
                    pixelSize: 13
                    text: I18n.t("toolsBtn")
                    onClicked: window.showToolsModal = true
                }

                GlassButton {
                    ghost: true
                    implicitHeight: 36
                    implicitWidth: 46
                    pixelSize: 13
                    text: dnsEngine.language.toUpperCase()
                    onClicked: dnsEngine.language = (dnsEngine.language === "tr" ? "en" : "tr")
                }
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // MODAL 1: DNS Server Picker & Benchmark Sheet
        // ═══════════════════════════════════════════════════════════════════
        Rectangle {
            visible: window.showDnsModal
            anchors.fill: parent
            color: Qt.rgba(6/255, 8/255, 14/255, 0.72)
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showDnsModal = false
            }

            Rectangle {
                width: 540
                implicitHeight: dnsModalCol.implicitHeight + 36
                anchors.centerIn: parent
                radius: 14
                color: "#1b1d26"
                border.color: Qt.rgba(1, 1, 1, 0.18)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: dnsModalCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: I18n.t("dnsModalTitle")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Bold
                        }
                        Item { Layout.fillWidth: true }

                        GlassButton {
                            visible: dnsEngine.fastestProfileIndex >= 0
                            implicitHeight: 34
                            pixelSize: 12
                            accentFill: true
                            text: I18n.t("pickFastest")
                            onClicked: {
                                dnsEngine.selectFastestProfile();
                                window.showDnsModal = false;
                            }
                        }

                        GlassButton {
                            implicitHeight: 34
                            pixelSize: 12
                            text: dnsEngine.benchmarking ? I18n.t("benchmarking") : I18n.t("benchmarkAll")
                            onClicked: dnsEngine.runDnsBenchmark()
                        }
                    }

                    Repeater {
                        model: dnsEngine.dnsProfiles

                        delegate: Rectangle {
                            Layout.fillWidth: true
                            height: 54
                            radius: 8
                            readonly property bool sel: modelData.isSelected
                            color: sel ? Qt.rgba(76/255, 194/255, 255/255, 0.16)
                                       : (pMa.containsMouse ? Theme.btnHover : Theme.btnBg)
                            border.color: sel ? Theme.accent : Theme.btnBorder
                            border.width: 1

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 14
                                anchors.rightMargin: 14
                                spacing: 10

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Row {
                                        spacing: 8
                                        Text {
                                            text: modelData.name
                                            color: Theme.textPrimary
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Text {
                                            text: modelData.badge
                                            color: Theme.accent
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                    }
                                    Text {
                                        text: modelData.primaryIp + " · " + modelData.secondaryIp + " · " + modelData.dohUrl
                                        color: Theme.textSecondary
                                        font.family: Theme.monoFont
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        width: 380
                                    }
                                }

                                Text {
                                    visible: modelData.latencyMs !== -1
                                    text: modelData.latencyMs > 0 ? (modelData.latencyMs + " ms") : "—"
                                    color: modelData.latencyMs > 0 ? Theme.accentGreenText : Theme.textMuted
                                    font.family: Theme.monoFont
                                    font.pixelSize: 12
                                    font.weight: Font.Bold
                                }
                            }

                            MouseArea {
                                id: pMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    dnsEngine.selectDnsProfile(modelData.index);
                                    if (modelData.id !== "custom") {
                                        window.showDnsModal = false;
                                    }
                                }
                            }
                        }
                    }

                    // Custom DNS clean 2-row inputs (clipped so long URLs never overflow)
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 7
                                clip: true
                                color: Qt.rgba(0, 0, 0, 0.35)
                                border.color: Theme.btnBorder
                                TextInput {
                                    id: cIp1
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customPrimaryIp
                                    color: Theme.textPrimary
                                    font.family: Theme.monoFont
                                    font.pixelSize: 12
                                    selectByMouse: true
                                    clip: true
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 7
                                clip: true
                                color: Qt.rgba(0, 0, 0, 0.35)
                                border.color: Theme.btnBorder
                                TextInput {
                                    id: cIp2
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customSecondaryIp
                                    color: Theme.textPrimary
                                    font.family: Theme.monoFont
                                    font.pixelSize: 12
                                    selectByMouse: true
                                    clip: true
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 7
                                clip: true
                                color: Qt.rgba(0, 0, 0, 0.35)
                                border.color: Theme.btnBorder
                                TextInput {
                                    id: cDoh
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customDohUrl
                                    color: Theme.textPrimary
                                    font.family: Theme.monoFont
                                    font.pixelSize: 11
                                    selectByMouse: true
                                    clip: true
                                }
                            }

                            GlassButton {
                                implicitHeight: 36
                                pixelSize: 12
                                accentFill: true
                                text: I18n.t("customDnsSave")
                                onClicked: {
                                    dnsEngine.saveCustomDns(cIp1.text, cIp2.text, cDoh.text);
                                    window.showDnsModal = false;
                                }
                            }
                        }
                    }
                }
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // MODAL 2: Tools & Animated GIF Logo Customizer
        // ═══════════════════════════════════════════════════════════════════
        Rectangle {
            visible: window.showToolsModal
            anchors.fill: parent
            color: Qt.rgba(6/255, 8/255, 14/255, 0.72)
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showToolsModal = false
            }

            Rectangle {
                width: 500
                implicitHeight: toolsModalCol.implicitHeight + 36
                anchors.centerIn: parent
                radius: 14
                color: "#1b1d26"
                border.color: Qt.rgba(1, 1, 1, 0.18)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: toolsModalCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: I18n.t("toolsModalTitle")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Bold
                        }
                        Item { Layout.fillWidth: true }
                        GlassButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 13
                            text: I18n.t("closeBtn")
                            onClicked: window.showToolsModal = false
                        }
                    }

                    // Custom Animated GIF / PNG Logo Section
                    Text {
                        text: I18n.t("logoSection")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Rectangle {
                            width: 52
                            height: 52
                            radius: 10
                            color: Qt.rgba(1, 1, 1, 0.08)
                            border.color: Theme.btnBorder
                            border.width: 1

                            AnimatedImage {
                                anchors.fill: parent
                                anchors.margins: 6
                                visible: dnsEngine.customLogoUrl !== ""
                                source: dnsEngine.customLogoUrl
                                playing: visible && window.showToolsModal
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }

                            Image {
                                anchors.fill: parent
                                anchors.margins: 5
                                visible: dnsEngine.customLogoUrl === ""
                                source: "qrc:/qt/qml/YuYuDNS/assets/header_logo.png"
                                sourceSize: Qt.size(128, 128)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                mipmap: true
                            }
                        }

                        GlassButton {
                            Layout.fillWidth: true
                            accentFill: true
                            text: I18n.t("pickLogoBtn")
                            onClicked: dnsEngine.chooseCustomLogo()
                        }

                        GlassButton {
                            visible: dnsEngine.customLogoUrl !== ""
                            text: I18n.t("resetLogoBtn")
                            onClicked: dnsEngine.resetCustomLogo()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("orbLogoSwitch")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                        GlassSwitch {
                            checked: dnsEngine.showLogoInOrb
                            onToggled: function(v) { dnsEngine.showLogoInOrb = v; }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                    // Network Repair Tools
                    Text {
                        text: I18n.t("netToolsSection")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        GlassButton {
                            Layout.fillWidth: true
                            pixelSize: 12
                            text: I18n.t("flushDnsBtn")
                            onClicked: dnsEngine.flushDnsCache()
                        }
                        GlassButton {
                            Layout.fillWidth: true
                            pixelSize: 12
                            text: I18n.t("resetProxyBtn")
                            onClicked: dnsEngine.emergencyResetProxy()
                        }
                        GlassButton {
                            Layout.fillWidth: true
                            pixelSize: 12
                            text: I18n.t("renewWarpBtn")
                            onClicked: dnsEngine.regenerateWarpIdentity()
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("traySwitch")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                        GlassSwitch {
                            checked: dnsEngine.minimizeToTray
                            onToggled: function(v) { dnsEngine.minimizeToTray = v; }
                        }
                    }
                }
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // MODAL 3: Live GitHub Changelog & Update Check Sheet
        // ═══════════════════════════════════════════════════════════════════
        Rectangle {
            visible: window.showChangelogModal
            anchors.fill: parent
            color: Qt.rgba(6/255, 8/255, 14/255, 0.72)
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showChangelogModal = false
            }

            Rectangle {
                width: 560
                height: 490
                anchors.centerIn: parent
                radius: 14
                color: "#1b1d26"
                border.color: Qt.rgba(1, 1, 1, 0.18)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            text: I18n.t("changelogTitle")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Bold
                        }

                        Rectangle {
                            height: 20
                            width: verBadgeTxt.implicitWidth + 12
                            radius: 10
                            color: Qt.rgba(76/255, 194/255, 255/255, 0.16)
                            Text {
                                id: verBadgeTxt
                                anchors.centerIn: parent
                                text: "v" + updateManager.currentVersion
                                color: Theme.accent
                                font.family: Theme.monoFont
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }

                        Item { Layout.fillWidth: true }

                        GlassButton {
                            implicitHeight: 32
                            pixelSize: 12
                            text: updateManager.checking ? I18n.t("checkingUpdate") : I18n.t("checkUpdateBtn")
                            onClicked: updateManager.checkForUpdates(false)
                        }

                        GlassButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 12
                            text: I18n.t("refreshBtn")
                            onClicked: updateManager.fetchChangelog(true)
                        }

                        GlassButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 12
                            text: I18n.t("closeBtn")
                            onClicked: window.showChangelogModal = false
                        }
                    }

                    // Update status bar inside Changelog modal
                    Rectangle {
                        visible: updateManager.statusMessage !== ""
                        Layout.fillWidth: true
                        height: 36
                        radius: 8
                        color: updateManager.updateAvailable
                               ? Qt.rgba(76/255, 194/255, 255/255, 0.14)
                               : Qt.rgba(1, 1, 1, 0.05)
                        border.width: 1
                        border.color: updateManager.updateAvailable
                                      ? Qt.rgba(76/255, 194/255, 255/255, 0.35)
                                      : Qt.rgba(1, 1, 1, 0.10)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 8
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: updateManager.statusMessage
                                color: updateManager.updateAvailable ? Theme.accent : Theme.textSecondary
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            GlassButton {
                                visible: updateManager.updateAvailable && !updateManager.downloading
                                accentFill: true
                                implicitHeight: 26
                                pixelSize: 11
                                text: I18n.t("updateNowBtn")
                                onClicked: {
                                    window.showChangelogModal = false;
                                    window.showUpdateModal = true;
                                }
                            }
                        }
                    }

                    // Error or loading state
                    Text {
                        visible: updateManager.changelogError !== ""
                        Layout.fillWidth: true
                        text: updateManager.changelogError
                        color: Theme.accentAmber
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    // Scrollable commit list
                    ListView {
                        id: commitList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 8
                        model: updateManager.changelogItems

                        Text {
                            visible: commitList.count === 0 && updateManager.changelogError === ""
                            anchors.centerIn: parent
                            text: I18n.t("noCommitsYet")
                            color: Theme.textMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }

                        delegate: Rectangle {
                            width: commitList.width
                            implicitHeight: commitCol.implicitHeight + 18
                            radius: 8
                            color: cMa.containsMouse ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(1, 1, 1, 0.045)
                            border.width: 1
                            border.color: Qt.rgba(1, 1, 1, 0.10)

                            Column {
                                id: commitCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 10
                                spacing: 4

                                RowLayout {
                                    width: parent.width
                                    spacing: 8

                                    Rectangle {
                                        height: 18
                                        width: shaTxt.implicitWidth + 10
                                        radius: 5
                                        color: Qt.rgba(76/255, 194/255, 255/255, 0.14)
                                        Text {
                                            id: shaTxt
                                            anchors.centerIn: parent
                                            text: modelData.sha
                                            color: Theme.accent
                                            font.family: Theme.monoFont
                                            font.pixelSize: 11
                                        }
                                    }

                                    Text {
                                        text: modelData.author
                                        color: Theme.textMuted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }

                                    Item { Layout.fillWidth: true }

                                    Text {
                                        text: modelData.date
                                        color: Theme.textMuted
                                        font.family: Theme.monoFont
                                        font.pixelSize: 11
                                    }
                                }

                                Text {
                                    width: parent.width
                                    text: modelData.title
                                    color: Theme.textPrimary
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    wrapMode: Text.WordWrap
                                }
                            }

                            MouseArea {
                                id: cMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (modelData.url && modelData.url !== "") {
                                        Qt.openUrlExternally(modelData.url);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // MODAL 4: Auto-Update Dialog (same workflow as YuYuInstaller)
        // ═══════════════════════════════════════════════════════════════════
        Rectangle {
            visible: window.showUpdateModal
            anchors.fill: parent
            color: Qt.rgba(6/255, 8/255, 14/255, 0.76)
            z: 60

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (!updateManager.downloading && !updateManager.installing) window.showUpdateModal = false;
                }
            }

            Rectangle {
                width: 460
                implicitHeight: updCol.implicitHeight + 36
                anchors.centerIn: parent
                radius: 14
                color: "#1b1d26"
                border.color: Qt.rgba(76/255, 194/255, 255/255, 0.35)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: updCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: I18n.t("updateModalTitle")
                            color: Theme.textPrimary
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Bold
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "v" + updateManager.currentVersion + " → " + updateManager.latestVersion
                            color: Theme.accent
                            font.family: Theme.monoFont
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }

                    Text {
                        visible: updateManager.releaseNotes !== ""
                        Layout.fillWidth: true
                        text: updateManager.releaseNotes
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        maximumLineCount: 8
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        text: updateManager.statusMessage
                        color: Theme.textSecondary
                        font.family: Theme.monoFont
                        font.pixelSize: 12
                    }

                    // Download progress bar
                    Rectangle {
                        visible: updateManager.downloading || updateManager.downloadProgress > 0
                        Layout.fillWidth: true
                        height: 8
                        radius: 4
                        color: Qt.rgba(1, 1, 1, 0.10)
                        clip: true

                        Rectangle {
                            height: parent.height
                            width: parent.width * (updateManager.downloadProgress / 100.0)
                            radius: 4
                            color: Theme.accent
                            Behavior on width { NumberAnimation { duration: 120 } }
                        }
                    }

                    RowLayout {
                        visible: !updateManager.installing
                        Layout.fillWidth: true
                        spacing: 10

                        GlassButton {
                            Layout.fillWidth: true
                            visible: !updateManager.downloading && !updateManager.installing
                            text: I18n.t("updateLaterBtn")
                            onClicked: window.showUpdateModal = false
                        }

                        GlassButton {
                            Layout.fillWidth: true
                            visible: updateManager.downloading && !updateManager.installing
                            text: I18n.t("cancelBtn")
                            onClicked: {
                                updateManager.cancelDownload();
                                window.showUpdateModal = false;
                            }
                        }

                        GlassButton {
                            Layout.fillWidth: true
                            visible: !updateManager.downloading && !updateManager.installing
                            accentFill: true
                            text: I18n.t("updateNowBtn")
                            onClicked: updateManager.startDownloadAndInstall()
                        }
                    }
                }
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // MODAL 5: Close Confirmation Dialog (when tunnel is active)
        // ═══════════════════════════════════════════════════════════════════
        Rectangle {
            visible: window.showCloseModal
            anchors.fill: parent
            color: Qt.rgba(6/255, 8/255, 14/255, 0.76)
            z: 70

            MouseArea {
                anchors.fill: parent
                onClicked: window.showCloseModal = false
            }

            Rectangle {
                width: 340
                implicitHeight: closeCol.implicitHeight + 32
                anchors.centerIn: parent
                radius: 12
                color: "#1b1d26"
                border.color: Qt.rgba(1, 1, 1, 0.18)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: closeCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("closeModalTitle")
                        color: Theme.textPrimary
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("closeModalBody")
                        color: Theme.textSecondary
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 7

                        GlassButton {
                            Layout.fillWidth: true
                            implicitHeight: 36
                            pixelSize: 13
                            accentFill: true
                            text: I18n.t("closeKeepTrayBtn")
                            onClicked: {
                                window.showCloseModal = false;
                                window.hide();
                                trayManager.showNotification(I18n.t("trayBalloonTitle"), I18n.t("trayBalloonMsg"));
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 7

                            GlassButton {
                                Layout.fillWidth: true
                                implicitHeight: 36
                                pixelSize: 12
                                textColorOverride: "#ff7b72"
                                text: I18n.t("closeResetQuitBtn")
                                onClicked: {
                                    window.showCloseModal = false;
                                    window.forceQuitting = true;
                                    dnsEngine.prepareForQuit();
                                    Qt.quit();
                                }
                            }

                            GlassButton {
                                implicitWidth: 76
                                implicitHeight: 36
                                pixelSize: 12
                                ghost: true
                                text: I18n.t("cancelBtn")
                                onClicked: window.showCloseModal = false
                            }
                        }
                    }
                }
            }
        }
    }
}
