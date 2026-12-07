pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Popup {
    id: dialog

    required property bool rightToLeft

    property string pendingRemoveId: ""
    property string pendingRemoveName: ""
    readonly property bool hasPendingRemove: pendingRemoveId.length > 0

    function cancelPendingRemove() {
        pendingRemoveId = "";
        pendingRemoveName = "";
    }

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 20
    implicitWidth: Math.min(540, Overlay.overlay ? Overlay.overlay.width - 48 : 540)
    implicitHeight: Math.min(540, Overlay.overlay ? Overlay.overlay.height - 48 : 540)
    onClosed: cancelPendingRemove()

    background: Rectangle {
        color: theme.background
        border.color: theme.colors.selection
        border.width: 1
        radius: theme.radius
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        LayoutMirroring.enabled: dialog.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: qsTr("Search engines")
                font.pixelSize: 16
                font.bold: true
                elide: Text.ElideRight
            }

            Button {
                text: qsTr("Close")
                flat: true
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: dialog.close()
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            wrapMode: Text.Wrap
            text: qsTr("Standalone nova3 search plugins. Enable or disable trackers, check for upstream updates, or install a custom .py plugin.")
            font.pixelSize: 12
            color: theme.colors.dark_foreground || theme.colors.muted
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Button {
                Layout.fillWidth: true
                text: qsTr("Enable all")
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.setAllEnginesEnabled(true)
            }

            Button {
                Layout.fillWidth: true
                text: qsTr("Disable all")
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.setAllEnginesEnabled(false)
            }

            Button {
                Layout.fillWidth: true
                enabled: !backend.updatingEngines
                text: backend.updatingEngines ? qsTr("Checking...") : qsTr("Update")
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.updateEngines()
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: backend.engines
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: engineRow
                required property var modelData
                width: ListView.view ? ListView.view.width : 400
                height: 54
                radius: Math.min(4, theme.radius)
                color: theme.colors.lighter_background || theme.background
                border.width: 1
                border.color: theme.colors.selection

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        spacing: 2

                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: engineRow.modelData.name
                            font.pixelSize: 13
                            font.bold: true
                            elide: Text.ElideRight
                        }

                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: engineRow.modelData.url
                            font.pixelSize: 11
                            color: theme.colors.muted
                            elide: Text.ElideMiddle
                        }
                    }

                    Switch {
                        checked: engineRow.modelData.enabled
                        focusPolicy: Qt.NoFocus
                        Material.accent: theme.accent
                        onToggled: backend.setEngineEnabled(engineRow.modelData.id, checked)
                    }

                    Button {
                        id: rowRemoveBtn
                        text: qsTr("Remove")
                        flat: true
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: {
                            dialog.pendingRemoveId = engineRow.modelData.id;
                            dialog.pendingRemoveName = engineRow.modelData.name;
                        }
                        contentItem: Label {
                            text: rowRemoveBtn.text
                            font: rowRemoveBtn.font
                            color: theme.colors.red
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: dialog.hasPendingRemove
            Layout.fillWidth: true
            Layout.preferredHeight: confirmRow.implicitHeight + 16
            radius: Math.min(4, theme.radius)
            color: theme.colors.lighter_background || theme.background
            border.width: 1
            border.color: theme.colors.red

            RowLayout {
                id: confirmRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 8

                Label {
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    wrapMode: Text.Wrap
                    text: qsTr("Remove engine \"%1\"?").arg(dialog.pendingRemoveName)
                    font.pixelSize: 12
                }

                Button {
                    text: qsTr("Cancel")
                    flat: true
                    focusPolicy: Qt.NoFocus
                    Material.roundedScale: theme.radius
                    onClicked: dialog.cancelPendingRemove()
                }

                Button {
                    id: confirmRemoveBtn
                    text: qsTr("Remove")
                    flat: true
                    font.bold: true
                    focusPolicy: Qt.NoFocus
                    Material.roundedScale: theme.radius
                    onClicked: {
                        backend.removeEngine(dialog.pendingRemoveId);
                        dialog.cancelPendingRemove();
                    }
                    contentItem: Label {
                        text: confirmRemoveBtn.text
                        font: confirmRemoveBtn.font
                        color: theme.colors.red
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }

        Button {
            id: installPluginBtn
            Layout.fillWidth: true
            text: qsTr("Install plugin (.py)...")
            highlighted: true
            focusPolicy: Qt.NoFocus
            Material.roundedScale: theme.radius
            onClicked: backend.requestInstallPlugin()
            contentItem: Label {
                text: installPluginBtn.text
                font: installPluginBtn.font
                color: theme.accentForeground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
