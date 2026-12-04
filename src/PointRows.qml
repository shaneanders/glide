import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One row per Point, under the grid. Speeds and Gains can be typed exactly;
// a row and its Point are selected together.
Rectangle {
    id: rows
    color: "#141417"
    radius: theme.radius

    readonly property int columnIndex: 36
    readonly property int columnValue: 150

    function format(value, decimals) { return Number(value).toLocaleString(Qt.locale(), 'f', decimals) }
    function parse(text) {
        try {
            return Number.fromLocaleString(Qt.locale(), text.trim())
        } catch (e) {
            const n = Number(text.trim().replace(",", "."))
            return isNaN(n) ? NaN : n
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            spacing: 12
            Label { text: "#"; color: "#8a8a92"; Layout.preferredWidth: rows.columnIndex }
            Label { text: qsTr("Input speed (in/s)"); color: "#8a8a92"; Layout.preferredWidth: rows.columnValue; elide: Text.ElideRight }
            Label { text: qsTr("Gain (×)"); color: "#8a8a92"; Layout.preferredWidth: rows.columnValue; elide: Text.ElideRight }
            Label { text: qsTr("Output (in/s)"); color: "#8a8a92"; Layout.fillWidth: true; elide: Text.ElideRight }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: backend.points
            currentIndex: backend.selectedPoint
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            onCurrentIndexChanged: if (currentIndex >= 0) positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Item {
                id: row
                required property int index
                required property real inputSpeed
                required property real gain
                required property real outputSpeed
                width: ListView.view.width
                height: 40

                Rectangle {
                    anchors.fill: parent
                    radius: Math.min(4, theme.radius)
                    color: row.index === backend.selectedPoint ? Qt.alpha(theme.accent, 0.14) : "transparent"
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: backend.selectedPoint = row.index
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 12

                    Label {
                        text: (row.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                        color: row.index === backend.selectedPoint ? theme.accent : "#b0b0b8"
                        Layout.preferredWidth: rows.columnIndex
                    }

                    TextField {
                        id: speedField
                        Layout.preferredWidth: rows.columnValue
                        Layout.preferredHeight: 34
                        topPadding: 6
                        bottomPadding: 6
                        text: rows.format(row.inputSpeed, 2)
                        selectByMouse: true
                        inputMethodHints: Qt.ImhFormattedNumbersOnly
                        onActiveFocusChanged: if (activeFocus) backend.selectedPoint = row.index
                        onEditingFinished: {
                            const value = rows.parse(text)
                            if (!isNaN(value))
                                backend.setPointInputSpeed(row.index, value)
                            text = Qt.binding(() => rows.format(row.inputSpeed, 2))
                        }
                    }

                    TextField {
                        id: gainField
                        Layout.preferredWidth: rows.columnValue
                        Layout.preferredHeight: 34
                        topPadding: 6
                        bottomPadding: 6
                        text: rows.format(row.gain, 3)
                        selectByMouse: true
                        inputMethodHints: Qt.ImhFormattedNumbersOnly
                        onActiveFocusChanged: if (activeFocus) backend.selectedPoint = row.index
                        onEditingFinished: {
                            const value = rows.parse(text)
                            if (!isNaN(value))
                                backend.setPointGain(row.index, value)
                            text = Qt.binding(() => rows.format(row.gain, 3))
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: rows.format(row.outputSpeed, 2)
                        color: "#b0b0b8"
                    }

                    ToolButton {
                        text: "✕"
                        flat: true
                        Layout.preferredWidth: 36
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Remove point")
                        onClicked: backend.removePoint(row.index)
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                color: "#6a6a72"
                text: qsTr("Each point you place gets a row here.")
            }
        }
    }
}
