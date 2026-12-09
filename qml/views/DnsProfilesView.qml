import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import YuYuDNS

Item {
    id: root

    Flickable {
        anchors.fill: parent
        anchors.margins: 24
        contentHeight: col.height + 32
        clip: true

        Column {
            id: col
            width: Math.min(parent.width, 720)
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 18

            // Header + Benchmark Actions
            RowLayout {
                width: parent.width
                spacing: 12

                Column {
                    Layout.fillWidth: true
                    spacing: 4
                    Text {
                        text: I18n.t("dnsTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 20
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }
                    Text {
                        width: parent.width
                        text: I18n.t("dnsSubtitle")
                        color: Theme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        font.family: Theme.fontFamily
                    }
                }

                Row {
                    spacing: 8

                    Rectangle {
                        visible: dnsEngine.fastestProfileIndex >= 0
                        height: 36
                        width: fastestLbl.implicitWidth + 24
                        radius: Theme.radiusSm
                        color: fastMouse.containsMouse ? "#163b34" : "#0f2c27"
                        border.color: Theme.accentGreen
                        border.width: 1

                        Text {
                            id: fastestLbl
                            anchors.centerIn: parent
                            text: I18n.t("pickFastestBtn")
                            color: Theme.accentGreen
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            id: fastMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dnsEngine.selectFastestProfile()
                        }
                    }

                    Rectangle {
                        height: 36
                        width: benchLbl.implicitWidth + 28
                        radius: Theme.radiusSm
                        color: dnsEngine.benchmarking ? "#16243b" : (benchMouse.containsMouse ? "#19b8cf" : Theme.accent)

                        Text {
                            id: benchLbl
                            anchors.centerIn: parent
                            text: dnsEngine.benchmarking ? I18n.t("benchmarkingBtn") : I18n.t("benchmarkBtn")
                            color: dnsEngine.benchmarking ? Theme.textSecondary : "#06101c"
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            font.family: Theme.fontFamily
                        }

                        MouseArea {
                            id: benchMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !dnsEngine.benchmarking
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dnsEngine.runDnsBenchmark()
                        }
                    }
                }
            }

            // DNS Provider Cards List
            Column {
                width: parent.width
                spacing: 10

                Repeater {
                    model: dnsEngine.dnsProfiles

                    delegate: Rectangle {
                        width: col.width
                        height: 78
                        radius: Theme.radiusMd
                        readonly property bool isSel: modelData.isSelected
                        color: isSel ? "#122138" : (cardMouse.containsMouse ? Theme.bgCardHover : Theme.bgCard)
                        border.color: isSel ? Theme.accent : (modelData.isFastest ? Theme.accentGreen : Theme.borderDim)
                        border.width: isSel ? 1.5 : 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 14

                            Column {
                                Layout.fillWidth: true
                                spacing: 4

                                Row {
                                    spacing: 8
                                    Text {
                                        text: modelData.name
                                        color: Theme.textPrimary
                                        font.pixelSize: 14
                                        font.weight: Font.Bold
                                        font.family: Theme.fontFamily
                                    }

                                    Rectangle {
                                        height: 18
                                        width: bTxt.implicitWidth + 12
                                        radius: 9
                                        color: modelData.blocksAds ? "#29183e" : "#13243b"
                                        border.color: modelData.blocksAds ? Theme.accentPurple : "#254670"
                                        border.width: 1
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: bTxt
                                            anchors.centerIn: parent
                                            text: modelData.badge
                                            color: modelData.blocksAds ? "#c4b5fd" : Theme.accent
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                            font.family: Theme.fontFamily
                                        }
                                    }

                                    Rectangle {
                                        visible: modelData.isFastest
                                        height: 18
                                        width: fTxt.implicitWidth + 12
                                        radius: 9
                                        color: "#0e2e27"
                                        border.color: Theme.accentGreen
                                        border.width: 1
                                        anchors.verticalCenter: parent.verticalCenter
                                        Text {
                                            id: fTxt
                                            anchors.centerIn: parent
                                            text: I18n.t("fastestBadge")
                                            color: Theme.accentGreen
                                            font.pixelSize: 9
                                            font.weight: Font.Bold
                                            font.family: Theme.fontFamily
                                        }
                                    }
                                }

                                Text {
                                    width: parent.width
                                    text: modelData.description
                                    color: Theme.textSecondary
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    font.family: Theme.fontFamily
                                }

                                Text {
                                    text: "IPv4: " + modelData.primaryIp + ", " + modelData.secondaryIp + "  •  DoH: " + modelData.dohUrl
                                    color: Theme.textMuted
                                    font.pixelSize: 10
                                    font.family: "Consolas"
                                }
                            }

                            // Latency Pill
                            Rectangle {
                                visible: modelData.latencyMs !== -1
                                height: 28
                                width: 68
                                radius: 6
                                color: modelData.latencyMs > 0 ? "#0d2422" : "#2b1419"
                                border.color: modelData.latencyMs > 0 ? "#1c5449" : "#69232e"
                                border.width: 1

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.latencyMs > 0 ? (modelData.latencyMs + " ms") : "Timeout"
                                    color: modelData.latencyMs > 0 ? Theme.accentGreen : Theme.accentRed
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.family: "Consolas"
                                }
                            }

                            // Select Button
                            Rectangle {
                                height: 32
                                width: 76
                                radius: Theme.radiusSm
                                color: isSel ? "#0f2e28" : "#17263f"
                                border.color: isSel ? Theme.accentGreen : Theme.borderBright
                                border.width: 1

                                Text {
                                    anchors.centerIn: parent
                                    text: isSel ? I18n.t("activeBadge") : I18n.t("useInTunnelBtn")
                                    color: isSel ? Theme.accentGreen : Theme.textPrimary
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.family: Theme.fontFamily
                                }
                            }
                        }

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: dnsEngine.selectDnsProfile(modelData.index)
                        }
                    }
                }
            }

            // Windows Network Adapter System-Wide DoH Card
            Rectangle {
                width: parent.width
                implicitHeight: sysCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: sysCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Text {
                        text: I18n.t("sysDnsCardTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    Row {
                        spacing: 18
                        Text {
                            text: I18n.t("sysDnsAdapter") + " " + (dnsEngine.activeAdapterName !== "" ? dnsEngine.activeAdapterName : "—")
                            color: Theme.textSecondary
                            font.pixelSize: 12
                            font.family: Theme.fontFamily
                        }
                        Text {
                            text: I18n.t("sysDnsCurrent") + " " + (dnsEngine.activeAdapterDns !== "" ? dnsEngine.activeAdapterDns : "DHCP")
                            color: Theme.accent
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.family: "Consolas"
                        }
                    }

                    Row {
                        spacing: 10

                        Rectangle {
                            height: 34
                            width: applyTxt.implicitWidth + 24
                            radius: Theme.radiusSm
                            color: applyArea.containsMouse ? "#1b3358" : "#142642"
                            border.color: Theme.accent
                            border.width: 1

                            Text {
                                id: applyTxt
                                anchors.centerIn: parent
                                text: I18n.t("applySysDnsBtn")
                                color: Theme.accent
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: applyArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.applySystemAdapterDns()
                            }
                        }

                        Rectangle {
                            height: 34
                            width: rstTxt.implicitWidth + 24
                            radius: Theme.radiusSm
                            color: rstArea.containsMouse ? "#1e293b" : Theme.bgInput
                            border.color: Theme.borderBright
                            border.width: 1

                            Text {
                                id: rstTxt
                                anchors.centerIn: parent
                                text: I18n.t("resetSysDnsBtn")
                                color: Theme.textSecondary
                                font.pixelSize: 12
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: rstArea
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.resetSystemAdapterDns()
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

            // Live Encrypted DoH Lookup Tester Card
            Rectangle {
                width: parent.width
                implicitHeight: dohCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: dohCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Text {
                        text: I18n.t("dohLookupTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            Layout.fillWidth: true
                            height: 36
                            radius: Theme.radiusSm
                            color: Theme.bgInput
                            border.color: domainInput.activeFocus ? Theme.accent : Theme.borderDim
                            border.width: 1

                            TextInput {
                                id: domainInput
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: "Consolas"
                                text: "turkanime.to"
                                selectByMouse: true
                                onAccepted: dnsEngine.testDohDomain(domainInput.text)

                                Text {
                                    visible: domainInput.text === ""
                                    text: I18n.t("dohLookupPlaceholder")
                                    color: Theme.textMuted
                                    font.pixelSize: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                        }

                        Rectangle {
                            height: 36
                            width: 96
                            radius: Theme.radiusSm
                            color: lookupMouse.containsMouse ? "#19b8cf" : Theme.accent

                            Text {
                                anchors.centerIn: parent
                                text: I18n.t("dohLookupBtn")
                                color: "#06101c"
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: lookupMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !dnsEngine.dohTestRunning
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.testDohDomain(domainInput.text)
                            }
                        }
                    }

                    Text {
                        visible: dnsEngine.dohTestResult !== ""
                        width: parent.width
                        text: dnsEngine.dohTestResult
                        color: dnsEngine.dohTestLatencyMs > 0 ? Theme.accentGreen : Theme.textSecondary
                        font.pixelSize: 12
                        font.family: "Consolas"
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // Custom DNS Editor Card
            Rectangle {
                width: parent.width
                implicitHeight: custCol.implicitHeight + 28
                radius: Theme.radiusLg
                color: Theme.bgCard
                border.color: Theme.borderDim
                border.width: 1

                Column {
                    id: custCol
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 10

                    Text {
                        text: I18n.t("customDnsTitle")
                        color: Theme.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.Bold
                        font.family: Theme.fontFamily
                    }

                    RowLayout {
                        width: parent.width
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 135
                            height: 34
                            radius: Theme.radiusSm
                            color: Theme.bgInput
                            border.color: Theme.borderDim
                            TextInput {
                                id: custIp1
                                anchors.fill: parent
                                anchors.margins: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: "Consolas"
                                text: dnsEngine.customPrimaryIp
                                selectByMouse: true
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 135
                            height: 34
                            radius: Theme.radiusSm
                            color: Theme.bgInput
                            border.color: Theme.borderDim
                            TextInput {
                                id: custIp2
                                anchors.fill: parent
                                anchors.margins: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: "Consolas"
                                text: dnsEngine.customSecondaryIp
                                selectByMouse: true
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 34
                            radius: Theme.radiusSm
                            color: Theme.bgInput
                            border.color: Theme.borderDim
                            TextInput {
                                id: custDoh
                                anchors.fill: parent
                                anchors.margins: 8
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.textPrimary
                                font.pixelSize: 12
                                font.family: "Consolas"
                                text: dnsEngine.customDohUrl
                                selectByMouse: true
                            }
                        }

                        Rectangle {
                            height: 34
                            width: saveCustLbl.implicitWidth + 22
                            radius: Theme.radiusSm
                            color: saveCustMouse.containsMouse ? "#1b3358" : "#142642"
                            border.color: Theme.accent
                            border.width: 1

                            Text {
                                id: saveCustLbl
                                anchors.centerIn: parent
                                text: I18n.t("saveCustomBtn")
                                color: Theme.accent
                                font.pixelSize: 11
                                font.weight: Font.Bold
                                font.family: Theme.fontFamily
                            }

                            MouseArea {
                                id: saveCustMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: dnsEngine.saveCustomDns(custIp1.text, custIp2.text, custDoh.text)
                            }
                        }
                    }
                }
            }
        }
    }
}
