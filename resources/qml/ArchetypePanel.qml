import QtQuick

/**
 * ArchetypePanel.qml — Genesis Body Plan & Lineage Inspector ([C] toggle)
 *
 * Allows selecting the organism's procedural anatomical archetype
 * (Quadruped, Biped, Symbiont Core) and inspecting slow evolutionary traits.
 */
Rectangle {
    id: panel

    signal closeRequested()

    width:  232
    height: Math.min(340, contentCol.implicitHeight + 24)
    radius: 12
    color:  Qt.rgba(0.05, 0.06, 0.09, 0.94)
    border.color: Qt.rgba(0.35, 0.78, 0.95, 0.25)
    border.width: 1

    Column {
        id: contentCol
        anchors {
            left:  parent.left
            right: parent.right
            top:   parent.top
            margins: 12
        }
        spacing: 8

        Row {
            width: parent.width
            Text {
                text: "ORGANISM FORM & LINEAGE"
                color: "#7dd3fc"
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.7
                width: parent.width - 20
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: "✕"
                color: "#94a3b8"
                font.pixelSize: 12
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    cursorShape: Qt.PointingHandCursor
                    onClicked: panel.closeRequested()
                }
            }
        }

        // Lineage & Generation pill
        Rectangle {
            width: parent.width
            height: 24
            radius: 6
            color: Qt.rgba(1, 1, 1, 0.05)
            Text {
                anchors.centerIn: parent
                text: "Gen " + vm.generation + "  ·  Rebirths: " + vm.totalRebirths +
                      "  ·  Age: " + Math.round(vm.ageSeconds) + "s"
                color: "#cbd5e1"
                font.pixelSize: 10
                font.family: "Consolas"
            }
        }

        // Archetype list
        Repeater {
            model: vm.availableArchetypes
            delegate: Rectangle {
                required property var modelData
                readonly property bool selected: vm.archetypeId === modelData.id

                width: parent.width
                height: 46
                radius: 8
                color: selected
                    ? Qt.rgba(0.18, 0.55, 0.78, 0.28)
                    : (cardHover.hovered ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(1, 1, 1, 0.03))
                border.color: selected ? modelData.accent : Qt.rgba(1, 1, 1, 0.10)
                border.width: selected ? 1.5 : 1

                HoverHandler { id: cardHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: vm.selectArchetype(modelData.id)
                }

                Row {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 8
                    Rectangle {
                        width: 10; height: 28; radius: 5
                        anchors.verticalCenter: parent.verticalCenter
                        color: modelData.accent
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        width: parent.width - 20
                        Text {
                            text: modelData.name
                            color: selected ? "#f8fafc" : "#cbd5e1"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Text {
                            text: modelData.tagline
                            color: "#94a3b8"
                            font.pixelSize: 9
                            elide: Text.ElideRight
                            width: parent.width
                        }
                    }
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.09) }

        Text {
            text: "EVOLVED TRAITS (Cap 2.00)"
            color: "#fbbf24"
            font.pixelSize: 9
            font.bold: true
            font.letterSpacing: 0.6
        }

        Grid {
            columns: 2
            columnSpacing: 8
            rowSpacing: 4
            width: parent.width
            Text { text: "Muscularity " + vm.traitMuscularity.toFixed(2); color: "#fda4af"; font.pixelSize: 10; font.family: "Consolas"; width: (parent.width - 8) / 2 }
            Text { text: "Hardiness   " + vm.traitHardiness.toFixed(2);   color: "#93c5fd"; font.pixelSize: 10; font.family: "Consolas"; width: (parent.width - 8) / 2 }
            Text { text: "Efficiency  " + vm.traitEfficiency.toFixed(2);  color: "#6ee7b7"; font.pixelSize: 10; font.family: "Consolas"; width: (parent.width - 8) / 2 }
            Text { text: "Sensitivity " + vm.traitSensitivity.toFixed(2); color: "#fcd34d"; font.pixelSize: 10; font.family: "Consolas"; width: (parent.width - 8) / 2 }
        }
    }
}
