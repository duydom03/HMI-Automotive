import QtQuick 2.12
import QtQuick.Controls 2.12

Rectangle {
    id: fotaOverlay
    anchors.fill: parent
    color: "#B8000000"
    visible: fotaManager.updateReady || fotaManager.busy
    z: 999

    MouseArea {
        anchors.fill: parent
    }

    Rectangle {
        id: card
        width: 680
        height: 330
        radius: 18
        anchors.centerIn: parent
        color: "#151E28"
        border.color: "#00D9FF"
        border.width: 2

        Column {
            anchors.fill: parent
            anchors.margins: 26
            spacing: 16

            Text {
                width: parent.width
                text: "FIRMWARE UPDATE AVAILABLE (FOTA)"
                color: "#00D9FF"
                font.pixelSize: 24
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                width: parent.width
                text: "Current: v" + fotaManager.currentVersion + "   →   New: v" + fotaManager.availableVersion
                color: "#FFFFFF"
                font.pixelSize: 19
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                width: parent.width
                text: fotaManager.releaseNotes.length > 0
                      ? fotaManager.releaseNotes
                      : "Cluster UI & ESP32 firmware upgrade via CAN Bus (SHA-256 + Rollback)."
                color: "#C8D6E5"
                font.pixelSize: 15
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            // Progress bar
            Rectangle {
                width: parent.width
                height: 18
                radius: 9
                color: "#263445"
                visible: fotaManager.busy || fotaManager.progress > 0

                Rectangle {
                    width: parent.width * (fotaManager.progress / 100.0)
                    height: parent.height
                    radius: parent.radius
                    color: "#00D9FF"
                    Behavior on width { NumberAnimation { duration: 150 } }
                }
            }

            Text {
                width: parent.width
                text: fotaManager.statusText + (fotaManager.busy ? (" (" + fotaManager.progress + "%)") : "")
                color: "#8FA8BF"
                font.pixelSize: 14
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 28

                Button {
                    id: btnDecline
                    width: 250
                    height: 54
                    enabled: !fotaManager.busy || fotaManager.canCancel
                    opacity: enabled ? 1.0 : 0.4
                    onClicked: fotaManager.busy ? fotaManager.cancelUpdate() : fotaManager.declineUpdate()

                    background: Rectangle {
                        radius: 10
                        color: btnDecline.pressed
                               ? (fotaManager.busy ? "#7A2020" : "#3A4A5C")
                               : (fotaManager.busy ? "#4A1C1C" : "#263445")
                        border.color: fotaManager.busy ? "#FF5252" : "#6C7A89"
                        border.width: 1
                    }
                    contentItem: Text {
                        text: fotaManager.busy ? "Cancel Update" : ("Later (Keep v" + fotaManager.currentVersion + ")")
                        color: "#E8EAE9"
                        font.pixelSize: 16
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Button {
                    id: btnUpdate
                    width: 250
                    height: 54
                    enabled: !fotaManager.busy
                    opacity: enabled ? 1.0 : 0.6
                    onClicked: fotaManager.startUpdate()

                    background: Rectangle {
                        radius: 10
                        color: btnUpdate.pressed ? "#0088AA" : "#00B8D9"
                    }
                    contentItem: Text {
                        text: fotaManager.busy ? "Updating..." : ("Update to v" + fotaManager.availableVersion)
                        color: "#081218"
                        font.pixelSize: 16
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}
