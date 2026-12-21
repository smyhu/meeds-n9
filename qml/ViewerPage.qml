// Pictures of a folder, one at a time: swipe for the next one, pinch or double tap to zoom.
// Shows the NAS's large thumbnail; "Open" and "Save" fetch the original file.
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import "i18n.js" as T

Page {
    id: page
    property variant pictures: []
    property int startIndex: 0
    property bool chrome: true
    onChromeChanged: appWindow.showToolBar = chrome
    onStatusChanged: if (status == PageStatus.Deactivating) appWindow.showToolBar = true

    Rectangle { anchors.fill: parent; color: "black" }

    function current() { return pictures[view.currentIndex] }
    function prefetch(i) {
        if (i >= 0 && i < pictures.length)
            nas.thumb(pictures[i].path, pictures[i].mtime, "large")
    }

    ListView {
        id: view
        anchors.fill: parent
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 0
        model: page.pictures.length
        interactive: currentItem ? !currentItem.zoomed : true
        onCurrentIndexChanged: { page.prefetch(currentIndex + 1); page.prefetch(currentIndex - 1) }
        Component.onCompleted: positionViewAtIndex(page.startIndex, ListView.Beginning)
        delegate: Item {
            id: slide
            width: view.width
            height: view.height
            property variant pic: page.pictures[index]
            property bool zoomed: flick.contentWidth > flick.width + 1
            property string small: nas.thumb(pic.path, pic.mtime, "small")
            property string large: nas.thumb(pic.path, pic.mtime, "large")
            Connections {
                target: nas
                onThumbReady: {
                    if (path != slide.pic.path) return
                    if (size == "large") slide.large = url
                    else if (size == "small") slide.small = url
                }
            }
            Flickable {
                id: flick
                anchors.fill: parent
                contentWidth: width
                contentHeight: height
                clip: true
                function fit() { contentWidth = width; contentHeight = height; contentX = 0; contentY = 0 }
                PinchArea {
                    width: Math.max(flick.contentWidth, flick.width)
                    height: Math.max(flick.contentHeight, flick.height)
                    property real startW
                    property real startH
                    onPinchStarted: { startW = flick.contentWidth; startH = flick.contentHeight }
                    onPinchUpdated: {
                        flick.contentX += pinch.previousCenter.x - pinch.center.x
                        flick.contentY += pinch.previousCenter.y - pinch.center.y
                        var s = Math.max(1, Math.min(4, startW * pinch.scale / flick.width))
                        flick.resizeContent(flick.width * s, flick.height * s, pinch.center)
                    }
                    onPinchFinished: flick.returnToBounds()
                    Image {
                        id: placeholder
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        visible: big.status != Image.Ready
                        source: slide.small != "" && slide.small != "-" ? slide.small : ""
                    }
                    Image {
                        id: big
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        smooth: !flick.moving
                        asynchronous: true
                        sourceSize.width: 1024
                        source: slide.large != "" && slide.large != "-" ? slide.large : ""
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.chrome = !page.chrome
                        onDoubleClicked: {
                            if (slide.zoomed) flick.fit()
                            else flick.resizeContent(flick.width * 2.5, flick.height * 2.5, Qt.point(mouse.x, mouse.y))
                        }
                    }
                }
            }
            BusyIndicator {
                anchors.centerIn: parent
                running: visible
                visible: big.status != Image.Ready && slide.large != "-"
                platformStyle: BusyIndicatorStyle { size: "large" }
            }
            Text {
                anchors.centerIn: parent
                visible: slide.large == "-" && placeholder.status != Image.Ready
                width: parent.width - 64
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                text: slide.pic.name
                font.pixelSize: 26
                color: "#8C8C8C"
            }
        }
    }

    // name and position over the picture
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: 72
        color: "#a0000000"
        visible: page.chrome
        Column {
            anchors { left: parent.left; leftMargin: 16; right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            Text {
                width: parent.width
                text: page.pictures.length ? page.current().name : ""
                elide: Text.ElideMiddle
                font.family: "Nokia Pure Text"; font.pixelSize: 24; color: "white"
            }
            Text {
                text: page.pictures.length ? (view.currentIndex + 1) + " / " + page.pictures.length + "   "
                      + T.size(page.current().size) + "   " + T.date(page.current().mtime) : ""
                font.family: "Nokia Pure Text"; font.pixelSize: 18; color: "#8C8C8C"
            }
        }
    }

    DownloadBar { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }

    tools: ToolBarLayout {
        ToolIcon { iconId: "toolbar-back"; onClicked: { nas.dropThumbQueue(); pageStack.pop() } }
        ToolButton {
            text: T.t("Save to phone")
            onClicked: {
                var p = page.current()
                var local = nas.localCopy(p.path, p.size)
                if (local != "") appWindow.showBanner(T.t("Saved: %1", T.shortDir(local)))
                else appWindow.fetch(p.path, p.size, false)
            }
        }
        ToolButton {
            text: T.t("Open")
            onClicked: {
                var p = page.current()
                var local = nas.localCopy(p.path, p.size)
                if (local != "") appWindow.openLocal(local)
                else appWindow.fetch(p.path, p.size, true)
            }
        }
    }
}
