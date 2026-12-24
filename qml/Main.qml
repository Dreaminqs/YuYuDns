import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import YuYuDNS

ApplicationWindow {
    id: window
    width: 980
    height: 700
    minimumWidth: 920
    minimumHeight: 660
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

    Binding {
        target: Theme
        property: "darkMode"
        value: dnsEngine.darkTheme
    }

    function currentProfile() {
        var list = dnsEngine.dnsProfiles;
        var idx = dnsEngine.selectedProfileIndex;
        if (list && idx >= 0 && idx < list.length) {
            return list[idx];
        }
        return {
            id: "cloudflare",
            name: "Cloudflare 1.1.1.1",
            primaryIp: "1.1.1.1",
            secondaryIp: "1.0.0.1",
            latencyMs: -1
        };
    }

    function profileInitial(id) {
        if (id === "cloudflare") return "C";
        if (id === "google") return "G";
        if (id === "adguard") return "A";
        if (id === "opendns") return "O";
        if (id === "controld") return "D";
        return "★";
    }

    function modeDescription() {
        var m = dnsEngine.connectionMode;
        if (m === 3) return I18n.t("descFull");
        if (m === 4) return I18n.t("descWg");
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

    component StickerCard: Rectangle {
        id: stkCard
        property int cardRadius: 22
        property real tilt: 0

        radius: cardRadius
        color: Theme.cardBg
        border.width: 2
        border.color: Theme.cardInnerBorder
        rotation: tilt

        Rectangle {
            z: -1
            anchors.fill: parent
            anchors.margins: Theme.darkMode ? -4 : -5
            radius: stkCard.cardRadius + 4
            color: Theme.cardHalo
            border.width: 2
            border.color: Theme.cardOuterBorder
        }
    }

    component StickerLogo: Rectangle {
        id: sLogo
        property int boxRadius: 14
        property real tilt: 0
        property bool allowCustom: true

        radius: boxRadius + 3
        color: Theme.logoBg
        border.width: 2
        border.color: Theme.logoOuterBorder
        rotation: tilt

        Rectangle {
            anchors.fill: parent
            anchors.margins: 3
            radius: sLogo.boxRadius
            color: Theme.logoBg
            border.width: 2
            border.color: Theme.logoInnerBorder
            clip: true

            AnimatedImage {
                anchors.fill: parent
                anchors.margins: 3
                visible: sLogo.allowCustom && dnsEngine.customLogoUrl !== ""
                source: dnsEngine.customLogoUrl
                playing: visible && window.activelyVisible
                fillMode: Image.PreserveAspectFit
                smooth: true
            }

            Image {
                anchors.fill: parent
                anchors.margins: 3
                visible: !sLogo.allowCustom || dnsEngine.customLogoUrl === ""
                source: "qrc:/qt/qml/YuYuDNS/assets/header_logo.png"
                sourceSize: Qt.size(160, 160)
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }
        }
    }

    component KurumiButton: Rectangle {
        id: kbtn
        property string text: ""
        property bool primaryPink: false
        property bool darkPill: false
        property bool ghost: false
        property color textColorOverride: "transparent"
        property int pixelSize: 13
        signal clicked()

        implicitHeight: 40
        implicitWidth: kLabel.implicitWidth + 32
        radius: 999

        color: {
            if (primaryPink) return kMa.pressed ? Theme.blush : Theme.sakura;
            if (darkPill) return kMa.containsMouse ? Theme.pillHover : Theme.pillBg;
            if (ghost) return kMa.containsMouse ? Theme.hoverTint : "transparent";
            return kMa.containsMouse ? Theme.hoverTint : Theme.insetBg;
        }
        border.width: (ghost || darkPill) ? 0 : 2
        border.color: primaryPink ? Theme.ink : Theme.ink

        Text {
            id: kLabel
            anchors.centerIn: parent
            text: kbtn.text
            font.family: Theme.fontFamily
            font.pixelSize: kbtn.pixelSize
            font.weight: Font.ExtraBold
            color: {
                if (kbtn.textColorOverride.a > 0) return kbtn.textColorOverride;
                if (kbtn.primaryPink) return "#1B1A1F";
                if (kbtn.darkPill) return Theme.pillFg;
                return Theme.ink;
            }
        }

        MouseArea {
            id: kMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: kbtn.clicked()
        }
    }

    component WavyLink: Item {
        id: wLink
        property string text: ""
        property color textColor: Theme.ink
        property int pixelSize: 13
        signal clicked()

        implicitWidth: wTxt.implicitWidth + 8
        implicitHeight: wTxt.implicitHeight + 10

        Text {
            id: wTxt
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 2
            text: wLink.text
            color: wMa.containsMouse ? Theme.sakura : wLink.textColor
            font.family: Theme.fontFamily
            font.pixelSize: wLink.pixelSize
            font.weight: Font.ExtraBold
        }

        Canvas {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: wTxt.bottom
            anchors.topMargin: 1
            width: wTxt.implicitWidth
            height: 5
            property color col: wMa.containsMouse ? Theme.sakura : wLink.textColor
            onColChanged: requestPaint()
            onWidthChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                ctx.strokeStyle = col;
                ctx.lineWidth = 1.6;
                ctx.lineCap = "round";
                ctx.beginPath();
                var step = 6;
                var mid = 2.5;
                var amp = 1.4;
                ctx.moveTo(0, mid);
                var up = true;
                for (var x = 0; x < width; x += step) {
                    var nx = Math.min(x + step, width);
                    var cx = (x + nx) / 2;
                    ctx.quadraticCurveTo(cx, up ? mid - amp : mid + amp, nx, mid);
                    up = !up;
                }
                ctx.stroke();
            }
        }

        MouseArea {
            id: wMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: wLink.clicked()
        }
    }

    component KurumiSwitch: Rectangle {
        id: sw
        property bool checked: false
        signal toggled(bool newValue)

        width: 48
        height: 26
        radius: 13
        color: checked ? Theme.sakura : Theme.insetBg
        border.width: 2
        border.color: Theme.ink

        Behavior on color { ColorAnimation { duration: 160 } }

        Rectangle {
            width: 16
            height: 16
            radius: 8
            y: 5
            x: sw.checked ? 26 : 6
            color: sw.checked ? "#1B1A1F" : Theme.ink
            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: sw.toggled(!sw.checked)
        }
    }

    Rectangle {
        id: rootFrame
        anchors.fill: parent
        radius: trayManager.windowMaximized ? 0 : 12
        color: Theme.bg
        border.color: Theme.cardOuterBorder
        border.width: trayManager.windowMaximized ? 0 : 1
        clip: true

        Behavior on color { ColorAnimation { duration: 220 } }

        Rectangle {
            id: topBar
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 50
            color: Theme.barBg

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.divider
            }

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 11

                StickerLogo {
                    width: 36
                    height: 36
                    boxRadius: 10
                    anchors.verticalCenter: parent.verticalCenter
                }

                Row {
                    spacing: 8
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        text: "YuYuDNS"
                        color: Theme.ink
                        font.pixelSize: 16
                        font.weight: Font.ExtraBold
                        font.family: Theme.fontFamily
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "v" + updateManager.currentVersion
                        color: Theme.muted
                        font.pixelSize: 11
                        font.family: Theme.monoFont
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }

            Row {
                id: winControlsRow
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom

                Rectangle {
                    width: 48
                    height: parent.height
                    color: minMa.containsMouse ? Theme.hoverTint : "transparent"
                    Rectangle {
                        width: 11
                        height: 1.6
                        color: Theme.ink
                        anchors.centerIn: parent
                    }
                    MouseArea {
                        id: minMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: trayManager.minimizeWindow()
                    }
                }

                Rectangle {
                    width: 48
                    height: parent.height
                    color: maxMa.containsMouse ? Theme.hoverTint : "transparent"

                    Canvas {
                        id: maxIconCanvas
                        width: 12
                        height: 12
                        anchors.centerIn: parent
                        property bool isMax: trayManager.windowMaximized
                        property color strokeCol: Theme.ink
                        onIsMaxChanged: requestPaint()
                        onStrokeColChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            ctx.strokeStyle = strokeCol;
                            ctx.lineWidth = 1.4;
                            if (isMax) {
                                ctx.strokeRect(3.5, 1.5, 7.0, 7.0);
                                ctx.clearRect(1.0, 3.5, 7.5, 7.5);
                                ctx.strokeRect(1.5, 3.5, 7.0, 7.0);
                            } else {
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

                Rectangle {
                    width: 48
                    height: parent.height
                    color: closeMa.containsMouse ? Theme.dangerRed : "transparent"
                    Canvas {
                        width: 10
                        height: 10
                        anchors.centerIn: parent
                        property color strokeCol: closeMa.containsMouse ? "#FFFFFF" : Theme.ink
                        onStrokeColChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            ctx.strokeStyle = strokeCol;
                            ctx.lineWidth = 1.4;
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

        RowLayout {
            anchors.top: topBar.bottom
            anchors.bottom: footerBar.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.topMargin: 24
            anchors.bottomMargin: 18
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            spacing: 26

            Item {
                Layout.preferredWidth: 326
                Layout.fillHeight: true

                StickerCard {
                    id: heroCard
                    anchors.fill: parent
                    cardRadius: 26

                    Canvas {
                        x: 18
                        y: 14
                        width: 34
                        height: 48
                        property color col: Theme.ink
                        onColChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            var sx = width / 40.0;
                            var sy = height / 56.0;
                            ctx.strokeStyle = col;
                            ctx.fillStyle = col;
                            ctx.lineWidth = 4.2;
                            ctx.lineCap = "round";
                            ctx.beginPath();
                            ctx.moveTo(8 * sx, 16 * sy);
                            ctx.bezierCurveTo(8 * sx, 7 * sy, 15 * sx, 3 * sy, 21 * sx, 3 * sy);
                            ctx.bezierCurveTo(28 * sx, 3 * sy, 33 * sx, 7 * sy, 33 * sx, 14 * sy);
                            ctx.bezierCurveTo(33 * sx, 22 * sy, 23 * sx, 23 * sy, 22 * sx, 32 * sy);
                            ctx.stroke();
                            ctx.beginPath();
                            ctx.arc(22 * sx, 46 * sy, 3.2, 0, Math.PI * 2);
                            ctx.fill();
                        }
                    }

                    Text {
                        x: 56
                        y: 22
                        rotation: -10
                        text: dnsEngine.connected ? "ふふん♪" : (dnsEngine.connecting ? "…" : "もぐ…？")
                        color: Theme.sfx
                        font.family: Theme.handwrittenFont
                        font.pixelSize: 16
                    }

                    Column {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: 10
                        width: parent.width - 36
                        spacing: 10

                        Item {
                            width: 210
                            height: 236
                            anchors.horizontalCenter: parent.horizontalCenter

                            Canvas {
                                id: ringCanvas
                                width: 204
                                height: 204
                                anchors.horizontalCenter: parent.horizontalCenter
                                property color ringCol: dnsEngine.connected ? Theme.ringOn : Theme.ringOff
                                onRingColChanged: requestPaint()

                                RotationAnimator on rotation {
                                    running: dnsEngine.connecting && window.activelyVisible
                                    loops: Animation.Infinite
                                    from: 0
                                    to: 360
                                    duration: 7500
                                }

                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    var cx = width / 2, cy = height / 2, r = 96;
                                    var dotCount = 52;
                                    ctx.fillStyle = ringCol;
                                    for (var i = 0; i < dotCount; i++) {
                                        var a = (i / dotCount) * Math.PI * 2;
                                        ctx.beginPath();
                                        ctx.arc(cx + Math.cos(a) * r, cy + Math.sin(a) * r, 1.9, 0, Math.PI * 2);
                                        ctx.fill();
                                    }
                                }
                            }

                            Canvas {
                                anchors.fill: parent
                                property color inkCol: Theme.ink
                                property color tipBg: Theme.cordTipBg
                                onInkColChanged: requestPaint()
                                onTipBgChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    var sx = width / 210.0;
                                    var sy = height / 250.0;
                                    ctx.strokeStyle = inkCol;
                                    ctx.lineWidth = 2.8;
                                    ctx.lineCap = "round";

                                    ctx.beginPath();
                                    ctx.moveTo(84 * sx, 174 * sy);
                                    ctx.bezierCurveTo(82 * sx, 192 * sy, 88 * sx, 204 * sy, 82 * sx, 220 * sy);
                                    ctx.stroke();

                                    ctx.beginPath();
                                    ctx.moveTo(126 * sx, 174 * sy);
                                    ctx.bezierCurveTo(128 * sx, 192 * sy, 122 * sx, 204 * sy, 128 * sx, 220 * sy);
                                    ctx.stroke();

                                    function drawTip(tx, ty) {
                                        ctx.fillStyle = tipBg;
                                        ctx.strokeStyle = inkCol;
                                        ctx.lineWidth = 2.3;
                                        ctx.beginPath();
                                        ctx.roundedRect(tx * sx, ty * sy, 12 * sx, 18 * sy, 4, 4);
                                        ctx.fill();
                                        ctx.stroke();
                                    }
                                    drawTip(76, 220);
                                    drawTip(122, 220);
                                }
                            }

                            Rectangle {
                                x: (parent.width - 154) / 2
                                y: 24
                                width: 154
                                height: 154
                                radius: 77
                                color: Theme.ink

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    radius: 75
                                    color: Theme.dialInnerBorder

                                    Rectangle {
                                        id: orbBtn
                                        anchors.fill: parent
                                        anchors.margins: 5
                                        radius: 70
                                        clip: true
                                        color: dnsEngine.connected ? Theme.dialBgOn : Theme.dialBgOff
                                        Behavior on color { ColorAnimation { duration: 220 } }

                                        AnimatedImage {
                                            anchors.centerIn: parent
                                            width: 86
                                            height: 86
                                            visible: dnsEngine.showLogoInOrb && dnsEngine.customLogoUrl !== ""
                                            source: dnsEngine.customLogoUrl
                                            playing: visible && window.activelyVisible
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                        }

                                        Image {
                                            anchors.centerIn: parent
                                            width: 86
                                            height: 86
                                            visible: dnsEngine.showLogoInOrb && dnsEngine.customLogoUrl === ""
                                            source: "qrc:/qt/qml/YuYuDNS/assets/logo.png"
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                        }

                                        Canvas {
                                            width: 56
                                            height: 56
                                            anchors.centerIn: parent
                                            visible: !dnsEngine.showLogoInOrb
                                            property color strokeCol: dnsEngine.connected ? Theme.dialIconOn : Theme.dialIconOff
                                            onStrokeColChanged: requestPaint()
                                            onPaint: {
                                                var ctx = getContext("2d");
                                                ctx.reset();
                                                ctx.strokeStyle = strokeCol;
                                                ctx.lineWidth = 4.6;
                                                ctx.lineCap = "round";
                                                var s = width / 24.0;
                                                ctx.beginPath();
                                                ctx.moveTo(12 * s, 3.2 * s);
                                                ctx.lineTo(12 * s, 11.2 * s);
                                                ctx.stroke();
                                                ctx.beginPath();
                                                ctx.arc(12 * s, 12.6 * s, 7.8 * s, -Math.PI * 0.27, Math.PI * 1.27, false);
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
                            }

                            Canvas {
                                x: 0
                                y: 112
                                width: 44
                                height: 16
                                opacity: dnsEngine.connected ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 260 } }
                                property color col: Theme.blush
                                onColChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    ctx.strokeStyle = col;
                                    ctx.lineWidth = 2.8;
                                    ctx.lineCap = "round";
                                    [4, 16, 28].forEach(function(xx) {
                                        ctx.beginPath();
                                        ctx.moveTo(xx, 13);
                                        ctx.lineTo(xx + 6, 3);
                                        ctx.stroke();
                                    });
                                }
                            }

                            Canvas {
                                x: parent.width - 44
                                y: 112
                                width: 44
                                height: 16
                                opacity: dnsEngine.connected ? 1 : 0
                                Behavior on opacity { NumberAnimation { duration: 260 } }
                                property color col: Theme.blush
                                onColChanged: requestPaint()
                                onPaint: {
                                    var ctx = getContext("2d");
                                    ctx.reset();
                                    ctx.strokeStyle = col;
                                    ctx.lineWidth = 2.8;
                                    ctx.lineCap = "round";
                                    [4, 16, 28].forEach(function(xx) {
                                        ctx.beginPath();
                                        ctx.moveTo(xx, 13);
                                        ctx.lineTo(xx + 6, 3);
                                        ctx.stroke();
                                    });
                                }
                            }
                        }

                        Column {
                            width: parent.width
                            spacing: 2

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: dnsEngine.connected
                                      ? I18n.t("shieldOn")
                                      : (dnsEngine.connecting ? I18n.t("shieldConnecting") : I18n.t("shieldOff"))
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 27
                                font.weight: Font.ExtraBold
                            }

                            Text {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: dnsEngine.connected
                                      ? (dnsEngine.uptimeString + (dnsEngine.coloCity !== "" ? (" · " + dnsEngine.coloCity) : ""))
                                      : (dnsEngine.connecting ? dnsEngine.statusText : I18n.t("readySubtitle"))
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }

                        Item {
                            width: parent.width
                            height: 50

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 46
                                radius: 23
                                color: (dnsEngine.connected || dnsEngine.connecting) ? Theme.btnOnShade : Theme.btnOffShade
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                y: mainToggleMa.pressed ? 3 : 0
                                height: 46
                                radius: 23
                                color: (dnsEngine.connected || dnsEngine.connecting) ? Theme.btnOnBg : Theme.btnOffBg
                                border.width: 2
                                border.color: (dnsEngine.connected || dnsEngine.connecting) ? Theme.btnOnBorder : Theme.btnOffBorder

                                Text {
                                    anchors.centerIn: parent
                                    text: (dnsEngine.connected || dnsEngine.connecting)
                                          ? I18n.t("disconnectBtn")
                                          : I18n.t("connectBtn")
                                    color: (dnsEngine.connected || dnsEngine.connecting) ? Theme.btnOnFg : Theme.btnOffFg
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 16
                                    font.weight: Font.ExtraBold
                                }

                                MouseArea {
                                    id: mainToggleMa
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: dnsEngine.toggleConnection()
                                }
                            }
                        }

                        RowLayout {
                            width: parent.width
                            spacing: 10

                            Rectangle {
                                Layout.fillWidth: true
                                height: 56
                                radius: 16
                                color: Theme.insetBg
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 12
                                    spacing: 2
                                    Text {
                                        text: I18n.t("exitIp")
                                        color: Theme.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                    }
                                    Text {
                                        width: parent.width
                                        elide: Text.ElideRight
                                        text: (dnsEngine.connected && dnsEngine.exitIp !== "") ? dnsEngine.exitIp : "—"
                                        color: Theme.ink
                                        font.family: Theme.monoFont
                                        font.pixelSize: 13
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 56
                                radius: 16
                                color: Theme.insetBg
                                Column {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 12
                                    spacing: 2
                                    Text {
                                        text: I18n.t("latency")
                                        color: Theme.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                    }
                                    Text {
                                        text: (dnsEngine.connected && dnsEngine.currentLatencyMs > 0)
                                              ? (dnsEngine.currentLatencyMs + " ms")
                                              : "— ms"
                                        color: Theme.ink
                                        font.family: Theme.monoFont
                                        font.pixelSize: 13
                                    }
                                }
                            }
                        }
                    }
                }

                StickerLogo {
                    width: 80
                    height: 80
                    boxRadius: 20
                    tilt: 7
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.topMargin: -14
                    anchors.rightMargin: -8
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16

                StickerCard {
                    Layout.fillWidth: true
                    implicitHeight: modeCol.implicitHeight + 36
                    cardRadius: 20
                    tilt: -0.35

                    ColumnLayout {
                        id: modeCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        Row {
                            spacing: 8
                            Text {
                                text: I18n.t("connModeHeader")
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.ExtraBold
                            }
                            Text {
                                text: "どれにする？"
                                color: Theme.sfx
                                font.family: Theme.handwrittenFont
                                font.pixelSize: 13
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { modeVal: 3, labelKey: "segFull" },
                                    { modeVal: 4, labelKey: "segWg" },
                                    { modeVal: 0, labelKey: "segHttps" },
                                    { modeVal: 1, labelKey: "segQuic" },
                                    { modeVal: 2, labelKey: "segLocal" }
                                ]

                                delegate: Rectangle {
                                    id: segPill
                                    Layout.fillWidth: true
                                    height: 42
                                    radius: 14
                                    readonly property bool active: dnsEngine.connectionMode === modelData.modeVal
                                    color: active
                                           ? Theme.modeActiveBg
                                           : (segMa.containsMouse ? Theme.hoverTint : Theme.modeIdleBg)
                                    border.width: 2
                                    border.color: Theme.ink

                                    Text {
                                        anchors.centerIn: parent
                                        text: I18n.t(modelData.labelKey)
                                        color: segPill.active ? Theme.modeActiveFg : Theme.modeIdleFg
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        font.weight: Font.ExtraBold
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

                        Text {
                            Layout.fillWidth: true
                            text: window.modeDescription()
                            color: Theme.descText
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            lineHeight: 1.4
                            wrapMode: Text.WordWrap
                        }

                        ColumnLayout {
                            visible: dnsEngine.connectionMode === 4
                            Layout.fillWidth: true
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Text {
                                    text: I18n.t("wgProfilesTitle")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                }
                                Item { Layout.fillWidth: true }
                                KurumiButton {
                                    implicitHeight: 30
                                    pixelSize: 12
                                    primaryPink: true
                                    text: I18n.t("wgImportBtn")
                                    onClicked: dnsEngine.importWireGuardConfigs()
                                }
                            }

                            Rectangle {
                                visible: dnsEngine.wgProfiles.length === 0
                                Layout.fillWidth: true
                                implicitHeight: wgEmptyCol.implicitHeight + 20
                                radius: 14
                                color: Theme.insetBg
                                border.width: 1
                                border.color: Theme.divider

                                ColumnLayout {
                                    id: wgEmptyCol
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8
                                    Text {
                                        Layout.fillWidth: true
                                        text: I18n.t("wgEmptyHint")
                                        color: Theme.descText
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 12
                                        wrapMode: Text.WordWrap
                                    }
                                    RowLayout {
                                        spacing: 8
                                        WavyLink {
                                            text: I18n.t("wgGetProtonBtn")
                                            onClicked: Qt.openUrlExternally("https://account.protonvpn.com/downloads")
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                }
                            }

                            Flickable {
                                visible: dnsEngine.wgProfiles.length > 0
                                Layout.fillWidth: true
                                implicitHeight: Math.min(wgListCol.implicitHeight, 132)
                                contentHeight: wgListCol.implicitHeight
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds

                                ColumnLayout {
                                    id: wgListCol
                                    width: parent.width
                                    spacing: 6

                                    Repeater {
                                        model: dnsEngine.wgProfiles
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            height: 40
                                            radius: 12
                                            color: modelData.isSelected
                                                   ? Theme.modeActiveBg
                                                   : (wgRowMa.containsMouse ? Theme.hoverTint : Theme.insetBg)
                                            border.width: modelData.isSelected ? 2 : 1
                                            border.color: modelData.isSelected ? Theme.ink : Theme.divider

                                            MouseArea {
                                                id: wgRowMa
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: dnsEngine.selectWgProfile(modelData.index)
                                            }

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 8
                                                spacing: 8

                                                Rectangle {
                                                    width: 30
                                                    height: 22
                                                    radius: 6
                                                    color: modelData.isSelected ? Theme.ink : Theme.cardBg
                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: modelData.countryCode
                                                        color: modelData.isSelected ? Theme.cardBg : Theme.ink
                                                        font.family: Theme.monoFont
                                                        font.pixelSize: 11
                                                        font.weight: Font.Bold
                                                    }
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    elide: Text.ElideRight
                                                    text: modelData.countryName + " · " + modelData.name
                                                    color: modelData.isSelected ? Theme.modeActiveFg : Theme.ink
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 12
                                                    font.weight: Font.Bold
                                                }

                                                Rectangle {
                                                    width: 24
                                                    height: 24
                                                    radius: 8
                                                    color: wgDelMa.containsMouse ? Theme.dangerRed : "transparent"
                                                    Text {
                                                        anchors.centerIn: parent
                                                        text: "×"
                                                        color: wgDelMa.containsMouse
                                                               ? "#FFFFFF"
                                                               : (modelData.isSelected ? Theme.modeActiveFg : Theme.muted)
                                                        font.pixelSize: 14
                                                        font.weight: Font.Bold
                                                    }
                                                    MouseArea {
                                                        id: wgDelMa
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: dnsEngine.deleteWgProfile(modelData.index)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                StickerCard {
                    Layout.fillWidth: true
                    implicitHeight: dnsCol.implicitHeight + 36
                    cardRadius: 20
                    tilt: 0.35

                    ColumnLayout {
                        id: dnsCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: I18n.t("dnsHeader")
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.ExtraBold
                            }
                            Item { Layout.fillWidth: true }
                            WavyLink {
                                textColor: Theme.sfx
                                text: dnsEngine.benchmarking ? I18n.t("benchmarking") : I18n.t("benchmarkAll")
                                onClicked: {
                                    if (!dnsEngine.benchmarking) {
                                        dnsEngine.runDnsBenchmark();
                                        window.showDnsModal = true;
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 58
                            radius: 16
                            color: dnsSelMa.containsMouse ? Theme.hoverTint : Theme.insetBg
                            border.color: Theme.ink
                            border.width: 2

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 14
                                spacing: 12

                                Rectangle {
                                    width: 36
                                    height: 36
                                    radius: 18
                                    color: Theme.cocoa
                                    Text {
                                        anchors.centerIn: parent
                                        text: window.profileInitial(window.currentProfile().id)
                                        color: "#FFFFFF"
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 14
                                        font.weight: Font.ExtraBold
                                    }
                                }

                                Column {
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Row {
                                        spacing: 8
                                        Text {
                                            text: window.currentProfile().name
                                            color: Theme.ink
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 15
                                            font.weight: Font.ExtraBold
                                        }
                                        Rectangle {
                                            visible: window.currentProfile().latencyMs > 0
                                            height: 18
                                            width: latTxt.implicitWidth + 12
                                            radius: 9
                                            color: Theme.sakura
                                            anchors.verticalCenter: parent.verticalCenter
                                            Text {
                                                id: latTxt
                                                anchors.centerIn: parent
                                                text: window.currentProfile().latencyMs + " ms"
                                                color: "#1B1A1F"
                                                font.family: Theme.monoFont
                                                font.pixelSize: 11
                                                font.weight: Font.Bold
                                            }
                                        }
                                    }
                                    Text {
                                        text: window.currentProfile().primaryIp + " · " + window.currentProfile().secondaryIp + " · DoH"
                                        color: Theme.muted
                                        font.family: Theme.monoFont
                                        font.pixelSize: 12
                                    }
                                }

                                Text {
                                    text: I18n.t("changeBtn")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.Bold
                                }

                                Canvas {
                                    width: 16
                                    height: 16
                                    property color col: Theme.ink
                                    onColChanged: requestPaint()
                                    onPaint: {
                                        var ctx = getContext("2d");
                                        ctx.reset();
                                        ctx.strokeStyle = col;
                                        ctx.lineWidth = 2.4;
                                        ctx.lineCap = "round";
                                        ctx.lineJoin = "round";
                                        ctx.beginPath();
                                        ctx.moveTo(3, 6);
                                        ctx.lineTo(8, 11);
                                        ctx.lineTo(13, 6);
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

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                height: 42
                                radius: 21
                                color: Theme.inputBg
                                border.color: Theme.ink
                                border.width: 2
                                clip: true

                                Text {
                                    visible: dohInput.text.length === 0
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    verticalAlignment: Text.AlignVCenter
                                    text: I18n.t("domainPlaceholder")
                                    color: Theme.muted
                                    font.family: Theme.monoFont
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }

                                TextInput {
                                    id: dohInput
                                    anchors.fill: parent
                                    anchors.leftMargin: 16
                                    anchors.rightMargin: 16
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: ""
                                    color: Theme.ink
                                    font.family: Theme.monoFont
                                    font.pixelSize: 13
                                    selectByMouse: true
                                    onAccepted: dnsEngine.testDohDomain(dohInput.text)
                                }
                            }

                            KurumiButton {
                                darkPill: true
                                implicitHeight: 42
                                text: I18n.t("queryBtn")
                                onClicked: dnsEngine.testDohDomain(dohInput.text)
                            }
                        }

                        Text {
                            visible: dnsEngine.dohTestResult !== ""
                            Layout.fillWidth: true
                            text: dnsEngine.dohTestResult
                            color: dnsEngine.dohTestLatencyMs > 0 ? Theme.sfx : Theme.blush
                            font.family: Theme.monoFont
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }

                StickerCard {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    cardRadius: 20

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: I18n.t("adapterHeaderPrefix") + (dnsEngine.activeAdapterName !== "" ? dnsEngine.activeAdapterName.toUpperCase() : "WI-FI")
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.ExtraBold
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: dnsEngine.systemActionMessage !== ""
                                      ? dnsEngine.systemActionMessage
                                      : (I18n.t("currentDnsPrefix") + window.formattedAdapterDns())
                                color: dnsEngine.systemActionMessage !== ""
                                       ? (dnsEngine.systemActionSuccess ? Theme.sfx : Theme.blush)
                                       : Theme.muted
                                font.family: Theme.monoFont
                                font.pixelSize: 12
                                elide: Text.ElideRight
                                Layout.maximumWidth: 320
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            KurumiButton {
                                Layout.fillWidth: true
                                implicitHeight: 38
                                text: I18n.t("applyDnsBtn")
                                onClicked: dnsEngine.applySystemAdapterDns()
                            }

                            KurumiButton {
                                Layout.fillWidth: true
                                implicitHeight: 38
                                text: I18n.t("resetDhcpBtn")
                                onClicked: dnsEngine.resetSystemAdapterDns()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 14

                            Column {
                                Layout.fillWidth: true
                                spacing: 2

                                Text {
                                    text: I18n.t("campusTitle")
                                    color: Theme.ink
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.ExtraBold
                                }

                                Text {
                                    text: I18n.t("campusDesc")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 12
                                }
                            }

                            KurumiSwitch {
                                checked: dnsEngine.bypassCampusDomains
                                onToggled: function(v) { dnsEngine.bypassCampusDomains = v; }
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            id: footerBar
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 50
            color: Theme.barBg

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Theme.divider
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 16
                spacing: 12

                Row {
                    Layout.fillWidth: true
                    spacing: 12
                    Text {
                        text: "もぐもぐ"
                        color: Theme.sfx
                        font.family: Theme.handwrittenFont
                        font.pixelSize: 14
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "Proxy " + dnsEngine.localProxyEndpoint + " · DoH " + dnsEngine.localDohEndpoint
                        color: Theme.muted
                        font.family: Theme.monoFont
                        font.pixelSize: 12
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Item {
                    implicitWidth: changelogLink.implicitWidth + 8
                    implicitHeight: 34

                    WavyLink {
                        id: changelogLink
                        anchors.centerIn: parent
                        pixelSize: 13
                        text: I18n.t("changelogBtn")
                        onClicked: {
                            window.showChangelogModal = true;
                            updateManager.fetchChangelog(false);
                        }
                    }

                    Rectangle {
                        visible: updateManager.updateAvailable
                        width: 8
                        height: 8
                        radius: 4
                        color: Theme.blush
                        anchors.top: parent.top
                        anchors.right: parent.right
                        anchors.topMargin: 4
                        anchors.rightMargin: 2
                    }
                }

                KurumiButton {
                    ghost: true
                    implicitHeight: 34
                    pixelSize: 13
                    text: I18n.t("toolsBtn")
                    onClicked: window.showToolsModal = true
                }

                Rectangle {
                    width: 34
                    height: 34
                    radius: 17
                    color: themeMa.containsMouse ? Theme.hoverTint : Theme.cardBg
                    border.width: 2
                    border.color: Theme.ink

                    Canvas {
                        width: 16
                        height: 16
                        anchors.centerIn: parent
                        property bool isDark: Theme.darkMode
                        property color col: isDark ? Theme.sakura : Theme.ink
                        onIsDarkChanged: requestPaint()
                        onColChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.reset();
                            ctx.strokeStyle = col;
                            ctx.lineWidth = 1.8;
                            ctx.lineCap = "round";
                            ctx.lineJoin = "round";
                            var cx = 8, cy = 8;
                            if (isDark) {
                                ctx.beginPath();
                                ctx.arc(cx, cy, 3.6, 0, Math.PI * 2);
                                ctx.stroke();
                                for (var i = 0; i < 8; i++) {
                                    var a = i * (Math.PI / 4);
                                    ctx.beginPath();
                                    ctx.moveTo(cx + Math.cos(a) * 5.6, cy + Math.sin(a) * 5.6);
                                    ctx.lineTo(cx + Math.cos(a) * 7.2, cy + Math.sin(a) * 7.2);
                                    ctx.stroke();
                                }
                            } else {
                                ctx.beginPath();
                                ctx.moveTo(11.6, 10.8);
                                ctx.bezierCurveTo(6.8, 11.4, 4.0, 7.0, 6.8, 2.8);
                                ctx.bezierCurveTo(2.4, 4.4, 2.0, 11.4, 6.8, 13.6);
                                ctx.bezierCurveTo(9.6, 14.8, 12.4, 13.2, 13.4, 10.8);
                                ctx.closePath();
                                ctx.stroke();
                            }
                        }
                    }

                    MouseArea {
                        id: themeMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dnsEngine.darkTheme = !dnsEngine.darkTheme
                    }
                }

                Rectangle {
                    width: 34
                    height: 34
                    radius: 17
                    color: langMa.containsMouse ? Theme.pillHover : Theme.pillBg
                    Text {
                        anchors.centerIn: parent
                        text: dnsEngine.language.toUpperCase()
                        color: Theme.pillFg
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.ExtraBold
                    }
                    MouseArea {
                        id: langMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dnsEngine.language = (dnsEngine.language === "tr" ? "en" : "tr")
                    }
                }
            }
        }

        Rectangle {
            visible: window.showDnsModal
            anchors.fill: parent
            color: Theme.modalOverlay
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showDnsModal = false
            }

            StickerCard {
                width: 550
                implicitHeight: dnsModalCol.implicitHeight + 48
                anchors.centerIn: parent
                cardRadius: 22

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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.ExtraBold
                        }
                        Item { Layout.fillWidth: true }

                        KurumiButton {
                            visible: dnsEngine.fastestProfileIndex >= 0
                            implicitHeight: 34
                            pixelSize: 12
                            primaryPink: true
                            text: I18n.t("pickFastest")
                            onClicked: {
                                dnsEngine.selectFastestProfile();
                                window.showDnsModal = false;
                            }
                        }

                        KurumiButton {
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
                            radius: 14
                            readonly property bool sel: modelData.isSelected
                            color: sel ? Theme.modeActiveBg
                                       : (pMa.containsMouse ? Theme.hoverTint : Theme.insetBg)
                            border.color: Theme.ink
                            border.width: 2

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
                                            color: sel ? Theme.modeActiveFg : Theme.ink
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 14
                                            font.weight: Font.ExtraBold
                                        }
                                        Text {
                                            text: modelData.badge
                                            color: sel ? Theme.modeActiveFg : Theme.sfx
                                            opacity: sel ? 0.78 : 1.0
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            anchors.verticalCenter: parent.verticalCenter
                                        }
                                    }
                                    Text {
                                        text: modelData.primaryIp + " · " + modelData.secondaryIp + " · " + modelData.dohUrl
                                        color: sel ? Theme.modeActiveFg : Theme.muted
                                        opacity: sel ? 0.72 : 1.0
                                        font.family: Theme.monoFont
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        width: 390
                                    }
                                }

                                Text {
                                    visible: modelData.latencyMs !== -1
                                    text: modelData.latencyMs > 0 ? (modelData.latencyMs + " ms") : "—"
                                    color: sel ? Theme.modeActiveFg : (modelData.latencyMs > 0 ? Theme.sfx : Theme.muted)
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

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 18
                                clip: true
                                color: Theme.inputBg
                                border.color: Theme.ink
                                border.width: 2
                                TextInput {
                                    id: cIp1
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customPrimaryIp
                                    color: Theme.ink
                                    font.family: Theme.monoFont
                                    font.pixelSize: 12
                                    selectByMouse: true
                                    clip: true
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                height: 36
                                radius: 18
                                clip: true
                                color: Theme.inputBg
                                border.color: Theme.ink
                                border.width: 2
                                TextInput {
                                    id: cIp2
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customSecondaryIp
                                    color: Theme.ink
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
                                radius: 18
                                clip: true
                                color: Theme.inputBg
                                border.color: Theme.ink
                                border.width: 2
                                TextInput {
                                    id: cDoh
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    verticalAlignment: TextInput.AlignVCenter
                                    text: dnsEngine.customDohUrl
                                    color: Theme.ink
                                    font.family: Theme.monoFont
                                    font.pixelSize: 11
                                    selectByMouse: true
                                    clip: true
                                }
                            }

                            KurumiButton {
                                implicitHeight: 36
                                pixelSize: 12
                                primaryPink: true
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

        Rectangle {
            visible: window.showToolsModal
            anchors.fill: parent
            color: Theme.modalOverlay
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showToolsModal = false
            }

            StickerCard {
                width: 510
                implicitHeight: toolsModalCol.implicitHeight + 48
                anchors.centerIn: parent
                cardRadius: 22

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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.ExtraBold
                        }
                        Item { Layout.fillWidth: true }
                        KurumiButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 13
                            text: I18n.t("closeBtn")
                            onClicked: window.showToolsModal = false
                        }
                    }

                    Text {
                        text: I18n.t("logoSection")
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        StickerLogo {
                            width: 52
                            height: 52
                            boxRadius: 12
                        }

                        KurumiButton {
                            Layout.fillWidth: true
                            primaryPink: true
                            text: I18n.t("pickLogoBtn")
                            onClicked: dnsEngine.chooseCustomLogo()
                        }

                        KurumiButton {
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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.Bold
                        }
                        KurumiSwitch {
                            checked: dnsEngine.showLogoInOrb
                            onToggled: function(v) { dnsEngine.showLogoInOrb = v; }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.divider }

                    Text {
                        text: I18n.t("netToolsSection")
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Bold
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        KurumiButton {
                            Layout.fillWidth: true
                            pixelSize: 12
                            text: I18n.t("flushDnsBtn")
                            onClicked: dnsEngine.flushDnsCache()
                        }
                        KurumiButton {
                            Layout.fillWidth: true
                            pixelSize: 12
                            text: I18n.t("resetProxyBtn")
                            onClicked: dnsEngine.emergencyResetProxy()
                        }
                        KurumiButton {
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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.Bold
                        }
                        KurumiSwitch {
                            checked: dnsEngine.minimizeToTray
                            onToggled: function(v) { dnsEngine.minimizeToTray = v; }
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: window.showChangelogModal
            anchors.fill: parent
            color: Theme.modalOverlay
            z: 50

            MouseArea {
                anchors.fill: parent
                onClicked: window.showChangelogModal = false
            }

            StickerCard {
                width: 570
                height: 500
                anchors.centerIn: parent
                cardRadius: 22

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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.ExtraBold
                        }

                        Rectangle {
                            height: 22
                            width: verBadgeTxt.implicitWidth + 14
                            radius: 11
                            color: Theme.sakura
                            Text {
                                id: verBadgeTxt
                                anchors.centerIn: parent
                                text: "v" + updateManager.currentVersion
                                color: "#1B1A1F"
                                font.family: Theme.monoFont
                                font.pixelSize: 11
                                font.weight: Font.Bold
                            }
                        }

                        Item { Layout.fillWidth: true }

                        KurumiButton {
                            implicitHeight: 32
                            pixelSize: 12
                            text: updateManager.checking ? I18n.t("checkingUpdate") : I18n.t("checkUpdateBtn")
                            onClicked: updateManager.checkForUpdates(false)
                        }

                        KurumiButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 12
                            text: I18n.t("refreshBtn")
                            onClicked: updateManager.fetchChangelog(true)
                        }

                        KurumiButton {
                            ghost: true
                            implicitHeight: 32
                            pixelSize: 12
                            text: I18n.t("closeBtn")
                            onClicked: window.showChangelogModal = false
                        }
                    }

                    Rectangle {
                        visible: updateManager.statusMessage !== ""
                        Layout.fillWidth: true
                        height: 38
                        radius: 12
                        color: Theme.insetBg
                        border.width: 2
                        border.color: updateManager.updateAvailable ? Theme.sakura : Theme.divider

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 8
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: updateManager.statusMessage
                                color: updateManager.updateAvailable ? Theme.sfx : Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }

                            KurumiButton {
                                visible: updateManager.updateAvailable && !updateManager.downloading
                                primaryPink: true
                                implicitHeight: 28
                                pixelSize: 11
                                text: I18n.t("updateNowBtn")
                                onClicked: {
                                    window.showChangelogModal = false;
                                    window.showUpdateModal = true;
                                }
                            }
                        }
                    }

                    Text {
                        visible: updateManager.changelogError !== ""
                        Layout.fillWidth: true
                        text: updateManager.changelogError
                        color: Theme.blush
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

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
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }

                        delegate: Rectangle {
                            width: commitList.width
                            implicitHeight: commitCol.implicitHeight + 18
                            radius: 12
                            color: cMa.containsMouse ? Theme.hoverTint : Theme.insetBg
                            border.width: 2
                            border.color: Theme.divider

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

                                    Text {
                                        text: modelData.sha
                                        color: Theme.sfx
                                        font.family: Theme.monoFont
                                        font.pixelSize: 11
                                        font.weight: Font.Bold
                                    }

                                    Text {
                                        text: modelData.author
                                        color: Theme.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }

                                    Item { Layout.fillWidth: true }

                                    Text {
                                        text: modelData.date
                                        color: Theme.muted
                                        font.family: Theme.monoFont
                                        font.pixelSize: 11
                                    }
                                }

                                Text {
                                    width: parent.width
                                    text: modelData.title
                                    color: Theme.ink
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Bold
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

        Rectangle {
            visible: window.showUpdateModal
            anchors.fill: parent
            color: Theme.modalOverlay
            z: 60

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (!updateManager.downloading && !updateManager.installing) window.showUpdateModal = false;
                }
            }

            StickerCard {
                width: 470
                implicitHeight: updCol.implicitHeight + 48
                anchors.centerIn: parent
                cardRadius: 22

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
                            color: Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.ExtraBold
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "v" + updateManager.currentVersion + " → " + updateManager.latestVersion
                            color: Theme.sfx
                            font.family: Theme.monoFont
                            font.pixelSize: 12
                            font.weight: Font.Bold
                        }
                    }

                    Text {
                        visible: updateManager.releaseNotes !== ""
                        Layout.fillWidth: true
                        text: updateManager.releaseNotes
                        color: Theme.descText
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        maximumLineCount: 8
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        text: updateManager.statusMessage
                        color: Theme.muted
                        font.family: Theme.monoFont
                        font.pixelSize: 12
                    }

                    Rectangle {
                        visible: updateManager.downloading || updateManager.downloadProgress > 0
                        Layout.fillWidth: true
                        height: 10
                        radius: 5
                        color: Theme.insetBg
                        border.width: 1
                        border.color: Theme.ink
                        clip: true

                        Rectangle {
                            height: parent.height
                            width: parent.width * (updateManager.downloadProgress / 100.0)
                            radius: 5
                            color: Theme.sakura
                            Behavior on width { NumberAnimation { duration: 120 } }
                        }
                    }

                    RowLayout {
                        visible: !updateManager.installing
                        Layout.fillWidth: true
                        spacing: 10

                        KurumiButton {
                            Layout.fillWidth: true
                            visible: !updateManager.downloading && !updateManager.installing
                            text: I18n.t("updateLaterBtn")
                            onClicked: window.showUpdateModal = false
                        }

                        KurumiButton {
                            Layout.fillWidth: true
                            visible: updateManager.downloading && !updateManager.installing
                            text: I18n.t("cancelBtn")
                            onClicked: {
                                updateManager.cancelDownload();
                                window.showUpdateModal = false;
                            }
                        }

                        KurumiButton {
                            Layout.fillWidth: true
                            visible: !updateManager.downloading && !updateManager.installing
                            primaryPink: true
                            text: I18n.t("updateNowBtn")
                            onClicked: updateManager.startDownloadAndInstall()
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: window.showCloseModal
            anchors.fill: parent
            color: Theme.modalOverlay
            z: 70

            MouseArea {
                anchors.fill: parent
                onClicked: window.showCloseModal = false
            }

            StickerCard {
                width: 360
                implicitHeight: closeCol.implicitHeight + 44
                anchors.centerIn: parent
                cardRadius: 20

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: closeCol
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 10

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("closeModalTitle")
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.ExtraBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: I18n.t("closeModalBody")
                        color: Theme.descText
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        lineHeight: 1.35
                        wrapMode: Text.WordWrap
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        KurumiButton {
                            Layout.fillWidth: true
                            implicitHeight: 38
                            pixelSize: 13
                            primaryPink: true
                            text: I18n.t("closeKeepTrayBtn")
                            onClicked: {
                                window.showCloseModal = false;
                                window.hide();
                                trayManager.showNotification(I18n.t("trayBalloonTitle"), I18n.t("trayBalloonMsg"));
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            KurumiButton {
                                Layout.fillWidth: true
                                implicitHeight: 36
                                pixelSize: 12
                                textColorOverride: Theme.blush
                                text: I18n.t("closeResetQuitBtn")
                                onClicked: {
                                    window.showCloseModal = false;
                                    window.forceQuitting = true;
                                    dnsEngine.prepareForQuit();
                                    Qt.quit();
                                }
                            }

                            KurumiButton {
                                implicitWidth: 80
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
