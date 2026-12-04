import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A question with up to three answers: the main one, an alternative, and Cancel.
Dialog {
    id: dialog

    property string text: ""
    property string primaryText: ""
    property string secondaryText: ""
    property bool destructive: false
    signal chosen(string choice)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent ? parent.width - 40 : 460)
    Material.roundedScale: theme.radius
    Material.background: "#1b1b1f"
    background: Rectangle { color: "#1b1b1f"; radius: theme.radius; border.color: "#2c2c32" }

    onOpened: primaryButton.forceActiveFocus()

    ColumnLayout {
        anchors.fill: parent
        spacing: 16

        Label {
            Layout.fillWidth: true
            text: dialog.text
            wrapMode: Text.WordWrap
            color: "#d8d8de"
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button {
                text: qsTr("Cancel")
                flat: true
                onClicked: { dialog.close(); dialog.chosen("cancel") }
            }
            Button {
                visible: dialog.secondaryText !== ""
                text: dialog.secondaryText
                flat: true
                onClicked: { dialog.close(); dialog.chosen("secondary") }
            }
            Button {
                id: primaryButton
                text: dialog.primaryText
                highlighted: true
                Material.accent: dialog.destructive ? "#e5484d" : theme.accent
                onClicked: { dialog.close(); dialog.chosen("primary") }
                Keys.onReturnPressed: clicked()
            }
        }
    }
}
