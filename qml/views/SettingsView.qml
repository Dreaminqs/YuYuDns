import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import YuYuDNS

Item {
    id: root

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        contentHeight: col.height + 28
        clip: true

        Column {
            id: col
            width: Math.min(parent.width, 720)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 18

            Column {
                width: parent.width
                spacing: 4
                Text {
                    text: I18n.t("settingsTitle")
                    color: Theme.textPrimary
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    font.family: Theme.fontFamily
                }
                Text {
                    width: parent.width
                    text: I18n.t("settingsSubtitle")
                    color: Theme.textSecondary
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                }
            }

            // EAC / Anti-Cheat Compatibility Verification Card
            Rectangle {
                width: parent.width
                implicitHeight: eacCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: "#0b1f1d"
                border.color: "#1b594d"
                border.width: 1

                Column {
                    id: eacCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    Row {
                        spacing: 8
                        Rectangle {
                            width: 10
                            height: 10
                            radius: 5
                            color: Theme.accentGreen
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: I18n.t("eacCardTitle")
                            color: Theme.accentGreen
                            font.pixelSize: 14
                            font.weight: Font.Bold
                            font.family: Theme.fontFamily
                        }
                    }

                    Text {
                        width: parent.width
                        text: I18n.t("eacCardDesc")
                        color: Theme.textPrimary
                        font.pixelSize: 12
                        lineHeight: 1.45
                        wrapMode: Text.WordWrap
                        font.family: Theme.fontFamily
                    }
                }
            }

            // Network Repair Tools Card
            Rectangle {
                width: parent.width
                implicitHeight: toolsCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: toolsCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 12

                    Text {
                        text: I18n.t("toolsCardTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    Flow {
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            height: 36
                            width: flushLbl.implicitWidth + 24
                            radius: Theme.radiusSm
                            color: flushArea.containsMouse ? "#1b3358" : "#13233d"
                            border.color: Theme.accent
                            border.width: 1
                            Text {
                                id: flushLbl
                                anchors.centerIn: parent
                                text: I18n.t("flushDnsBtn")
                                color: Theme.accent
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }
                            MouseArea {
                                id: flushArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.flushDnsCache()
                            }
                        }

                        Rectangle {
                            height: 36
                            width: rstProxyLbl.implicitWidth + 24
                            radius: Theme.radiusSm
                            color: rstProxyArea.containsMouse ? "#3b1c22" : "#271318"
                            border.color: "#7f2d3a"
                            border.width: 1
                            Text {
                                id: rstProxyLbl
                                anchors.centerIn: parent
                                text: I18n.t("resetProxyBtn")
                                color: "#fca5a5"
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }
                            MouseArea {
                                id: rstProxyArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.emergencyResetProxy()
                            }
                        }

                        Rectangle {
                            height: 36
                            width: keyLbl.implicitWidth + 24
                            radius: Theme.radiusSm
                            color: keyArea.containsMouse ? "#1e293b" : Theme.bgInput
                            border.color: Theme.borderBright
                            border.width: 1
                            Text {
                                id: keyLbl
                                anchors.centerIn: parent
                                text: I18n.t("newWarpKeyBtn")
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.family: Theme.fontFamily
                            }
                            MouseArea {
                                id: keyArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.regenerateWarpIdentity()
                            }
                        }
                    }

                    Text {
                        visible: dnsEngine.systemActionMessage !== ""
                        width: parent.width
                        text: dnsEngine.systemActionMessage
                        color: dnsEngine.systemActionSuccess ? Theme.accentGreen : Theme.accentAmber
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                        font.family: Theme.fontFamily
                    }
                }
            }

            // Local Listener Ports Info Card
            Rectangle {
                width: parent.width
                implicitHeight: portsCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: portsCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8

                    Text {
                        text: I18n.t("portsCardTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    Row {
                        spacing: 24
                        Text {
                            text: I18n.t("localHttpLbl") + "  " + dnsEngine.localProxyEndpoint
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: "Consolas"
                        }
                        Text {
                            text: I18n.t("localDohLbl") + "  " + dnsEngine.localDohEndpoint + (dnsEngine.localDohActive ? " (ONLINE)" : "")
                            color: dnsEngine.localDohActive ? Theme.accentGreen : Theme.textSecondary
                            font.pixelSize: 12
                            font.family: "Consolas"
                        }
                    }
                }
            }

            // Preferences & Language Card
            Rectangle {
                width: parent.width
                implicitHeight: prefCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: prefCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 14

                    Text {
                        text: I18n.t("prefsCardTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    RowLayout {
                        width: parent.width
                        Column {
                            Layout.fillWidth: true
                            spacing: 2
                            Text {
                                text: I18n.t("trayToggleTitle")
                                color: Theme.textPrimary
                                font.pixelSize: 13
                                font.family: Theme.fontFamily
                            }
                            Text {
                                text: I18n.t("trayToggleDesc")
                                color: Theme.textSecondary
                                font.pixelSize: 11
                                font.family: Theme.fontFamily
                            }
                        }

                        Rectangle {
                            width: 46
                            height: 24
                            radius: 12
                            color: dnsEngine.minimizeToTray ? Theme.accentGreen : "#1e293b"
                            border.color: dnsEngine.minimizeToTray ? "#34d399" : Theme.borderBright
                            border.width: 1

                            Rectangle {
                                width: 18
                                height: 18
                                radius: 9
                                y: 3
                                x: dnsEngine.minimizeToTray ? 25 : 3
                                color: "#ffffff"
                                Behavior on x { NumberAnimation { duration: 160 } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.minimizeToTray = !dnsEngine.minimizeToTray
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: Theme.borderDim
                    }

                    RowLayout {
                        width: parent.width
                        Text {
                            Layout.fillWidth: true
                            text: I18n.t("langTitle")
                            color: Theme.textPrimary
                            font.pixelSize: 13
                            font.family: Theme.fontFamily
                        }

                        Row {
                            spacing: 8
                            Repeater {
                                model: [
                                    { code: "tr", label: "Türkçe" },
                                    { code: "en", label: "English" }
                                ]
                                delegate: Rectangle {
                                    height: 30
                                    width: 82
                                    radius: Theme.radiusSm
                                    readonly property bool active: dnsEngine.language === modelData.code
                                    color: active ? "#142946" : Theme.bgInput
                                    border.color: active ? Theme.accent : Theme.borderDim
                                    border.width: 1

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        color: active ? Theme.accent : Theme.textSecondary
                                        font.pixelSize: 12
                                        font.weight: active ? Font.Bold : Font.Normal
                                        font.family: Theme.fontFamily
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: dnsEngine.language = modelData.code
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
