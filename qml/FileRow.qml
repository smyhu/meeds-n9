// One file or folder in the list. Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import "i18n.js" as T

Item {
    id: row
    width: ListView.view ? ListView.view.width : 480
    height: 88
    signal clicked
    signal pressAndHold
    property bool showFolder: false     // search results: where the file is

    property string thumbUrl: T.hasThumb(model.isdir, model.ext) ? nas.thumb(model.path, model.mtime, "small") : "-"

    Connections {
        target: nas
        onThumbReady: if (path == model.path && size == "small") row.thumbUrl = url
    }

    Rectangle { anchors.fill: parent; color: "#33ffffff"; visible: mouse.pressed }

    Item {
        id: iconBox
        width: 64; height: 64
        anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
        Image {
            anchors.centerIn: parent
            source: T.icon(model.isdir, model.ext)
            visible: thumb.status != Image.Ready
        }
        Image {
            id: thumb
            anchors.fill: parent
            fillMode: Image.PreserveAspectCrop
            clip: true
            smooth: true
            asynchronous: true
            source: row.thumbUrl != "" && row.thumbUrl != "-" ? row.thumbUrl : ""
        }
    }
    Column {
        anchors { left: iconBox.right; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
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
            visible: text != ""
            text: row.showFolder ? model.path.substring(0, model.path.lastIndexOf("/"))
                  : (model.isdir ? T.date(model.mtime) : T.size(model.size) + "   " + T.date(model.mtime))
            elide: row.showFolder ? Text.ElideMiddle : Text.ElideRight
            font.family: "Nokia Pure Text"
            font.pixelSize: 20
            color: "#8C8C8C"
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        onClicked: row.clicked()
        onPressAndHold: row.pressAndHold()
    }
}
