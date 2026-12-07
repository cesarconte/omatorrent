pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: row

    required property int index
    required property string link
    required property string name
    required property string formattedSize
    required property int seeds
    required property int leechers
    required property string engineId
    required property string engineName
    required property string descLink
    required property string formattedDate
    required property bool isMagnet

    readonly property bool isCurrent: ListView.isCurrentItem
    readonly property color seedColor: theme.colors.green
    readonly property color leechColor: theme.colors.blue

    width: ListView.view ? ListView.view.width : 600
    implicitHeight: contentRow.implicitHeight + 20
    radius: Math.min(4, theme.radius)
    color: isCurrent
        ? theme.colors.selection
        : (rowHover.hovered ? Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.05))
                            : (theme.colors.lighter_background || theme.background))
    border.width: 1
    border.color: isCurrent ? theme.accent : theme.colors.selection

    HoverHandler {
        id: rowHover
        cursorShape: Qt.PointingHandCursor
    }

    TapHandler {
        acceptedButtons: Qt.LeftButton
        onTapped: {
            if (row.ListView.view)
                row.ListView.view.currentIndex = row.index;
        }
        onDoubleTapped: backend.downloadByLink(row.link, row.engineId, row.name)
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: contextMenu.popup()
    }

    Menu {
        id: contextMenu
        Material.roundedScale: theme.radius

        MenuItem {
            text: qsTr("Download in Transmission")
            onTriggered: backend.downloadByLink(row.link, row.engineId, row.name)
        }
        MenuItem {
            text: row.isMagnet ? qsTr("Copy magnet link") : qsTr("Copy torrent link")
            onTriggered: backend.copyMagnetOrLink(row.link)
        }
        MenuItem {
            enabled: row.descLink.length > 0
            text: qsTr("Open description page")
            onTriggered: backend.openDescriptionPage(row.descLink)
        }
    }

    RowLayout {
        id: contentRow
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        anchors.topMargin: 10
        anchors.bottomMargin: 10
        spacing: 12

        // Magnet vs .torrent badge
        Rectangle {
            Layout.preferredWidth: 34
            Layout.preferredHeight: 34
            Layout.alignment: Qt.AlignVCenter
            radius: Math.min(4, theme.radius)
            color: row.isMagnet
                ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.16)
                : Qt.rgba(row.leechColor.r, row.leechColor.g, row.leechColor.b, 0.16)
            border.width: 1
            border.color: row.isMagnet ? theme.accent : row.leechColor

            Label {
                anchors.centerIn: parent
                text: row.isMagnet ? "M" : "T"
                font.pixelSize: 13
                font.bold: true
                color: row.isMagnet ? theme.accent : row.leechColor
            }
        }

        // Title and metadata
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: 4

            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: row.name
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: theme.foreground
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 8

                Rectangle {
                    Layout.preferredHeight: 20
                    implicitWidth: Math.min(200, engineText.implicitWidth + 12)
                    radius: Math.min(4, theme.radius)
                    color: theme.background
                    border.width: 1
                    border.color: theme.colors.selection

                    Label {
                        id: engineText
                        anchors.centerIn: parent
                        width: parent.width - 10
                        horizontalAlignment: Text.AlignHCenter
                        text: row.engineName
                        font.pixelSize: 11
                        color: theme.accent
                        elide: Text.ElideRight
                    }
                }

                Label {
                    text: row.formattedSize
                    font.pixelSize: 11
                    color: theme.colors.dark_foreground || theme.colors.muted
                }

                Label {
                    visible: row.formattedDate !== "—"
                    text: row.formattedDate
                    font.pixelSize: 11
                    color: theme.colors.muted
                }

                Item { Layout.fillWidth: true }
            }
        }

        // Seeders & Leechers
        RowLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 6

            Rectangle {
                Layout.preferredHeight: 26
                implicitWidth: Math.max(54, seedsLabel.implicitWidth + 14)
                radius: Math.min(4, theme.radius)
                color: row.seeds > 0
                    ? Qt.rgba(row.seedColor.r, row.seedColor.g, row.seedColor.b, 0.16)
                    : Qt.rgba(theme.colors.muted.r, theme.colors.muted.g, theme.colors.muted.b, 0.16)
                border.width: 1
                border.color: row.seeds > 0 ? row.seedColor : theme.colors.muted

                Label {
                    id: seedsLabel
                    anchors.centerIn: parent
                    text: "▲ " + (translator.language.length >= 0 ? row.seeds.toLocaleString(Qt.locale(), "f", 0) : "")
                    font.pixelSize: 12
                    font.bold: true
                    color: row.seeds > 0 ? row.seedColor : theme.colors.muted
                }
            }

            Rectangle {
                Layout.preferredHeight: 26
                implicitWidth: Math.max(48, leechLabel.implicitWidth + 14)
                radius: Math.min(4, theme.radius)
                color: Qt.rgba(row.leechColor.r, row.leechColor.g, row.leechColor.b, 0.14)
                border.width: 1
                border.color: row.leechColor

                Label {
                    id: leechLabel
                    anchors.centerIn: parent
                    text: "▼ " + (translator.language.length >= 0 ? row.leechers.toLocaleString(Qt.locale(), "f", 0) : "")
                    font.pixelSize: 12
                    color: row.leechColor
                }
            }
        }

        // Actions
        RowLayout {
            Layout.alignment: Qt.AlignVCenter
            spacing: 6

            Button {
                text: qsTr("Copy")
                flat: true
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.copyMagnetOrLink(row.link)
            }

            Button {
                visible: row.descLink.length > 0
                text: qsTr("Info")
                flat: true
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.openDescriptionPage(row.descLink)
            }

            Button {
                id: downloadBtn
                text: qsTr("Download")
                highlighted: true
                focusPolicy: Qt.NoFocus
                Material.roundedScale: theme.radius
                onClicked: backend.downloadByLink(row.link, row.engineId, row.name)
                contentItem: Label {
                    text: downloadBtn.text
                    font: downloadBtn.font
                    color: theme.accentForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
