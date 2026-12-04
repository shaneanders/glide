import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 760
    minimumWidth: 760
    minimumHeight: 560
    visible: true
    title: "Glide"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool quitting: false
    // Single-key shortcuts stand down while text is being typed or a dialog is up.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.cursorPosition !== undefined
    readonly property bool dialogOpen: nameDialog.visible || choiceDialog.visible
    readonly property bool keysFree: !typing && !dialogOpen

    function requestQuit() {
        if (backend.hasUnsavedChanges) {
            ask(qsTr("Quit without saving the changes to %1?").arg(backend.curveLabel),
                qsTr("Quit"), "", true, choice => {
                    if (choice === "primary") {
                        win.quitting = true
                        Qt.quit()
                    }
                })
        } else {
            win.quitting = true
            Qt.quit()
        }
    }

    function save() {
        if (!backend.save())
            saveAs()
    }

    function saveAs() {
        if (backend.pointCount === 0)
            return
        nameDialog.title = qsTr("Save")
        nameDialog.label = qsTr("Profile name")
        nameDialog.initialName = backend.profileName !== "" ? backend.profileName : ""
        nameDialog.handler = name => backend.saveAs(name)
        nameDialog.open()
    }

    function ask(text, primary, secondary, destructive, handler) {
        choiceDialog.text = text
        choiceDialog.primaryText = primary
        choiceDialog.secondaryText = secondary
        choiceDialog.destructive = destructive
        choiceDialog.handler = handler
        choiceDialog.open()
    }

    function nudge(dx, dy) {
        const i = backend.selectedPoint
        if (i < 0)
            return
        const p = backend.curve[i]
        backend.movePoint(i, p.inputSpeed + dx, p.gain + dy)
    }

    onClosing: close => {
        if (!win.quitting && backend.hasUnsavedChanges) {
            close.accepted = false
            requestQuit()
        }
    }

    Shortcut { sequences: ["?", "Shift+?"]; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen && !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: backend.apply() }
    Shortcut { sequence: "Ctrl+R"; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen; onActivated: backend.reset() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen; onActivated: win.save() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen; onActivated: win.saveAs() }
    Shortcut { sequence: "Ctrl+I"; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen; onActivated: backend.importProfile() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; enabled: !win.dialogOpen; onActivated: backend.exportProfile() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo, "Ctrl+Shift+Z"]; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: backend.redo() }
    Shortcut { sequences: ["Delete", "Backspace"]; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: backend.removePoint(backend.selectedPoint) }
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; enabled: win.keysFree && backend.pointCount > 0; onActivated: backend.selectedPoint = (backend.selectedPoint + 1) % backend.pointCount }
    Shortcut { sequence: "Shift+Tab"; context: Qt.ApplicationShortcut; enabled: win.keysFree && backend.pointCount > 0; onActivated: backend.selectedPoint = (backend.selectedPoint - 1 + backend.pointCount) % backend.pointCount }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(-0.1, 0) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(0.1, 0) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(0, 0.01) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(0, -0.01) }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(-1, 0) }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(1, 0) }
    Shortcut { sequence: "Shift+Up"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(0, 0.1) }
    Shortcut { sequence: "Shift+Down"; context: Qt.ApplicationShortcut; enabled: win.keysFree; onActivated: win.nudge(0, -0.1) }

    Connections {
        target: backend
        function onImportConflict(name) {
            win.ask(qsTr("There's already a profile called %1.").arg(name),
                    qsTr("Replace"), qsTr("Keep both"), false,
                    choice => backend.resolveImport(choice === "primary" ? "replace" : choice === "secondary" ? "keep" : "cancel"))
        }
        function onMessageChanged() {
            if (backend.message !== "" && !backend.messageIsError)
                messageTimer.restart()
        }
    }

    Timer { id: messageTimer; interval: 5000; onTriggered: backend.clearMessage() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            // Where Apply writes, and what's there now.
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: header.implicitHeight + 16
                color: "#141417"
                radius: theme.radius

                RowLayout {
                    id: header
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 10

                    ColumnLayout {
                        spacing: 0
                        Layout.fillWidth: true

                        RowLayout {
                            spacing: 10
                            Label { text: qsTr("Entry"); color: "#8a8a92" }
                            ComboBox {
                                id: entryBox
                                Layout.fillWidth: true
                                Layout.maximumWidth: 460
                                model: backend.entries
                                textRole: "label"
                                valueRole: "key"
                                currentIndex: backend.currentEntryIndex
                                Material.roundedScale: theme.radius
                                onActivated: backend.currentEntry = currentValue
                                delegate: ItemDelegate {
                                    required property var modelData
                                    required property int index
                                    width: ListView.view.width
                                    text: modelData.label
                                    opacity: modelData.editable ? 1 : 0.5
                                    highlighted: entryBox.highlightedIndex === index
                                    font.italic: modelData.kind === "new"
                                }
                            }
                            Label { text: qsTr("DPI"); color: "#8a8a92" }
                            TextField {
                                id: dpiField
                                Layout.preferredWidth: 90
                                horizontalAlignment: Text.AlignRight
                                text: backend.dpi.toLocaleString(Qt.locale(), 'f', 0)
                                validator: IntValidator { bottom: 50; top: 64000 }
                                inputMethodHints: Qt.ImhDigitsOnly
                                selectByMouse: true
                                color: backend.dpiAssumed ? "#f5a524" : "#e6e6ea"
                                onEditingFinished: {
                                    const value = parseInt(text.replace(/[^0-9]/g, ""))
                                    if (value > 0)
                                        backend.dpi = value
                                    text = Qt.binding(() => backend.dpi.toLocaleString(Qt.locale(), 'f', 0))
                                }
                                ToolTip.visible: hovered && backend.dpiAssumed
                                ToolTip.text: qsTr("Assumed. Enter your mouse's DPI so the curve feels the same on any mouse.")
                            }
                            Label {
                                visible: backend.dpiAssumed
                                text: qsTr("assumed")
                                color: "#f5a524"
                            }
                        }
                        Label {
                            Layout.topMargin: 2
                            text: qsTr("Applied: %1").arg(backend.appliedLabel)
                            color: "#b0b0b8"
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                    }

                    Button {
                        text: qsTr("Remove curve")
                        flat: true
                        enabled: backend.hasAppliedCurve && backend.entryEditable
                        onClicked: win.ask(qsTr("Take the acceleration curve off %1? It goes back to whatever Hyprland would otherwise use.").arg(entryBox.currentText),
                                           qsTr("Remove"), "", true, choice => { if (choice === "primary") backend.removeCurve() })
                    }
                    Button {
                        text: qsTr("Reset")
                        onClicked: backend.reset()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Show the curve applied to this entry (Ctrl+R)")
                    }
                    Button {
                        text: qsTr("Apply")
                        highlighted: true
                        enabled: backend.entryEditable && backend.pointCount > 0 && backend.conversionError === ""
                        onClicked: backend.apply()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Write this curve to %1 (Space)").arg(backend.inputFile)
                    }
                }
            }

            // An entry Glide can't edit says why.
            Rectangle {
                visible: !backend.entryEditable
                Layout.fillWidth: true
                Layout.preferredHeight: problem.implicitHeight + 16
                color: "#2a1416"
                radius: theme.radius
                Label {
                    id: problem
                    anchors.fill: parent
                    anchors.margins: 8
                    wrapMode: Text.WordWrap
                    color: "#ff9a9e"
                    text: backend.entryProblem
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                ProfileList {
                    Layout.preferredWidth: 230
                    Layout.fillHeight: true
                    onSaveAsRequested: win.saveAs()
                    onRenameRequested: name => {
                        nameDialog.title = qsTr("Rename")
                        nameDialog.label = qsTr("Profile name")
                        nameDialog.initialName = name
                        nameDialog.handler = newName => backend.renameProfile(name, newName)
                        nameDialog.open()
                    }
                    onDeleteRequested: name => win.ask(qsTr("Delete %1? This can't be undone.").arg(name),
                                                       qsTr("Delete"), "", true,
                                                       choice => { if (choice === "primary") backend.deleteProfile(name) })
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 300
                        Layout.verticalStretchFactor: 3
                        color: "#141417"
                        radius: theme.radius

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 8
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.leftMargin: 8
                                spacing: 8
                                Label {
                                    text: backend.curveLabel
                                    font.pixelSize: 16
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.maximumWidth: 360
                                }
                                Label {
                                    visible: backend.modified
                                    text: qsTr("modified")
                                    color: theme.accent
                                }
                                Item { Layout.fillWidth: true }
                                Label {
                                    text: qsTr("— your curve   ┄ what libinput gets")
                                    color: "#6a6a72"
                                    font.pixelSize: 11
                                }
                                Button {
                                    text: qsTr("Save")
                                    flat: true
                                    enabled: backend.pointCount > 0 && (backend.modified || backend.profileName === "" || backend.profileBuiltIn)
                                    onClicked: win.save()
                                }
                            }

                            Label {
                                visible: text !== "" && backend.pointCount > 0
                                Layout.fillWidth: true
                                Layout.leftMargin: 8
                                wrapMode: Text.WordWrap
                                text: backend.conversionError !== "" ? backend.conversionError : backend.conversionWarning
                                color: backend.conversionError !== "" ? "#ff9a9e" : "#f5a524"
                                font.pixelSize: 12
                            }

                            CurveGrid {
                                objectName: "grid"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                            }
                        }
                    }

                    PointRows {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredHeight: 200
                        Layout.verticalStretchFactor: 2
                        Layout.minimumHeight: 150
                    }
                }
            }

            // What just happened, or what went wrong.
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 22
                Label {
                    Layout.fillWidth: true
                    text: backend.message
                    color: backend.messageIsError ? "#ff9a9e" : "#b0b0b8"
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("? for shortcuts")
                    color: "#5a5a62"
                }
            }
        }

        // Every shortcut, on ?.
        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#d00e0e10"

            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 60, 560)
                height: helpColumn.implicitHeight + 40
                color: "#1b1b1f"
                radius: theme.radius
                border.color: "#2c2c32"

                ColumnLayout {
                    id: helpColumn
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 6

                    Label { text: qsTr("Shortcuts"); font.pixelSize: 18; font.bold: true; Layout.bottomMargin: 6 }

                    Repeater {
                        model: [
                            ["Space", qsTr("Apply")],
                            ["Ctrl+R", qsTr("Reset to the applied curve")],
                            ["Ctrl+S", qsTr("Save")],
                            ["Ctrl+Shift+S", qsTr("Save As")],
                            ["Ctrl+I / Ctrl+E", qsTr("Import / Export a profile")],
                            [qsTr("Click"), qsTr("Place a point, or pick one up to drag")],
                            ["Tab / Shift+Tab", qsTr("Next / previous point")],
                            ["← → ↑ ↓", qsTr("Nudge the selected point (Shift for more)")],
                            ["Delete", qsTr("Remove the selected point")],
                            ["Ctrl+Z / Ctrl+Shift+Z", qsTr("Undo / redo")],
                            ["?", qsTr("Show or hide this")],
                            ["Q", qsTr("Quit")]
                        ]
                        delegate: RowLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 16
                            Label { text: modelData[0]; color: theme.accent; Layout.preferredWidth: 170; font.family: "monospace" }
                            Label { text: modelData[1]; color: "#d8d8de"; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        }
                    }
                }
            }
        }
    }

    NameDialog {
        id: nameDialog
        property var handler: null
        onNamed: name => { if (handler) handler(name) }
    }

    ChoiceDialog {
        id: choiceDialog
        property var handler: null
        onChosen: choice => { if (handler) handler(choice) }
    }
}
