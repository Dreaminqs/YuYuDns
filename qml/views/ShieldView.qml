import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import YuYuDNS

Item {
    id: root

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        contentHeight: mainCol.height + 28
        clip: true

        Column {
            id: mainCol
            width: Math.min(parent.width, 720)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 18

            // Hero Shield Power Card
            Rectangle {
                width: parent.width
                height: 245
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: dnsEngine.connected
                              ? "#1d5d50"
                              : (dnsEngine.connecting ? "#5c4214" : Theme.borderDim)
                border.width: 1

                // Ambient glow behind power button
                Rectangle {
                    width: 180
                    height: 180
                    radius: 90
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: 12
                    opacity: dnsEngine.connected ? 0.16 : (dnsEngine.connecting ? 0.12 : 0.05)
                    color: dnsEngine.connected
                           ? Theme.accentGreen
                           : (dnsEngine.connecting ? Theme.accentAmber : Theme.accent)

                    SequentialAnimation on scale {
                        running: dnsEngine.connected || dnsEngine.connecting
                        loops: Animation.Infinite
                        NumberAnimation { from: 0.95; to: 1.08; duration: 1500; easing.type: Easing.InOutSine }
                        NumberAnimation { from: 1.08; to: 0.95; duration: 1500; easing.type: Easing.InOutSine }
                    }
                }

                Column {
                    anchors.centerIn: parent
                    spacing: 12

                    // Big Circular Power Button
                    Rectangle {
                        id: powerBtn
                        width: 118
                        height: 118
                        radius: 59
                        anchors.horizontalCenter: parent.horizontalCenter
                        color: powerMouse.containsMouse ? "#15233a" : "#0c1424"
                        border.width: 3
                        border.color: dnsEngine.connected
                                      ? Theme.accentGreen
                                      : (dnsEngine.connecting ? Theme.accentAmber : (powerMouse.containsMouse ? Theme.accent : "#263858"))

                        Behavior on border.color { ColorAnimation { duration: 220 } }

                        Canvas {
                            id: powerIcon
                            width: 46
                            height: 46
                            anchors.centerIn: parent
                            property color iconColor: dnsEngine.connected
                                                      ? Theme.accentGreen
                                                      : (dnsEngine.connecting ? Theme.accentAmber : Theme.accent)
                            onIconColorChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.reset();
                                ctx.strokeStyle = iconColor;
                                ctx.lineWidth = 3.6;
                                ctx.lineCap = "round";

                                ctx.beginPath();
                                ctx.arc(23, 25, 15, -Math.PI * 0.30, Math.PI * 1.30, false);
                                ctx.stroke();

                                ctx.beginPath();
                                ctx.moveTo(23, 5);
                                ctx.lineTo(23, 21);
                                ctx.stroke();
                            }
                        }

                        MouseArea {
                            id: powerMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dnsEngine.toggleConnection()
                        }
                    }

                    // Status Title & Timer
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 4

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            spacing: 10

                            Text {
                                text: dnsEngine.connected
                                      ? I18n.t("statusConnected")
                                      : (dnsEngine.connecting ? I18n.t("statusConnecting") : I18n.t("statusDisconnected"))
                                color: dnsEngine.connected
                                       ? Theme.accentGreen
                                       : (dnsEngine.connecting ? Theme.accentAmber : Theme.textPrimary)
                                font.pixelSize: 18
                                font.weight: Font.Bold
                                font.family: Theme.fontFamily
                            }

                            Rectangle {
                                visible: dnsEngine.connected
                                width: 76
                                height: 22
                                radius: 11
                                color: "#0e2b26"
                                border.color: "#1b594d"
                                border.width: 1
                                anchors.verticalCenter: parent.verticalCenter

                                Text {
                                    anchors.centerIn: parent
                                    text: dnsEngine.uptimeString
                                    color: Theme.accentGreen
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.family: "Consolas"
                                }
                            }
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: dnsEngine.statusText
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: (dnsEngine.connected || dnsEngine.connecting)
                                  ? I18n.t("clickToDisconnect")
                                  : I18n.t("clickToConnect")
                            color: Theme.textMuted
                            font.pixelSize: 11
                            font.family: Theme.fontFamily
                        }
                    }
                }
            }

            // 4 Live Telemetry Stat Cards
            GridLayout {
                width: parent.width
                columns: 4
                columnSpacing: 10
                rowSpacing: 10

                Repeater {
                    model: [
                        {
                            label: I18n.t("cardExitIp"),
                            val: dnsEngine.connected && dnsEngine.exitIp !== "" ? dnsEngine.exitIp : I18n.t("notConnected"),
                            highlight: dnsEngine.connected
                        },
                        {
                            label: I18n.t("cardLocation"),
                            val: dnsEngine.connected && dnsEngine.coloCity !== "" ? dnsEngine.coloCity : "Cloudflare Anycast",
                            highlight: dnsEngine.connected
                        },
                        {
                            label: I18n.t("cardPing"),
                            val: (dnsEngine.connected && dnsEngine.currentLatencyMs > 0) ? (dnsEngine.currentLatencyMs + " ms") : "—",
                            highlight: dnsEngine.connected && dnsEngine.currentLatencyMs > 0
                        },
                        {
                            label: I18n.t("cardActiveDns"),
                            val: dnsEngine.selectedProfileName + " (" + dnsEngine.selectedProfilePrimary + ")",
                            highlight: true
                        }
                    ]

                    delegate: Rectangle {
                        Layout.fillWidth: true
                        height: 68
                        radius: Theme.radiusMd
                        color: Theme.bgCard
                        border.color: Theme.borderDim
                        border.width: 1

                        Column {
                            anchors.fill: parent
                            anchors.margins: 11
                            spacing: 5

                            Text {
                                text: modelData.label
                                color: Theme.textMuted
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }

                            Text {
                                width: parent.width
                                text: modelData.val
                                color: modelData.highlight ? Theme.textPrimary : Theme.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                font.family: Theme.fontFamily
                            }
                        }
                    }
                }
            }

            // Connection Mode Selection Card
            Rectangle {
                width: parent.width
                implicitHeight: modeCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: modeCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Row {
                        width: parent.width
                        spacing: 10
                        Text {
                            text: I18n.t("modeSectionTitle")
                            color: Theme.textPrimary
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            font.family: Theme.fontFamily
                        }
                        Rectangle {
                            height: 20
                            width: protoText.implicitWidth + 16
                            radius: 10
                            color: "#112238"
                            border.color: "#22436e"
                            border.width: 1
                            anchors.verticalCenter: parent.verticalCenter
                            Text {
                                id: protoText
                                anchors.centerIn: parent
                                text: dnsEngine.activeProtocolLabel
                                color: Theme.accent
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }
                        }
                    }

                    Repeater {
                        model: [
                            { modeVal: 3, titleKey: "modeFullTunTitle", descKey: "modeFullTunDesc" },
                            { modeVal: 0, titleKey: "modeEduroamTitle", descKey: "modeEduroamDesc" },
                            { modeVal: 1, titleKey: "modeQuicTitle",    descKey: "modeQuicDesc" },
                            { modeVal: 2, titleKey: "modeLocalTitle",   descKey: "modeLocalDesc" }
                        ]

                        delegate: Rectangle {
                            id: modeCard
                            width: modeCol.width
                            implicitHeight: itemCol.implicitHeight + 20
                            radius: Theme.radiusMd
                            readonly property bool selected: dnsEngine.connectionMode === modelData.modeVal
                            color: selected ? "#13223a" : (modeArea.containsMouse ? "#111b2e" : Theme.bgInput)
                            border.color: selected ? Theme.accent : Theme.borderDim
                            border.width: 1

                            Row {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 12

                                // Radio indicator
                                Rectangle {
                                    width: 18
                                    height: 18
                                    radius: 9
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: "transparent"
                                    border.width: 2
                                    border.color: modeCard.selected ? Theme.accent : Theme.textMuted

                                    Rectangle {
                                        visible: modeCard.selected
                                        width: 8
                                        height: 8
                                        radius: 4
                                        anchors.centerIn: parent
                                        color: Theme.accent
                                    }
                                }

                                Column {
                                    id: itemCol
                                    width: parent.width - 36
                                    spacing: 3

                                    Text {
                                        text: I18n.t(modelData.titleKey)
                                        color: Theme.textPrimary
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        font.family: Theme.fontFamily
                                    }
                                    Text {
                                        width: parent.width
                                        text: I18n.t(modelData.descKey)
                                        color: Theme.textSecondary
                                        font.pixelSize: 11
                                        wrapMode: Text.WordWrap
                                        font.family: Theme.fontFamily
                                    }
                                }
                            }

                            MouseArea {
                                id: modeArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.connectionMode = modelData.modeVal
                            }
                        }
                    }
                }
            }

            // University / Campus (*.edu.tr) Direct Bypass Toggle Card
            Rectangle {
                width: parent.width
                height: 68
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12

                    Column {
                        Layout.fillWidth: true
                        spacing: 3
                        Text {
                            text: I18n.t("campusBypassTitle")
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                        }
                        Text {
                            width: parent.width
                            text: I18n.t("campusBypassDesc")
                            color: Theme.textSecondary
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            font.family: Theme.fontFamily
                        }
                    }

                    Rectangle {
                        width: 46
                        height: 24
                        radius: 12
                        color: dnsEngine.bypassCampusDomains ? Theme.accentGreen : "#1e293b"
                        border.color: dnsEngine.bypassCampusDomains ? "#34d399" : Theme.borderBright
                        border.width: 1

                        Rectangle {
                            width: 18
                            height: 18
                            radius: 9
                            y: 3
                            x: dnsEngine.bypassCampusDomains ? 25 : 3
                            color: "#ffffff"
                            Behavior on x { NumberAnimation { duration: 160; easing.type: Easing.OutQuad } }
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dnsEngine.bypassCampusDomains = !dnsEngine.bypassCampusDomains
                        }
                    }
                }
            }
        }
    }
}
