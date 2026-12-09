import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Controllers of player 1. Lists what SDL sees, assigns one to the emulated controller and tests the mapping.
// Changes are saved right away to controllerProfiles/controller0.xml (shared with the desktop interface).
Item {
    id: page

    property string title: qsTr("Controllers")
    signal openMapping()

    readonly property int player: 0
    property var player0: ({"enabled": false, "type": "", "devices": []})
    property var devices: []
    property var pressed: []
    property var phone: ({"hasMotion": false, "hasRumble": false, "motion": false, "rumble": false, "strength": 1.0, "description": ""})

    function reload() {
        player0 = cemu.inputPlayer(player)
        devices = cemu.availableInputDevices()
        phone = cemu.phoneInput()
    }

    function hasKeyboard() {
        for (var i = 0; i < player0.devices.length; i++) {
            if (player0.devices[i].api === "Keyboard")
                return true
        }
        return false
    }

    function isAssigned(uuid) {
        for (var i = 0; i < player0.devices.length; i++) {
            if (player0.devices[i].uuid === uuid)
                return true
        }
        return false
    }

    Component.onCompleted: reload()

    Connections {
        target: cemu
        function onInputChanged() { page.reload() }
    }

    // plugged / unplugged controllers show up without leaving the page
    Timer {
        interval: 1500
        running: page.visible
        repeat: true
        onTriggered: page.devices = cemu.availableInputDevices()
    }

    // live view of the held buttons
    Timer {
        interval: 60
        running: page.visible && page.player0.enabled
        repeat: true
        onTriggered: page.pressed = cemu.pressedInputButtons(page.player)
    }

    component SectionHeader: Label {
        Layout.fillWidth: true
        Layout.topMargin: 20
        Layout.leftMargin: 16
        Layout.rightMargin: 16
        font.pixelSize: 14
        font.bold: true
        opacity: 0.7
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + 24
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 0

            SectionHeader { text: qsTr("PLAYER 1") }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 6
                spacing: 4

                Label { text: qsTr("Emulated controller") }
                ComboBox {
                    id: typeCombo
                    Layout.fillWidth: true
                    model: [qsTr("Disabled")].concat(cemu.inputTypes())
                    currentIndex: {
                        if (!page.player0.enabled)
                            return 0
                        const i = cemu.inputTypes().indexOf(page.player0.type)
                        return i >= 0 ? i + 1 : 0
                    }
                    onActivated: function(index) {
                        cemu.setInputPlayerType(page.player, index === 0 ? "" : cemu.inputTypes()[index - 1])
                    }
                }
            }

            SwitchDelegate {
                id: touchSwitch
                Layout.fillWidth: true
                leftPadding: 16
                rightPadding: 16
                visible: page.player0.enabled && page.player0.type === cemu.inputTypes()[0]
                text: qsTr("On-screen gamepad")
                checked: page.hasKeyboard()
                onToggled: {
                    if (!cemu.setTouchGamepadEnabled(checked))
                        checked = Qt.binding(function() { return page.hasKeyboard() })
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: touchSwitch.visible
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.6
                text: qsTr("Shows buttons and sticks over the game, usable with the touch screen. The sticks are digital (8 directions).")
            }
            Button {
                id: editLayoutButton
                property bool pending: false
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: touchSwitch.visible && touchSwitch.checked
                enabled: !pending
                text: pending ? qsTr("Layout editor opens when the next game starts") : qsTr("Edit on-screen gamepad layout")
                onClicked: {
                    cemu.editTouchGamepadLayout()
                    pending = true
                }
                Component.onCompleted: pending = cemu.touchGamepadEditPending()
            }

            SectionHeader {
                text: qsTr("PHONE")
                visible: page.player0.enabled
            }

            SwitchDelegate {
                id: motionSwitch
                Layout.fillWidth: true
                leftPadding: 16
                rightPadding: 16
                visible: page.player0.enabled && page.phone.hasMotion
                text: qsTr("Motion controls")
                checked: page.phone.motion
                onToggled: {
                    if (!cemu.setPhoneMotion(checked))
                        checked = Qt.binding(function() { return page.phone.motion })
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: motionSwitch.visible
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.6
                text: qsTr("Uses the accelerometer and the gyroscope of the phone as the motion sensors of the GamePad. Hold the phone the way the game image is turned (see Game rotation in the settings).")
            }

            SwitchDelegate {
                id: rumbleSwitch
                Layout.fillWidth: true
                leftPadding: 16
                rightPadding: 16
                visible: page.player0.enabled && page.phone.hasRumble
                text: qsTr("Vibration")
                checked: page.phone.rumble
                onToggled: {
                    if (!cemu.setPhoneRumble(checked, strengthSlider.value))
                        checked = Qt.binding(function() { return page.phone.rumble })
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: rumbleSwitch.visible && rumbleSwitch.checked
                spacing: 12
                Label { text: qsTr("Strength") }
                Slider {
                    id: strengthSlider
                    Layout.fillWidth: true
                    from: 0.1
                    to: 1.0
                    stepSize: 0.1
                    value: page.phone.strength
                    onPressedChanged: {
                        if (!pressed)
                            cemu.setPhoneRumble(true, value)
                    }
                }
                Button {
                    text: qsTr("Test")
                    onClicked: cemu.testPhoneVibration(strengthSlider.value)
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                visible: rumbleSwitch.visible
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.6
                text: qsTr("The phone vibrates when the game rumbles the GamePad.")
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 6
                visible: page.player0.enabled && !page.phone.hasMotion && !page.phone.hasRumble
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.6
                text: qsTr("No motion sensor or vibration motor found on this phone.") + "\n" + page.phone.description
            }

            SectionHeader { text: qsTr("ASSIGNED CONTROLLER") }

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 6
                visible: page.player0.devices.length === 0
                wrapMode: Text.Wrap
                opacity: 0.7
                text: qsTr("None. Pick one in the list below.")
            }

            Repeater {
                model: page.player0.devices

                delegate: ItemDelegate {
                    id: assignedRow
                    required property var modelData
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: assignedRow.modelData.name
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: (assignedRow.modelData.connected ? qsTr("Connected") : qsTr("Not connected"))
                                      + " · " + assignedRow.modelData.api
                                font.pixelSize: 12
                                opacity: 0.6
                            }
                        }
                        ToolButton {
                            text: "✕"
                            font.pixelSize: 18
                            onClicked: cemu.removeInputDevice(page.player, assignedRow.modelData.uuid)
                            Accessible.name: qsTr("Remove")
                        }
                    }
                }
            }

            RowLayout {
                Layout.leftMargin: 16
                Layout.topMargin: 8
                spacing: 8
                visible: page.player0.devices.length > 0
                Button {
                    text: qsTr("Reset default mapping")
                    onClicked: cemu.resetInputMapping(page.player)
                }
                Button {
                    text: qsTr("Edit mapping")
                    onClicked: page.openMapping()
                }
            }

            SectionHeader { text: qsTr("DETECTED CONTROLLERS") }

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 6
                visible: page.devices.length === 0
                wrapMode: Text.Wrap
                opacity: 0.7
                text: qsTr("No controller detected. Connect one (Bluetooth or USB), it will show up here.")
            }

            Repeater {
                model: page.devices

                delegate: ItemDelegate {
                    id: deviceRow
                    required property var modelData
                    readonly property bool assigned: page.isAssigned(modelData.uuid)
                    Layout.fillWidth: true
                    contentItem: RowLayout {
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Label {
                                Layout.fillWidth: true
                                text: deviceRow.modelData.name
                                elide: Text.ElideRight
                            }
                            Label {
                                Layout.fillWidth: true
                                text: deviceRow.modelData.api
                                font.pixelSize: 12
                                opacity: 0.6
                            }
                        }
                        Button {
                            text: deviceRow.assigned ? qsTr("In use") : qsTr("Use")
                            enabled: !deviceRow.assigned
                            onClicked: cemu.assignInputDevice(page.player, deviceRow.modelData.uuid)
                        }
                    }
                }
            }

            SectionHeader {
                text: qsTr("TEST")
                visible: page.player0.enabled && page.player0.devices.length > 0
            }

            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                Layout.topMargin: 6
                visible: page.player0.enabled && page.player0.devices.length > 0
                wrapMode: Text.Wrap
                font.pixelSize: 16
                text: {
                    if (page.pressed.length === 0)
                        return qsTr("Press buttons on the controller...")
                    var parts = []
                    for (var i = 0; i < page.pressed.length; i++)
                        parts.push(page.pressed[i].name + "  ←  " + page.pressed[i].device)
                    return parts.join("\n")
                }
            }
        }
    }
}
