import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Asks for a Profile name, for Save As and Rename.
Dialog {
    id: dialog

    property string label: qsTr("Name")
    property string initialName: ""
    signal named(string name)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(420, parent ? parent.width - 40 : 420)
    Material.roundedScale: theme.radius
    Material.background: "#1b1b1f"
    background: Rectangle { color: "#1b1b1f"; radius: theme.radius; border.color: "#2c2c32" }

    onOpened: {
        field.text = initialName
        field.selectAll()
        field.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        TextField {
            id: field
            Layout.fillWidth: true
            placeholderText: dialog.label
            onAccepted: if (text.trim() !== "") dialog.accept()
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Button {
                text: qsTr("Cancel")
                flat: true
                onClicked: dialog.reject()
            }
            Button {
                text: dialog.title
                highlighted: true
                enabled: field.text.trim() !== ""
                onClicked: dialog.accept()
            }
        }
    }

    onAccepted: named(field.text.trim())
}
