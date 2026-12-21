// One file or folder in the grid. Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import "i18n.js" as T

Item {
    id: tile
    width: 158
    height: 158
    signal clicked
    signal pressAndHold

    property string thumbUrl: T.hasThumb(model.isdir, model.ext) ? nas.thumb(model.path, model.mtime, "medium") : "-"

    Connections {
        target: nas
        onThumbReady: if (path == model.path && size == "medium") tile.thumbUrl = url
    }

    Rectangle {
        anchors { fill: parent; margins: 2 }
        color: "#1a1a1a"
        border.color: mouse.pressed ? appWindow.accent : "transparent"
        Image {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -12
            source: T.icon(model.isdir, model.ext)
            visible: thumb.status != Image.Ready
        }
        Image {
            id: thumb
            anchors { fill: parent; margins: 1 }
            fillMode: Image.PreserveAspectCrop
            clip: true
            smooth: true
            asynchronous: true
            source: tile.thumbUrl != "" && tile.thumbUrl != "-" ? tile.thumbUrl : ""
        }
        // name under the icon; pictures with a thumbnail need no name
        Rectangle {
            visible: thumb.status != Image.Ready
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 34
            color: "transparent"
            Text {
                anchors { fill: parent; leftMargin: 6; rightMargin: 6 }
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
                text: model.name
                elide: Text.ElideMiddle
                font.family: "Nokia Pure Text"
                font.pixelSize: 18
                color: "white"
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        onClicked: tile.clicked()
        onPressAndHold: tile.pressAndHold()
    }
}
