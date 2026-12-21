// One folder on the NAS (path "" = the list of shared folders).
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import MeeDS 1.0
import "i18n.js" as T

Page {
    id: page
    orientationLock: PageOrientation.LockPortrait
    property string path: ""
    property string title: ""
    property bool loading: true
    property int error: 0
    property string loadedSort: ""
    property int total: 0
    property string token: ""
    property variant next: null        // the next page to ask for, while this page is hidden

    function sortKey() { return appWindow.sortBy + (appWindow.sortDesc ? "-desc" : "") }

    function load() {
        loading = true
        error = 0
        total = 0
        next = null
        loadedSort = sortKey()
        token = "" + Math.random()
        nextType = "dir"
        files.clear()
        if (path == "") nas.listShares(); else nas.listFolder(path, 0, "dir", token)
    }

    // folders come first, page by page, then the files
    function ask(offset, filetype) {
        if (status == PageStatus.Inactive) {
            next = { offset: offset, filetype: filetype }      // continue when the page is shown again
            return
        }
        nas.listFolder(path, offset, filetype, token)
    }

    function tap(row) {
        var it = files.get(row)
        if (it.isdir) {
            pageStack.push(Qt.resolvedUrl("FolderPage.qml"), { path: it.path, title: it.name })
            return
        }
        if (T.viewable(it.ext)) {
            var p = files.pictures(it.path)
            nas.dropThumbQueue()
            pageStack.push(Qt.resolvedUrl("ViewerPage.qml"), { pictures: p.list, startIndex: p.index })
            return
        }
        openFile(it.path, it.size, it.name)
    }

    function openFile(path, size, name) { appWindow.openFile(path, size, name) }

    // files picked on the phone: ask once about names that are already here
    property variant pending: []
    function startUpload(list) {
        var same = 0
        for (var i = 0; i < list.length; ++i)
            if (files.hasName(list[i].substring(list[i].lastIndexOf("/") + 1))) same++
        pending = list
        if (same > 0) {
            replaceDialog.titleText = T.t("Replace %1 files?", same)
            replaceDialog.open()
        } else {
            nas.upload(list, path, false)
        }
    }
    function itemMenu(p, size, name, isdir) {
        if (path == "") return          // shared folders are managed in DSM
        menu.item = { path: p, size: size, name: name, isdir: isdir }
        menu.open()
    }
    function parentOf(p) { return p.substring(0, p.lastIndexOf("/")) }

    FileModel { id: files }

    Connections {
        target: nas
        onSharesListed: {
            if (page.path != "") return
            page.loading = false
            page.error = error
            page.total = items.length
            files.append(items)
        }
        onFolderListed: {
            if (path != page.path || token != page.token) return
            if (error != 0) {
                page.loading = false
                page.error = error
                return
            }
            files.append(items)
            var done = offset + items.length
            if (items.length > 0 && done < total) {
                page.ask(done, page.nextType)
                return
            }
            if (page.nextType == "dir") {
                page.nextType = "file"
                page.ask(0, "file")
                return
            }
            page.loading = false
            page.total = files.loaded
        }
        onActionDone: {
            if (ok && page.path != "" && page.parentOf(path) == page.path) page.reloadLater()
        }
        onUploadFinished: if (last && folder == page.path) page.reloadLater()
    }
    // the list is reloaded when the page is next shown (or now, if it is shown)
    property bool stale: false
    function reloadLater() {
        if (status == PageStatus.Active) load(); else stale = true
    }
    property string nextType: "dir"

    onStatusChanged: {
        if (status != PageStatus.Active) return
        if (stale || (loadedSort != "" && loadedSort != sortKey())) {
            stale = false
            load()
        } else if (next) {
            var n = next
            next = null
            nas.listFolder(path, n.offset, n.filetype, token)
        }
    }
    Component.onCompleted: load()

    QueryDialog {
        id: replaceDialog
        acceptButtonText: T.t("Replace")
        rejectButtonText: T.t("Skip")
        onAccepted: nas.upload(page.pending, page.path, true)
        onRejected: nas.upload(page.pending, page.path, false)
    }
    QueryDialog {
        id: deleteDialog
        property string target: ""
        acceptButtonText: T.t("Delete")
        rejectButtonText: T.t("Cancel")
        onAccepted: { nas.remove(target); appWindow.showBanner(T.t("Deleting…")) }
    }
    NameSheet {
        id: nameSheet
        property string target: ""      // "" = new folder, else the path to rename
        onDone: {
            if (target == "") nas.createFolder(page.path, name)
            else nas.rename(target, name)
        }
    }

    ChoiceList {
        id: sortList
        title: T.t("Sort")
        property variant keys: ["name", "name", "mtime", "mtime", "size", "size"]
        property variant descs: [false, true, true, false, true, false]
        labels: [T.t("Name A–Z"), T.t("Name Z–A"), T.t("Newest first"), T.t("Oldest first"), T.t("Largest first"), T.t("Smallest first")]
        onChosen: {
            appWindow.sortBy = keys[index]
            appWindow.sortDesc = descs[index]
            nas.setSetting("sortBy", appWindow.sortBy)
            nas.setSetting("sortDesc", "" + appWindow.sortDesc)
            page.load()
        }
        function current() {
            for (var i = 0; i < keys.length; ++i)
                if (keys[i] == appWindow.sortBy && descs[i] == appWindow.sortDesc) return i
            return 0
        }
    }

    Image { source: "background.png"; y: -36; smooth: false }
    Header {
        id: header
        text: page.path == "" ? T.t("Shared folders") : page.title
        subText: page.path == "" ? page.title
                 : (page.loading ? T.t("Loading… %1", files.loaded) : page.path)
    }

    PullSearch {
        id: search
        anchors { top: header.bottom; left: parent.left; right: parent.right }
        list: appWindow.gridView && page.path != "" ? grid : list
        onQueryChanged: files.setFilter(query)
    }

    // list view
    ListView {
        id: list
        visible: !(appWindow.gridView && page.path != "")
        anchors { top: search.bottom; left: parent.left; right: parent.right; bottom: downloadBar.top }
        clip: true
        model: files
        cacheBuffer: 400
        delegate: FileRow {
            onClicked: page.tap(index)
            onPressAndHold: page.itemMenu(model.path, model.size, model.name, model.isdir)
        }
    }
    ScrollDecorator { flickableItem: list }

    // grid view (good for photo folders)
    GridView {
        id: grid
        visible: appWindow.gridView && page.path != ""
        anchors { top: search.bottom; left: parent.left; right: parent.right; bottom: downloadBar.top; leftMargin: 3 }
        clip: true
        model: visible ? files : null
        cellWidth: 158
        cellHeight: 158
        cacheBuffer: 316
        delegate: FileTile {
            onClicked: page.tap(index)
            onPressAndHold: page.itemMenu(model.path, model.size, model.name, model.isdir)
        }
    }
    ScrollDecorator { flickableItem: grid }

    // empty, error, loading
    Column {
        anchors.centerIn: list
        width: parent.width - 64
        spacing: 16
        visible: !page.loading && files.count == 0
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font.family: "Nokia Pure Text Light"
            font.pixelSize: 32
            color: "#8C8C8C"
            text: page.error != 0 ? T.t("Could not load this folder.")
                  : (search.query != "" ? T.t("Nothing found")
                  : (page.path == "" ? T.t("No shared folders for this account.") : T.t("Empty folder")))
        }
        Button {
            visible: page.error != 0
            anchors.horizontalCenter: parent.horizontalCenter
            text: T.t("Try again")
            onClicked: page.load()
        }
    }
    BusyIndicator {
        anchors.centerIn: list
        running: page.loading && files.count == 0
        visible: page.loading && files.count == 0
        platformStyle: BusyIndicatorStyle { size: "large" }
    }

    DownloadBar { id: downloadBar; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }

    ContextMenu {
        id: menu
        property variant item
        MenuLayout {
            MenuItem { visible: !menu.item || !menu.item.isdir; text: T.t("Open"); onClicked: page.openFile(menu.item.path, menu.item.size, menu.item.name) }
            MenuItem { visible: !menu.item || !menu.item.isdir; text: T.t("Save to phone"); onClicked: appWindow.save(menu.item.path, menu.item.size) }
            MenuItem {
                text: T.t("Rename")
                onClicked: { nameSheet.target = menu.item.path; nameSheet.ask(T.t("Rename"), menu.item.name) }
            }
            MenuItem {
                text: T.t("Delete")
                onClicked: {
                    deleteDialog.target = menu.item.path
                    deleteDialog.titleText = menu.item.isdir ? T.t("Delete folder %1?", menu.item.name) : T.t("Delete %1?", menu.item.name)
                    deleteDialog.open()
                }
            }
        }
    }

    Menu {
        id: mainMenu
        MenuLayout {
            MenuItem {
                text: page.path == "" ? T.t("Search the whole NAS") : T.t("Search on NAS")
                onClicked: pageStack.push(Qt.resolvedUrl("SearchPage.qml"), { folder: page.path, folderTitle: page.title })
            }
            MenuItem {
                visible: page.path != ""
                text: T.t("Upload here")
                onClicked: {
                    if (nas.uploading) { appWindow.showBanner(T.t("Another upload is running.")); return }
                    pageStack.push(Qt.resolvedUrl("UploadPage.qml"), { target: page.path, targetTitle: page.title, targetPage: page })
                }
            }
            MenuItem {
                visible: page.path != ""
                text: T.t("New folder")
                onClicked: { nameSheet.target = ""; nameSheet.ask(T.t("New folder"), "") }
            }
            MenuItem { text: T.t("Sort"); onClicked: { sortList.selectedIndex = sortList.current(); sortList.open() } }
            MenuItem {
                text: appWindow.gridView ? T.t("Show as list") : T.t("Show as grid")
                onClicked: appWindow.gridView = !appWindow.gridView
            }
            MenuItem { text: T.t("Refresh"); onClicked: page.load() }
            MenuItem { text: T.t("About"); onClicked: pageStack.push(Qt.resolvedUrl("AboutPage.qml")) }
            MenuItem { text: T.t("Log out"); onClicked: { nas.logout(); appWindow.showLogin(0, "") } }
        }
    }

    tools: ToolBarLayout {
        ToolIcon {
            iconId: "toolbar-back"
            visible: appWindow.pageStack.depth > 1
            onClicked: { nas.dropThumbQueue(); pageStack.pop() }
        }
        ToolIcon {
            iconId: "toolbar-search"
            onClicked: search.toggle()
        }
        ToolIcon {
            iconId: "toolbar-view-menu"
            onClicked: (mainMenu.status == DialogStatus.Closed) ? mainMenu.open() : mainMenu.close()
        }
    }
}
