// Pick files on the phone (MyDocs) to send to a NAS folder. Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import MeeDS 1.0
import "i18n.js" as T

Page {
    id: page
    orientationLock: PageOrientation.LockPortrait
    property string target: ""          // NAS folder
    property string targetTitle: ""
    property variant targetPage: null   // FolderPage that asked (knows the names already there)
    property string dir: nas.localRoot
    property variant chosen: ({})       // path -> size
    property int chosenCount: 0
    property double chosenSize: 0

    function show(d) {
        dir = d
        files.clear()
        files.append(nas.localList(d))
        list.positionViewAtBeginning()
    }
    function up() {
        if (dir == nas.localRoot) { pageStack.pop(); return }
        show(dir.substring(0, dir.lastIndexOf("/")))
    }
    function toggle(path, size) {
        var c = chosen
        if (c[path] !== undefined) { delete c[path]; chosenCount--; chosenSize -= size }
        else { c[path] = size; chosenCount++; chosenSize += size }
        chosen = c
    }
    function send() {
        var l = []
        for (var p in chosen) l.push(p)
        if (l.length == 0) return
        targetPage.startUpload(l)
        pageStack.pop()
    }

    FileModel { id: files }
    Component.onCompleted: show(dir)

    Image { source: "background.png"; y: -36; smooth: false }
    Header {
        id: header
        text: T.t("Upload to %1", page.targetTitle)
        subText: (page.dir == nas.localRoot ? T.t("Phone") : page.dir.substring(nas.localRoot.length + 1))
                 + (page.chosenCount > 0 ? "   (" + T.size(page.chosenSize) + ")" : "")
    }

    ListView {
        id: list
        anchors { top: header.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        clip: true
        model: files
        cacheBuffer: 400
        delegate: Item {
            id: row
            width: list.width
            height: 88
            property bool on: page.chosen[model.path] !== undefined
            property string thumbUrl: model.isdir || !T.viewable(model.ext) ? "" : nas.localThumb(model.path)
            Rectangle { anchors.fill: parent; color: "#33ffffff"; visible: mouse.pressed }
            Rectangle { anchors.fill: parent; color: "#335f7f45"; visible: row.on }
            Item {
                id: iconBox
                width: 64; height: 64
                anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
                Image { anchors.centerIn: parent; source: T.icon(model.isdir, model.ext); visible: thumb.status != Image.Ready }
                Image {
                    id: thumb
                    anchors.fill: parent
                    fillMode: Image.PreserveAspectCrop
                    clip: true
                    asynchronous: true
                    source: row.thumbUrl
                }
            }
            Column {
                anchors { left: iconBox.right; leftMargin: 16; right: check.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                Text {
                    width: parent.width
                    text: model.name
                    elide: Text.ElideMiddle
                    font.family: "Nokia Pure Text"
                    font.pixelSize: 26
                    font.bold: true
                    color: "white"
                }
                Text {
                    width: parent.width
                    text: model.isdir ? T.date(model.mtime) : T.size(model.size) + "   " + T.date(model.mtime)
                    font.family: "Nokia Pure Text"
                    font.pixelSize: 20
                    color: "#8C8C8C"
                }
            }
            CheckBox {
                id: check
                visible: !model.isdir
                checked: row.on
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                onClicked: page.toggle(model.path, model.size)
            }
            MouseArea {
                id: mouse
                anchors { fill: parent; rightMargin: model.isdir ? 0 : 80 }
                onClicked: model.isdir ? page.show(model.path) : page.toggle(model.path, model.size)
            }
        }
    }
    ScrollDecorator { flickableItem: list }

    Text {
        anchors.centerIn: list
        visible: files.count == 0
        text: T.t("Empty folder")
        font.family: "Nokia Pure Text Light"
        font.pixelSize: 32
        color: "#8C8C8C"
    }

    tools: ToolBarLayout {
        ToolIcon { iconId: "toolbar-back"; onClicked: page.up() }
        ToolButton {
            enabled: page.chosenCount > 0
            text: page.chosenCount > 0 ? T.t("Upload (%1)", page.chosenCount) : T.t("Upload")
            onClicked: page.send()
        }
        ToolIcon { iconId: "toolbar-close"; onClicked: pageStack.pop() }
    }
}
