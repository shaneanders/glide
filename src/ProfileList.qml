import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The saved Profiles. Choosing one loads it into the grid, which Ctrl+Z undoes.
Rectangle {
    id: panel
    color: "#141417"
    radius: theme.radius

    signal saveAsRequested()
    signal renameRequested(string name)
    signal deleteRequested(string name)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        Label {
            text: qsTr("Profiles")
            color: "#8a8a92"
            Layout.leftMargin: 8
            Layout.topMargin: 4
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.profiles
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: ItemDelegate {
                id: item
                required property var modelData
                readonly property bool current: modelData.name === backend.profileName
                width: ListView.view.width
                height: 40
                highlighted: current
                text: modelData.name + (current && backend.modified ? " •" : "")
                font.italic: modelData.builtIn
                Material.roundedScale: theme.radius
                onClicked: backend.loadProfile(modelData.name)
                ToolTip.visible: hovered && modelData.builtIn
                ToolTip.text: qsTr("Built in. Save As to make an editable copy.")
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 4
            rowSpacing: 0

            Button {
                Layout.fillWidth: true
                flat: true
                text: qsTr("Save As…")
                enabled: backend.pointCount > 0
                onClicked: panel.saveAsRequested()
            }
            Button {
                Layout.fillWidth: true
                flat: true
                text: qsTr("Rename…")
                enabled: backend.profileName !== "" && !backend.profileBuiltIn
                onClicked: panel.renameRequested(backend.profileName)
            }
            Button {
                Layout.fillWidth: true
                flat: true
                text: qsTr("Import…")
                onClicked: backend.importProfile()
            }
            Button {
                Layout.fillWidth: true
                flat: true
                text: qsTr("Export…")
                enabled: backend.pointCount > 0
                onClicked: backend.exportProfile()
            }
            Button {
                Layout.fillWidth: true
                Layout.columnSpan: 2
                flat: true
                text: qsTr("Delete")
                enabled: backend.profileName !== "" && !backend.profileBuiltIn
                onClicked: panel.deleteRequested(backend.profileName)
            }
        }
    }
}
