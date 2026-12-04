import QtQuick
import QtQuick.Window
import Prometheus.Visual 1.0

/**
 * PROMETHEUS v2 — Ecological Artificial Life Window
 *
 * Renders the organism procedurally via Qt Scene Graph (OrganismBodyItem +
 * batched C++ ParticleSystem), enforces RenderMode::Stealth (0% GPU/render
 * overhead during fullscreen saturation) and CornerBadge, and exposes live
 * physiology, 4D ecology, morphology, and trait diagnostics.
 */
Window {
    id: root

    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    color: "transparent"

    readonly property bool isStealth:     vm.stealth
    readonly property bool isCornerBadge: vm.cornerBadge

    width:  isCornerBadge ? 104 : (showArchPanel ? 520 : (showDiag ? 310 : 280))
    height: isCornerBadge ? 104 : (showDiag ? Math.max(330, diagBox.height + 16) : 300)

    // In RenderMode::Stealth, hide window cleanly so DWM/GPU overhead drops to 0%
    visible: !isStealth
    title: "PROMETHEUS"

    property bool showDiag:      false
    property bool showArchPanel: false
    property bool isDragging:    false
    property real bodyAnimTime:  0.0
    property real flinchBoost:   0.0

    onIsDraggingChanged: runLocomotionStep(isDragging ? 0.0 : 0.016)
    onActiveChanged: if (active) keyHandler.forceActiveFocus()

    onIsCornerBadgeChanged: {
        if (isCornerBadge) {
            showDiag = false
            showArchPanel = false
            root.x = Math.round(Screen.desktopAvailableLeft + Screen.desktopAvailableWidth - 116)
            root.y = Math.round(Screen.desktopAvailableTop + Screen.desktopAvailableHeight - 116)
        }
    }

    function runLocomotionStep(dt) {
        const charBottomLocal = organismContainer.y + organismContainer.height
        const blocked = windowHover.hovered || root.showArchPanel || root.showDiag || root.isCornerBadge
        const shouldMove = vm.stepLocomotion(
            dt,
            root.x, root.y,
            organismStage.width, organismStage.height,
            charBottomLocal,
            Screen.desktopAvailableLeft, Screen.desktopAvailableTop,
            Screen.desktopAvailableWidth, Screen.desktopAvailableHeight,
            root.isDragging,
            blocked
        )
        if (shouldMove) {
            root.x = Math.round(vm.targetWindowX)
        }
    }

    Component.onCompleted: {
        const minX = Screen.desktopAvailableLeft
        const maxX = Math.max(minX, minX + Screen.desktopAvailableWidth - 280)
        const minY = Screen.desktopAvailableTop
        const maxY = Math.max(minY, minY + Screen.desktopAvailableHeight - 300)
        if (root.x < minX || root.x > maxX) root.x = Math.round((minX + maxX) * 0.5)
        if (root.y < minY || root.y > maxY) root.y = Math.round(maxY - 12)
    }

    // Procedural animation & Scene Graph clock (halted in Dormant or Stealth)
    FrameAnimation {
        id: bodyFrameAnim
        running: !vm.dormant && !root.isStealth
        property real _accumDt: 0.0
        onTriggered: {
            const safeDt = Math.min(frameTime, 0.05)
            const budgetHz = Math.max(1, vm.targetRenderHz)
            const minStep = 1.0 / budgetHz
            _accumDt += safeDt
            if (_accumDt >= minStep || root.isDragging) {
                const stepDt = Math.min(_accumDt > 0 ? _accumDt : safeDt, 0.1)
                _accumDt = 0.0
                root.bodyAnimTime += stepDt
                if (root.isDragging || vm.locomotionNeedsTick) {
                    root.runLocomotionStep(stepDt)
                }
            }
        }
    }

    // Low-rate (4 Hz) decision timer when stationary
    Timer {
        id: locomotionIdleTimer
        interval: 250
        repeat: true
        running: !vm.dormant && !root.isStealth && !root.isCornerBadge &&
                 !root.isDragging && !vm.locomotionNeedsTick && vm.locomotionEnabled
        onTriggered: root.runLocomotionStep(0.25)
    }

    // Threat-spike flinch envelope
    SequentialAnimation {
        id: flinchAnim
        running: false
        NumberAnimation { target: root; property: "flinchBoost"; to: 0.11; duration: 75; easing.type: Easing.OutQuad }
        NumberAnimation { target: root; property: "flinchBoost"; to: 0.0;  duration: 320; easing.type: Easing.InSine }
    }

    Connections {
        target: vm
        function onSnapshotChanged() {
            if (!vm.dormant && !root.isStealth && vm.animPulse > 0.35 && !flinchAnim.running) {
                flinchAnim.start()
            }
        }
        function onLocomotionConfigChanged() {
            if (!vm.dormant && !root.isStealth) root.runLocomotionStep(0.016)
        }
    }

    Item {
        id: keyHandler
        anchors.fill: parent
        focus: true
        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_D) {
                root.showDiag = !root.showDiag
                if (root.showDiag) root.showArchPanel = false
                event.accepted = true
            } else if (event.key === Qt.Key_C) {
                root.showArchPanel = !root.showArchPanel
                if (root.showArchPanel) root.showDiag = false
                event.accepted = true
            } else if (event.key === Qt.Key_M) {
                vm.toggleLocomotion()
                event.accepted = true
            } else if (event.key === Qt.Key_Q) {
                Qt.quit()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape && (root.showDiag || root.showArchPanel)) {
                root.showDiag = false
                root.showArchPanel = false
                event.accepted = true
            }
        }
    }

    HoverHandler { id: windowHover }

    // ================================================================
    //  ORGANISM STAGE
    // ================================================================
    Item {
        id: organismStage
        width:  root.isCornerBadge ? 104 : 280
        height: root.isCornerBadge ? 104 : 300

        MouseArea {
            anchors.fill: parent
            property point startPos
            acceptedButtons: Qt.LeftButton | Qt.RightButton

            onPressed: (m) => {
                startPos = Qt.point(m.x, m.y)
                root.requestActivate()
                keyHandler.forceActiveFocus()
                if (m.button === Qt.RightButton && !root.isCornerBadge) {
                    root.showDiag = !root.showDiag
                    if (root.showDiag) root.showArchPanel = false
                    m.accepted = true
                } else {
                    root.isDragging = true
                }
            }
            onPositionChanged: (m) => {
                if (pressed && (m.buttons & Qt.LeftButton)) {
                    root.x += m.x - startPos.x
                    root.y += m.y - startPos.y
                }
            }
            onReleased: root.isDragging = false
            onCanceled: root.isDragging = false
        }

        // Dynamic ground contact shadow
        readonly property real walkBounce: (vm.isWalking || vm.walkIntensity > 0.01)
            ? -Math.abs(Math.sin(vm.walkPhase)) * 7.0 * vm.walkIntensity
            : 0.0

        Rectangle {
            id: groundShadow
            visible: !root.isCornerBadge
            anchors {
                horizontalCenter: organismContainer.horizontalCenter
                top: organismContainer.bottom
                topMargin: -14
            }
            readonly property real liftFactor: Math.max(0.0, Math.min(1.0, (-organismStage.walkBounce) / 9.0))
            width:  Math.max(40, organismContainer.width * (0.55 + vm.hypertrophy * 0.25 - liftFactor * 0.15))
            height: vm.isSitting ? 10 : 7
            radius: height / 2
            color:  Qt.rgba(0, 0, 0, vm.dormant ? 0.16 : (0.36 - liftFactor * 0.14))
        }

        // Procedural Scene Graph Body + Batched Particles
        Item {
            id: organismContainer
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: root.isCornerBadge ? 4 : 8

            readonly property real baseSize: root.isCornerBadge
                ? 92
                : Math.round(165 + vm.hypertrophy * 55 + vm.energyReserve * 22)

            width:  baseSize
            height: baseSize
            Behavior on width  { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }
            Behavior on height { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }

            readonly property real squashY: vm.walkIntensity > 0.01
                ? (1.0 + Math.cos(vm.walkPhase * 2.0) * 0.045 * vm.walkIntensity)
                : 1.0
            readonly property real squashX: 1.0 / Math.max(0.85, squashY)

            scale: (root.isDragging ? 1.06 : 1.0) + root.flinchBoost
            rotation: root.isDragging
                ? vm.swayRotation
                : (vm.edgePeekSide !== 0 ? -vm.edgePeekSide * 12.0 : vm.gazeLean + vm.swayRotation)

            transform: [
                Scale {
                    origin.x: organismContainer.width / 2
                    origin.y: organismContainer.height
                    xScale: organismContainer.squashX
                    yScale: organismContainer.squashY
                },
                Translate {
                    x: vm.swayOffsetX + vm.gazeShiftX
                    y: vm.swayOffsetY + organismStage.walkBounce
                }
            ]

            OrganismBodyItem {
                id: procBody
                anchors.fill: parent
                viewModel: vm
                animTimeSec: root.bodyAnimTime
                walkPhase: vm.walkPhase
                walkIntensity: vm.walkIntensity
                facingDir: vm.facingDir
                gazeX: Math.max(-1.0, Math.min(1.0, vm.gazeShiftX / 6.0))
            }
        }

        // Compact vital ribbon (Integrity + Stamina) under body
        Column {
            visible: !root.isCornerBadge && !vm.dormant
            anchors {
                horizontalCenter: organismContainer.horizontalCenter
                top: organismContainer.bottom
                topMargin: 2
            }
            spacing: 2
            width: 118

            // Integrity bar
            Rectangle {
                width: parent.width; height: 4; radius: 2
                color: Qt.rgba(1, 1, 1, 0.14)
                Rectangle {
                    width: parent.width * vm.integrity; height: parent.height; radius: 2
                    color: vm.integrity > 0.6 ? "#34d399" : (vm.integrity > 0.3 ? "#fbbf24" : "#f87171")
                    Behavior on width { NumberAnimation { duration: 250 } }
                }
            }
            // Stamina bar
            Rectangle {
                width: parent.width; height: 3; radius: 1.5
                color: Qt.rgba(1, 1, 1, 0.10)
                Rectangle {
                    width: parent.width * vm.stamina; height: parent.height; radius: 1.5
                    color: vm.behaviour === "Overdrive" ? "#fb7185" : "#38bdf8"
                    Behavior on width { NumberAnimation { duration: 150 } }
                }
            }
        }

        // State & Rage / Gen pill
        Rectangle {
            id: stateBadge
            visible: !root.isCornerBadge
            anchors {
                horizontalCenter: organismContainer.horizontalCenter
                top: organismContainer.bottom
                topMargin: 14
            }
            width: badgeText.implicitWidth + 16
            height: 20
            radius: 10
            color: vm.behaviour === "Overdrive" ? Qt.rgba(0.55, 0.08, 0.18, 0.90) : Qt.rgba(0.05, 0.06, 0.10, 0.80)
            border.color: vm.behaviour === "Overdrive" ? "#fb7185" : Qt.rgba(1, 1, 1, 0.15)
            border.width: 1

            Text {
                id: badgeText
                anchors.centerIn: parent
                color: "#f1f5f9"
                font.pixelSize: 10
                font.bold: true
                text: (vm.behaviour === "Overdrive" ? "⚡ RAGE MODE" : vm.behaviour.toUpperCase()) +
                      " · T" + vm.qualityTier + " · G" + vm.generation +
                      (vm.syntheticMode ? " [SYN]" : "")
            }
        }

        // Hover quick-control pills
        Row {
            id: actionPills
            visible: !root.isCornerBadge && (windowHover.hovered || root.showArchPanel || root.showDiag)
            anchors {
                horizontalCenter: organismContainer.horizontalCenter
                top: stateBadge.bottom
                topMargin: 5
            }
            spacing: 5

            Repeater {
                model: [
                    { label: "Form [C]", active: root.showArchPanel, action: "form" },
                    { label: vm.locomotionEnabled ? "Move [M]" : "Still [M]", active: vm.locomotionEnabled, action: "move" },
                    { label: "Diag [D]", active: root.showDiag, action: "diag" },
                    { label: "Quit", active: false, action: "quit" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    height: 19
                    width: pillTxt.implicitWidth + 12
                    radius: 9
                    color: modelData.active ? Qt.rgba(0.22, 0.68, 0.95, 0.35) : Qt.rgba(0.06, 0.07, 0.11, 0.88)
                    border.color: modelData.active ? "#38bdf8" : Qt.rgba(1, 1, 1, 0.18)
                    border.width: 1
                    Text {
                        id: pillTxt
                        anchors.centerIn: parent
                        text: modelData.label
                        color: "#e2e8f0"
                        font.pixelSize: 9
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (modelData.action === "form") {
                                root.showArchPanel = !root.showArchPanel
                                if (root.showArchPanel) root.showDiag = false
                            } else if (modelData.action === "move") {
                                vm.toggleLocomotion()
                            } else if (modelData.action === "diag") {
                                root.showDiag = !root.showDiag
                                if (root.showDiag) root.showArchPanel = false
                            } else if (modelData.action === "quit") {
                                Qt.quit()
                            }
                        }
                    }
                }
            }
        }

        // Developer Diagnostics Overlay ([D] / Right-Click)
        Rectangle {
            id: diagBox
            visible: root.showDiag && !root.isCornerBadge
            anchors.fill: parent
            anchors.margins: 6
            radius: 12
            color: Qt.rgba(0.04, 0.05, 0.08, 0.94)
            border.color: Qt.rgba(0.4, 0.8, 1.0, 0.30)
            border.width: 1

            Column {
                anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
                spacing: 4

                Row {
                    width: parent.width
                    Text {
                        text: "PROMETHEUS v2 DIAGNOSTICS"
                        color: "#38bdf8"
                        font.pixelSize: 10
                        font.bold: true
                        width: parent.width - 20
                    }
                    Text {
                        text: "✕"
                        color: "#94a3b8"
                        font.pixelSize: 11
                        MouseArea {
                            anchors.fill: parent; anchors.margins: -4
                            onClicked: root.showDiag = false
                        }
                    }
                }

                Text {
                    text: vm.archetypeName + " · Gen " + vm.generation + " (" + vm.renderMode + ")"
                    color: "#cbd5e1"; font.pixelSize: 9; font.family: "Consolas"
                }

                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1,1,1,0.10) }

                Text { text: "PHYSIOLOGY & MORPHOLOGY"; color: "#facc15"; font.pixelSize: 9; font.bold: true }
                Grid {
                    columns: 2; columnSpacing: 8; rowSpacing: 2; width: parent.width
                    Text { text: "Energy  " + Math.round(vm.energyReserve*100) + "%"; color: "#86efac"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Stamina " + Math.round(vm.stamina*100) + "%";       color: "#7dd3fc"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Fatigue " + Math.round(vm.fatigue*100) + "%";       color: "#fdba74"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Arousal " + Math.round(vm.arousal*100) + "%";       color: "#fda4af"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Load    " + Math.round(vm.allostaticLoad*100) + "%"; color: "#fca5a5"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Integr  " + Math.round(vm.integrity*100) + "%";     color: "#34d399"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Muscle  " + Math.round(vm.hypertrophy*100) + "%";   color: "#f472b6"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Resil   " + Math.round(vm.resilience*100) + "%";    color: "#93c5fd"; font.pixelSize: 9; font.family: "Consolas" }
                }

                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1,1,1,0.10) }

                Text { text: "4D ECOLOGY (" + vm.activeContext + ")"; color: "#c084fc"; font.pixelSize: 9; font.bold: true }
                Grid {
                    columns: 2; columnSpacing: 8; rowSpacing: 2; width: parent.width
                    Text { text: "Threat  " + Math.round(vm.threatPressure*100) + "%";       color: "#fca5a5"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Kinetic " + Math.round(vm.kineticIntensity*100) + "%";     color: "#fb7185"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Nutrnt  " + Math.round(vm.nutrientAvailability*100) + "%"; color: "#6ee7b7"; font.pixelSize: 9; font.family: "Consolas" }
                    Text { text: "Novelty " + Math.round(vm.novelty*100) + "%";              color: "#d8b4fe"; font.pixelSize: 9; font.family: "Consolas" }
                }

                Rectangle { width: parent.width; height: 1; color: Qt.rgba(1,1,1,0.10) }

                Text { text: "HOST & SELF TELEMETRY"; color: "#38bdf8"; font.pixelSize: 9; font.bold: true }
                Text {
                    text: "CPU " + (vm.hostCpuValid ? Math.round(vm.hostCpuPct) + "%" : "N/A") +
                          "  RAM " + (vm.hostRamValid ? Math.round(vm.hostRamPct) + "%" : "N/A") +
                          "  GPU " + (vm.hostGpuValid ? Math.round(vm.hostGpuPct) + "%" : "N/A")
                    color: "#e2e8f0"; font.pixelSize: 9; font.family: "Consolas"
                }
                Text {
                    text: "Self: " + vm.selfCpuPct.toFixed(2) + "% CPU · " + vm.selfMemoryMb.toFixed(1) + " MB"
                    color: "#94a3b8"; font.pixelSize: 9; font.family: "Consolas"
                }
                Text {
                    text: "Sim " + vm.measuredSimHz.toFixed(1) + " Hz · Particles " + vm.activeParticles +
                          " · " + vm.locomotionMode
                    color: "#94a3b8"; font.pixelSize: 9; font.family: "Consolas"
                }
            }
        }
    }

    // Side Archetype & Traits panel
    ArchetypePanel {
        visible: root.showArchPanel && !root.isCornerBadge
        anchors {
            left: organismStage.right
            leftMargin: 4
            top: parent.top
            topMargin: 8
        }
        onCloseRequested: root.showArchPanel = false
    }
}
