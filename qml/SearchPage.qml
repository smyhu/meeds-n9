// Search on the NAS: the NAS does the work (Universal Search index where it
// covers the folder, otherwise File Station), results arrive while it runs.
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import MeeDS 1.0
import "i18n.js" as T

Page {
    id: page
    orientationLock: PageOrientation.LockPortrait
    property string folder: ""          // "" = the whole NAS
    property string folderTitle: ""
    property string token: ""
    property bool running: false
    property bool indexed: false
    property int total: 0
    property int error: 0
    property bool started: false

    function start() {
        var q = field.text.replace(/^\s+|\s+$/g, "")
        if (q == "") return
        field.platformCloseSoftwareInputPanel()
        files.clear()
        error = 0
        total = 0
        started = true
        running = true
        token = "" + Math.random()
        nas.search(folder, q, true, token)
    }
    function stop() {
        nas.stopSearch()
        running = false
    }

    FileModel { id: files }

    Connections {
        target: nas
        onSearchResults: {
            if (token != page.token) return
            page.indexed = indexed
            if (error != 0) page.error = error
            files.append(items)
            page.total = total
            if (finished) page.running = false
        }
    }
    Component.onDestruction: if (running) nas.stopSearch()

    Image { source: "background.png"; y: -36; smooth: false }
    Header {
        id: header
        text: page.folder == "" ? T.t("Search the whole NAS") : T.t("Search in %1", page.folderTitle)
        subText: !page.started ? (page.folder == "" ? T.t("Whole NAS") : page.folder)
                 : page.running ? T.t("Searching… %1", files.loaded)
                 : page.error != 0 ? T.t("Search failed.")
                 : (page.total > files.loaded ? T.t("Found: %1 (showing %2)", page.total, files.loaded) : T.t("Found: %1", files.loaded))
    }

    Item {
        id: bar
        anchors { top: header.bottom; left: parent.left; right: parent.right }
        height: 80
        TextField {
            id: field
            anchors { left: parent.left; leftMargin: 16; right: go.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            placeholderText: T.t("File name")
            inputMethodHints: Qt.ImhNoPredictiveText
            Keys.onReturnPressed: page.start()
        }
        Button {
            id: go
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            width: 150
            text: page.running ? T.t("Stop") : T.t("Search")
            onClicked: page.running ? page.stop() : page.start()
        }
    }

    ListView {
        id: list
        anchors { top: bar.bottom; left: parent.left; right: parent.right; bottom: downloadBar.top }
        clip: true
        model: files
        cacheBuffer: 400
        delegate: FileRow {
            showFolder: true
            onClicked: {
                if (model.isdir) pageStack.push(Qt.resolvedUrl("FolderPage.qml"), { path: model.path, title: model.name })
                else appWindow.openFile(model.path, model.size, model.name)
            }
            onPressAndHold: { menu.item = { path: model.path, size: model.size, name: model.name, isdir: model.isdir }; menu.open() }
        }
    }
    ScrollDecorator { flickableItem: list }

    Text {
        anchors.centerIn: list
        width: parent.width - 64
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        visible: page.started && !page.running && files.count == 0
        text: page.error != 0 ? T.netText(nas.errorMessage(page.error)) : T.t("Nothing found")
        font.family: "Nokia Pure Text Light"
        font.pixelSize: 32
        color: "#8C8C8C"
    }
    BusyIndicator {
        anchors.centerIn: list
        running: page.running && files.count == 0
        visible: running
        platformStyle: BusyIndicatorStyle { size: "large" }
    }

    DownloadBar { id: downloadBar; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }

    ContextMenu {
        id: menu
        property variant item
        MenuLayout {
            MenuItem {
                text: T.t("Show folder")
                onClicked: {
                    var p = menu.item.path.substring(0, menu.item.path.lastIndexOf("/"))
                    pageStack.push(Qt.resolvedUrl("FolderPage.qml"), { path: p, title: p.substring(p.lastIndexOf("/") + 1) })
                }
            }
            MenuItem { visible: !menu.item || !menu.item.isdir; text: T.t("Open"); onClicked: appWindow.openFile(menu.item.path, menu.item.size, menu.item.name) }
            MenuItem { visible: !menu.item || !menu.item.isdir; text: T.t("Save to phone"); onClicked: appWindow.save(menu.item.path, menu.item.size) }
        }
    }

    tools: ToolBarLayout {
        ToolIcon { iconId: "toolbar-back"; onClicked: { if (page.running) page.stop(); pageStack.pop() } }
    }

    Component.onCompleted: field.forceActiveFocus()
}
