import QtQuick
import QtQuick.Controls
import YuYuDNS

Rectangle {
    id: sidebar
    width: 225
    color: Theme.bgSidebar

    property int currentIndex: 0
    signal tabSelected(int index)

    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.borderDim
    }

    Column {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 18
        anchors.topMargin: 22
        spacing: 22

        // Brand Header
        Row {
            spacing: 12
            Image {
                width: 40
                height: 40
                source: "qrc:/qt/qml/YuYuDNS/assets/logo.png"
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                Text {
                    text: I18n.t("appName")
                    color: Theme.textPrimary
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    font.family: Theme.fontFamily
                }
                Text {
                    text: I18n.t("appVersion")
                    color: Theme.accent
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.family: Theme.fontFamily
                }
            }
        }

        // EAC-Safe Badge
        Rectangle {
            width: parent.width
            height: 28
            radius: 7
            color: "#0d2622"
            border.color: "#1b4d42"
            border.width: 1

            Row {
                anchors.centerIn: parent
                spacing: 6
                Rectangle {
                    width: 7
                    height: 7
                    radius: 3.5
                    color: Theme.accentGreen
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "EAC • EDUROAM SAFE"
                    color: Theme.accentGreen
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.family: Theme.fontFamily
                }
            }
        }

        // Navigation Items
        Column {
            width: parent.width
            spacing: 6

            Repeater {
                model: [
                    { titleKey: "navShield", iconCode: "shield" },
                    { titleKey: "navDns",    iconCode: "dns" },
                    { titleKey: "navSettings", iconCode: "tools" }
                ]

                delegate: Rectangle {
                    id: navItem
                    width: parent.width
                    height: 42
                    radius: Theme.radiusMd
                    readonly property bool active: sidebar.currentIndex === index
                    color: active ? "#15233b" : (navMouse.containsMouse ? "#101a2d" : "transparent")
                    border.color: active ? "#254573" : "transparent"
                    border.width: 1

                    Rectangle {
                        visible: navItem.active
                        width: 3
                        height: 20
                        radius: 1.5
                        color: Theme.accent
                        anchors.left: parent.left
                        anchors.leftMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 16
                        spacing: 11

                        Canvas {
                            width: 16
                            height: 16
                            anchors.verticalCenter: parent.verticalCenter
                            property color strokeCol: navItem.active ? Theme.accent : Theme.textSecondary
                            onStrokeColChanged: requestPaint()
                            onPaint: {
                                var ctx = getContext("2d");
                                ctx.reset();
                                ctx.strokeStyle = strokeCol;
                                ctx.lineWidth = 1.7;
                                ctx.lineCap = "round";
                                ctx.lineJoin = "round";
                                if (modelData.iconCode === "shield") {
                                    ctx.beginPath();
                                    ctx.moveTo(8, 1.5);
                                    ctx.lineTo(13.5, 3.8);
                                    ctx.lineTo(13, 8.8);
                                    ctx.lineTo(8, 14.5);
                                    ctx.lineTo(3, 8.8);
                                    ctx.lineTo(2.5, 3.8);
                                    ctx.closePath();
                                    ctx.stroke();
                                } else if (modelData.iconCode === "dns") {
                                    ctx.beginPath();
                                    ctx.rect(2, 2.5, 12, 4.2);
                                    ctx.rect(2, 9.3, 12, 4.2);
                                    ctx.stroke();
                                } else {
                                    ctx.beginPath();
                                    ctx.arc(8, 8, 5.5, 0, Math.PI * 2);
                                    ctx.stroke();
                                    ctx.beginPath();
                                    ctx.arc(8, 8, 2, 0, Math.PI * 2);
                                    ctx.stroke();
                                }
                            }
                        }

                        Text {
                            text: I18n.t(modelData.titleKey)
                            color: active ? Theme.textPrimary : Theme.textSecondary
                            font.pixelSize: 13
                            font.weight: active ? Font.DemiBold : Font.Normal
                            font.family: Theme.fontFamily
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    MouseArea {
                        id: navMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: sidebar.tabSelected(index)
                    }
                }
            }
        }
    }

    // Bottom Live Connection Card
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 14
        height: 76
        radius: Theme.radiusMd
        color: Theme.bgCard
        border.color: dnsEngine.connected ? "#1e4e46" : Theme.borderDim
        border.width: 1

        Column {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 5

            Row {
                spacing: 7
                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: dnsEngine.connected
                           ? Theme.accentGreen
                           : (dnsEngine.connecting ? Theme.accentAmber : Theme.textMuted)
                }
                Text {
                    text: dnsEngine.connected
                          ? I18n.t("statusConnected")
                          : (dnsEngine.connecting ? I18n.t("statusConnecting") : I18n.t("statusDisconnected"))
                    color: dnsEngine.connected
                           ? Theme.accentGreen
                           : (dnsEngine.connecting ? Theme.accentAmber : Theme.textSecondary)
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    font.family: Theme.fontFamily
                }
            }

            Text {
                width: parent.width
                text: dnsEngine.connected
                      ? (dnsEngine.uptimeString + " • " + (dnsEngine.currentLatencyMs > 0 ? (dnsEngine.currentLatencyMs + " ms") : "WARP"))
                      : dnsEngine.selectedProfileName
                color: Theme.textSecondary
                font.pixelSize: 11
                elide: Text.ElideRight
                font.family: Theme.fontFamily
            }

            Text {
                width: parent.width
                text: "DoH: " + dnsEngine.localDohEndpoint
                color: Theme.textMuted
                font.pixelSize: 10
                font.family: Theme.fontFamily
            }
        }
    }
}
