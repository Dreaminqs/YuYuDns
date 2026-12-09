import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import YuYuDNS

ApplicationWindow {
    id: window
    width: 980
    height: 650
    minimumWidth: 880
    minimumHeight: 580
    visible: true
    title: "YuYuDNS"
    flags: Qt.Window | Qt.FramelessWindowHint
    color: Theme.bgBase

    property int activeTab: 0
    property bool forceQuitting: false

    onClosing: function(close) {
        if (!forceQuitting && dnsEngine.connected && dnsEngine.minimizeToTray) {
            close.accepted = false;
            window.hide();
            trayManager.showNotification(I18n.t("trayBalloonTitle"), I18n.t("trayBalloonMsg"));
        } else {
            dnsEngine.prepareForQuit();
        }
    }

    Connections {
        target: trayManager
        function onRequestRestoreWindow() {
            window.show();
            window.raise();
            window.requestActivate();
        }
        function onRequestQuit() {
            window.forceQuitting = true;
            dnsEngine.prepareForQuit();
            Qt.quit();
        }
    }

    // Outer Window Border + Background
    Rectangle {
        anchors.fill: parent
        color: Theme.bgBase
        border.color: "#1c2a44"
        border.width: 1
    }

    // Subtle ambient corner glows
    Rectangle {
        width: 360
        height: 360
        radius: 180
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: -120
        opacity: 0.06
        color: Theme.accent
    }

    Rectangle {
        width: 320
        height: 320
        radius: 160
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.margins: -100
        opacity: 0.05
        color: Theme.accentGreen
    }

    // Custom Frameless Window Title Bar
    Rectangle {
        id: titleBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 1
        height: 32
        z: 100
        color: "#090e1a"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: {
                if (mouse.button === Qt.LeftButton) {
                    window.startSystemMove();
                }
            }
            onDoubleClicked: {
                if (window.visibility === Window.Maximized) {
                    window.showNormal();
                } else {
                    window.showMaximized();
                }
            }
        }

        Text {
            anchors.centerIn: parent
            text: I18n.t("appName") + " — " + I18n.t("appSubtitle")
            color: Theme.textMuted
            font.pixelSize: 11
            font.family: Theme.fontFamily
        }

        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            z: 10

            // Minimize
            Rectangle {
                width: 42
                height: parent.height
                color: minArea.containsMouse ? "#172238" : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "─"
                    color: Theme.textSecondary
                    font.pixelSize: 11
                }
                MouseArea {
                    id: minArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: window.showMinimized()
                }
            }

            // Maximize / Restore
            Rectangle {
                width: 42
                height: parent.height
                color: maxArea.containsMouse ? "#172238" : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: window.visibility === Window.Maximized ? "❐" : "□"
                    color: Theme.textSecondary
                    font.pixelSize: 11
                }
                MouseArea {
                    id: maxArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: {
                        if (window.visibility === Window.Maximized) window.showNormal();
                        else window.showMaximized();
                    }
                }
            }

            // Close
            Rectangle {
                width: 44
                height: parent.height
                color: closeArea.containsMouse ? "#dc2626" : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "✕"
                    color: closeArea.containsMouse ? "#ffffff" : Theme.textSecondary
                    font.pixelSize: 12
                }
                MouseArea {
                    id: closeArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: window.close()
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: Theme.borderDim
        }
    }

    // Main Content Area
    RowLayout {
        anchors.top: titleBar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 1
        spacing: 0

        Sidebar {
            Layout.fillHeight: true
            currentIndex: window.activeTab
            onTabSelected: function(idx) { window.activeTab = idx; }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ShieldView {
                anchors.fill: parent
                visible: window.activeTab === 0
            }

            DnsProfilesView {
                anchors.fill: parent
                visible: window.activeTab === 1
            }

            SettingsView {
                anchors.fill: parent
                visible: window.activeTab === 2
            }
        }
    }
}
