pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1080
    height: 700
    minimumWidth: 760
    minimumHeight: 480
    visible: true
    title: "Omatorrent"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool typing: searchField.activeFocus || filterField.activeFocus || enginesDialog.opened
    readonly property int contentMode: (backend.totalResultsCount > 0 || backend.isSearching) ? 1 : 0

    property string toastText: ""
    property bool toastError: false

    readonly property var categoryList: [
        { id: "all",      label: qsTr("All") },
        { id: "movies",   label: qsTr("Movies") },
        { id: "tv",       label: qsTr("TV Shows") },
        { id: "music",    label: qsTr("Music") },
        { id: "games",    label: qsTr("Games") },
        { id: "software", label: qsTr("Software") },
        { id: "anime",    label: qsTr("Anime") },
        { id: "books",    label: qsTr("Books") }
    ]

    function currentCategoryLabel() {
        for (let i = 0; i < categoryList.length; ++i) {
            if (categoryList[i].id === backend.currentCategory)
                return categoryList[i].label;
        }
        return qsTr("All");
    }

    function formatInt(n) {
        return translator.language.length >= 0 ? n.toLocaleString(Qt.locale(), "f", 0) : "";
    }

    function submitSearch() {
        const q = searchField.text.trim();
        if (q.length > 0) {
            searchField.focus = false;
            backend.search(q);
        }
    }

    Timer {
        id: toastTimer
        interval: 3400
        repeat: false
        onTriggered: win.toastText = ""
    }

    Connections {
        target: backend
        function onToastNotification(message, isError) {
            win.toastText = message;
            win.toastError = isError;
            toastTimer.restart();
        }
    }

    // Global & navigation shortcuts (window-scoped, never ApplicationShortcut)
    Shortcut { sequence: "Ctrl+F"; onActivated: { searchField.forceActiveFocus(); searchField.selectAll(); } }
    Shortcut { sequence: "Ctrl+L"; onActivated: { filterField.forceActiveFocus(); filterField.selectAll(); } }
    Shortcut { sequence: "Ctrl+B"; onActivated: backend.toggleSidebar() }
    Shortcut { sequence: "Ctrl+E"; onActivated: enginesDialog.opened ? enginesDialog.close() : enginesDialog.open() }
    Shortcut { sequence: "Ctrl+T"; onActivated: backend.openTransmission() }
    Shortcut { sequence: "Ctrl+U"; onActivated: backend.updateEngines() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "F1"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut {
        sequence: "Escape"
        onActivated: {
            if (help.opened) {
                help.close();
            } else if (enginesDialog.opened) {
                if (enginesDialog.hasPendingRemove)
                    enginesDialog.cancelPendingRemove();
                else
                    enginesDialog.close();
            } else if (backend.isSearching) {
                backend.stopSearch();
            } else if (searchField.activeFocus || filterField.activeFocus) {
                searchField.focus = false;
                filterField.focus = false;
            }
        }
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing && !help.opened; onActivated: Qt.quit() }
    Shortcut { sequence: "/"; enabled: !win.typing && !help.opened; onActivated: { searchField.forceActiveFocus(); searchField.selectAll(); } }
    Shortcut { sequence: "Up"; enabled: !win.typing && !help.opened && resultsList.count > 0; onActivated: resultsList.decrementCurrentIndex() }
    Shortcut { sequence: "Down"; enabled: !win.typing && !help.opened && resultsList.count > 0; onActivated: resultsList.incrementCurrentIndex() }
    Shortcut {
        sequence: "Return"
        enabled: !win.typing && !help.opened && resultsList.count > 0 && resultsList.currentIndex >= 0
        onActivated: backend.downloadTorrent(resultsList.currentIndex)
    }
    Shortcut {
        sequence: "C"
        enabled: !win.typing && !help.opened && resultsList.count > 0 && resultsList.currentIndex >= 0
        onActivated: {
            const row = backend.resultsModel.getRow(resultsList.currentIndex);
            if (row && row.link)
                backend.copyMagnetOrLink(row.link);
        }
    }
    Shortcut {
        sequence: "O"
        enabled: !win.typing && !help.opened && resultsList.count > 0 && resultsList.currentIndex >= 0
        onActivated: {
            const row = backend.resultsModel.getRow(resultsList.currentIndex);
            if (row && row.descLink)
                backend.openDescriptionPage(row.descLink);
        }
    }
    Shortcut {
        sequence: "S"
        enabled: !win.typing && !help.opened
        onActivated: backend.resultsModel.minSeeds = backend.resultsModel.minSeeds > 0 ? 0 : 1
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            // Left sidebar: Categories + Engines
            Rectangle {
                id: sidebar
                objectName: "sidebar"
                visible: backend.sidebarVisible
                Layout.preferredWidth: 228
                Layout.fillHeight: true
                color: theme.colors.lighter_background || theme.background

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 6

                    Label {
                        Layout.leftMargin: 8
                        Layout.topMargin: 2
                        text: qsTr("Categories")
                        font.pixelSize: 11
                        font.bold: true
                        color: theme.colors.muted
                    }

                    Repeater {
                        model: win.categoryList

                        delegate: Rectangle {
                            id: catDelegate
                            required property var modelData
                            readonly property bool selected: backend.currentCategory === modelData.id

                            Layout.fillWidth: true
                            Layout.preferredHeight: 30
                            radius: Math.min(4, theme.radius)
                            color: selected ? theme.colors.selection : "transparent"

                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: backend.currentCategory = catDelegate.modelData.id }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: catDelegate.modelData.label
                                    font.pixelSize: 13
                                    font.weight: catDelegate.selected ? Font.DemiBold : Font.Normal
                                    color: catDelegate.selected ? theme.accent : theme.foreground
                                    elide: Text.ElideRight
                                }

                                Label {
                                    visible: catDelegate.selected && backend.totalResultsCount > 0
                                    text: win.formatInt(backend.totalResultsCount)
                                    font.pixelSize: 11
                                    color: theme.colors.muted
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        Layout.topMargin: 4
                        Layout.bottomMargin: 4
                        color: theme.colors.selection
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 4

                        Label {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: qsTr("Engines (%1)").arg(backend.enabledEnginesCount)
                            font.pixelSize: 11
                            font.bold: true
                            color: theme.colors.muted
                            elide: Text.ElideRight
                        }

                        Label {
                            text: backend.resultsModel.engineFilter !== "all" ? qsTr("Show all") : qsTr("Manage")
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            color: theme.accent

                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler {
                                onTapped: {
                                    if (backend.resultsModel.engineFilter !== "all")
                                        backend.resultsModel.engineFilter = "all";
                                    else
                                        enginesDialog.open();
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        radius: Math.min(4, theme.radius)
                        color: backend.resultsModel.engineFilter === "all" ? theme.colors.selection : "transparent"

                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: backend.resultsModel.engineFilter = "all" }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10

                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: qsTr("All engines")
                                font.pixelSize: 12
                                font.weight: backend.resultsModel.engineFilter === "all" ? Font.DemiBold : Font.Normal
                                elide: Text.ElideRight
                            }

                            Label {
                                visible: backend.totalResultsCount > 0
                                text: win.formatInt(backend.totalResultsCount)
                                font.pixelSize: 11
                                color: theme.colors.muted
                            }
                        }
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 2
                        model: backend.engines
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: engFilterRow
                            required property var modelData
                            readonly property bool selected: backend.resultsModel.engineFilter === modelData.id

                            width: ListView.view ? ListView.view.width : 200
                            height: 28
                            radius: Math.min(4, theme.radius)
                            color: selected ? theme.colors.selection : "transparent"

                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler {
                                onTapped: {
                                    backend.resultsModel.engineFilter = engFilterRow.selected
                                        ? "all"
                                        : engFilterRow.modelData.id;
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 7
                                    Layout.preferredHeight: 7
                                    radius: 4
                                    color: engFilterRow.modelData.running
                                        ? theme.accent
                                        : (engFilterRow.modelData.enabled ? theme.colors.green : theme.colors.muted)
                                }

                                Label {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: engFilterRow.modelData.name
                                    font.pixelSize: 12
                                    color: engFilterRow.modelData.enabled ? theme.foreground : theme.colors.muted
                                    elide: Text.ElideRight
                                }

                                Label {
                                    visible: engFilterRow.modelData.resultCount > 0
                                    text: win.formatInt(engFilterRow.modelData.resultCount)
                                    font.pixelSize: 11
                                    color: theme.colors.muted
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: theme.colors.selection
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("Open Transmission")
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: backend.openTransmission()
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("Manage engines")
                        flat: true
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: enginesDialog.open()
                    }
                }
            }

            // 1px vertical divider
            Rectangle {
                visible: backend.sidebarVisible
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: theme.colors.selection
            }

            // Right main pane
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 16
                spacing: 12

                // Top header + search row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Button {
                        id: sidebarToggleBtn
                        objectName: "sidebarToggleButton"
                        flat: true
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                        padding: 0
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        ToolTip.visible: hovered
                        ToolTip.text: backend.sidebarVisible ? qsTr("Hide sidebar") : qsTr("Show sidebar")
                        onClicked: backend.toggleSidebar()

                        contentItem: Item {
                            implicitWidth: 16
                            implicitHeight: 13

                            Rectangle {
                                anchors.centerIn: parent
                                width: 16
                                height: 13
                                radius: Math.min(2, theme.radius)
                                color: "transparent"
                                border.width: 1.5
                                border.color: backend.sidebarVisible ? theme.accent : theme.colors.muted

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 5
                                    color: backend.sidebarVisible ? theme.accent : "transparent"
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.leftMargin: 5
                                    anchors.top: parent.top
                                    anchors.bottom: parent.bottom
                                    width: 1
                                    color: backend.sidebarVisible ? theme.accent : theme.colors.muted
                                }
                            }
                        }
                    }

                    Label {
                        text: win.currentCategoryLabel()
                        font.pixelSize: 18
                        font.bold: true
                    }

                    Rectangle {
                        visible: backend.totalResultsCount > 0
                        Layout.preferredHeight: 24
                        implicitWidth: badgeCountLabel.implicitWidth + 16
                        radius: Math.min(4, theme.radius)
                        color: theme.colors.lighter_background || theme.background
                        border.width: 1
                        border.color: theme.colors.selection

                        Label {
                            id: badgeCountLabel
                            anchors.centerIn: parent
                            text: backend.filteredResultsCount === backend.totalResultsCount
                                ? qsTr("%Ln results", "", backend.totalResultsCount)
                                : qsTr("%1 of %2").arg(backend.filteredResultsCount).arg(backend.totalResultsCount)
                            font.pixelSize: 11
                            color: theme.colors.dark_foreground || theme.foreground
                        }
                    }

                    Item { Layout.fillWidth: true }

                    TextField {
                        id: filterField
                        objectName: "filterField"
                        Layout.preferredWidth: 190
                        placeholderText: qsTr("Filter results...")
                        text: backend.resultsModel.filterText
                        Material.roundedScale: theme.radius
                        onTextChanged: backend.resultsModel.filterText = text
                    }

                    Button {
                        text: qsTr("Seeded only")
                        checkable: true
                        checked: backend.resultsModel.minSeeds > 0
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: backend.resultsModel.minSeeds = backend.resultsModel.minSeeds > 0 ? 0 : 1
                    }
                }

                // Search input row
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    TextField {
                        id: searchField
                        objectName: "searchField"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        placeholderText: qsTr("Search torrents (e.g. Arch Linux, Ubuntu, Blender)...")
                        Material.roundedScale: theme.radius
                        onAccepted: win.submitSearch()
                    }

                    Button {
                        id: searchBtn
                        objectName: "searchButton"
                        text: backend.isSearching ? qsTr("Stop") : qsTr("Search")
                        highlighted: !backend.isSearching
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: {
                            if (backend.isSearching)
                                backend.stopSearch();
                            else
                                win.submitSearch();
                        }
                        contentItem: Label {
                            text: searchBtn.text
                            font: searchBtn.font
                            color: backend.isSearching ? theme.colors.red : theme.accentForeground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        visible: backend.totalResultsCount > 0 && !backend.isSearching
                        text: qsTr("Clear")
                        focusPolicy: Qt.NoFocus
                        Material.roundedScale: theme.radius
                        onClicked: backend.clearResults()
                    }
                }

                // Status & sort bar
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ProgressBar {
                        visible: backend.isSearching
                        Layout.preferredWidth: 120
                        from: 0.0
                        to: 1.0
                        value: backend.searchProgress
                        Material.accent: theme.accent
                    }

                    Label {
                        objectName: "statusLabel"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: backend.statusMessage
                        font.pixelSize: 12
                        color: theme.colors.dark_foreground || theme.colors.muted
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        spacing: 4

                        Label {
                            text: qsTr("Sort:")
                            font.pixelSize: 11
                            color: theme.colors.muted
                        }

                        Repeater {
                            model: [
                                { key: "seeds",    label: qsTr("Seeds") },
                                { key: "size",     label: qsTr("Size") },
                                { key: "leechers", label: qsTr("Leechers") },
                                { key: "date",     label: qsTr("Date") },
                                { key: "name",     label: qsTr("Name") }
                            ]

                            delegate: Rectangle {
                                id: sortChip
                                required property var modelData
                                readonly property bool active: backend.resultsModel.sortField === modelData.key

                                Layout.preferredHeight: 24
                                implicitWidth: sortChipLabel.implicitWidth + 14
                                radius: Math.min(4, theme.radius)
                                color: active ? theme.colors.selection : "transparent"
                                border.width: 1
                                border.color: active ? theme.accent : theme.colors.selection

                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                TapHandler {
                                    onTapped: {
                                        if (sortChip.active) {
                                            backend.resultsModel.sortDescending = !backend.resultsModel.sortDescending;
                                        } else {
                                            backend.resultsModel.sortField = sortChip.modelData.key;
                                            backend.resultsModel.sortDescending = (sortChip.modelData.key !== "name");
                                        }
                                    }
                                }

                                Label {
                                    id: sortChipLabel
                                    anchors.centerIn: parent
                                    text: sortChip.modelData.label + (sortChip.active ? (backend.resultsModel.sortDescending ? " ↓" : " ↑") : "")
                                    font.pixelSize: 11
                                    font.bold: sortChip.active
                                    color: sortChip.active ? theme.accent : theme.foreground
                                }
                            }
                        }
                    }
                }

                // Main content area: Page 0 = Welcome / Empty, Page 1 = Results
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: win.contentMode

                    // Page 0: Welcome / empty state
                    Item {
                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 32, 520)
                            spacing: 14

                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                text: backend.lastSearchQuery.length > 0
                                    ? qsTr("No results found for \"%1\"").arg(backend.lastSearchQuery)
                                    : qsTr("Multi-tracker torrent search for Transmission")
                                font.pixelSize: 20
                                font.bold: true
                            }

                            Label {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                text: qsTr("Searches run across standalone nova3 plugins in parallel and send magnets or .torrent files directly to Transmission.")
                                font.pixelSize: 13
                                color: theme.colors.dark_foreground || theme.colors.muted
                            }

                            Label {
                                visible: !backend.transmissionInstalled
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                text: qsTr("Transmission was not detected on PATH. Install transmission-gtk or transmission-qt to open downloads automatically.")
                                font.pixelSize: 12
                                color: theme.colors.red
                            }

                            ColumnLayout {
                                visible: backend.recentSearches.length > 0
                                Layout.fillWidth: true
                                Layout.topMargin: 8
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true

                                    Label {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        text: qsTr("Recent searches")
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: theme.colors.muted
                                        elide: Text.ElideRight
                                    }

                                    Label {
                                        text: qsTr("Clear history")
                                        font.pixelSize: 12
                                        color: theme.accent
                                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                                        TapHandler { onTapped: backend.clearRecentSearches() }
                                    }
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Repeater {
                                        model: backend.recentSearches

                                        delegate: Rectangle {
                                            id: recentChip
                                            required property string modelData
                                            height: 28
                                            implicitWidth: recentText.implicitWidth + 18
                                            radius: Math.min(4, theme.radius)
                                            color: theme.colors.lighter_background || theme.background
                                            border.width: 1
                                            border.color: theme.colors.selection

                                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                                            TapHandler {
                                                onTapped: {
                                                    searchField.text = recentChip.modelData;
                                                    backend.search(recentChip.modelData);
                                                }
                                            }

                                            Label {
                                                id: recentText
                                                anchors.centerIn: parent
                                                text: recentChip.modelData
                                                font.pixelSize: 12
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Page 1: Results list
                    Item {
                        ListView {
                            id: resultsList
                            objectName: "resultsList"
                            anchors.fill: parent
                            clip: true
                            spacing: 8
                            boundsBehavior: Flickable.StopAtBounds
                            model: backend.resultsModel
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: TorrentRow {}
                        }

                        Label {
                            anchors.centerIn: parent
                            visible: backend.totalResultsCount > 0 && resultsList.count === 0
                            text: qsTr("No results match the current filter")
                            font.pixelSize: 14
                            color: theme.colors.muted
                        }
                    }
                }
            }
        }

        // Toast notification
        Rectangle {
            visible: win.toastText.length > 0
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            anchors.horizontalCenter: parent.horizontalCenter
            height: 36
            width: Math.min(parent.width - 48, toastMsg.implicitWidth + 32)
            radius: Math.min(4, theme.radius)
            color: win.toastError ? theme.colors.red : (theme.colors.lighter_background || theme.background)
            border.width: 1
            border.color: win.toastError ? theme.colors.red : theme.accent

            Label {
                id: toastMsg
                anchors.centerIn: parent
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: win.toastText
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: win.toastError ? "white" : theme.foreground
            }
        }
    }

    EnginesDialog {
        id: enginesDialog
        objectName: "enginesDialog"
        rightToLeft: win.rightToLeft
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 16
                font.bold: true
                Layout.bottomMargin: 6
            }

            Repeater {
                model: [
                    { keys: "Ctrl+F / /", action: qsTr("Focus search") },
                    { keys: "Ctrl+L", action: qsTr("Filter results") },
                    { keys: "Up / Down", action: qsTr("Select torrent") },
                    { keys: "Return", action: qsTr("Download in Transmission") },
                    { keys: "C", action: qsTr("Copy link") },
                    { keys: "O", action: qsTr("Open description page") },
                    { keys: "S", action: qsTr("Toggle seeded only") },
                    { keys: "Ctrl+B", action: qsTr("Toggle sidebar") },
                    { keys: "Ctrl+E", action: qsTr("Manage engines") },
                    { keys: "Ctrl+U", action: qsTr("Update engines") },
                    { keys: "Ctrl+T", action: qsTr("Open Transmission") },
                    { keys: "Escape", action: qsTr("Stop search or close dialog") },
                    { keys: "? / F1", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q / Ctrl+Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 110
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
