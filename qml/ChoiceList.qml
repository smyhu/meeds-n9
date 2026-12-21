// Simple full-screen choice list (replaces SelectionDialog, which showed an empty list on the phone).
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1

Rectangle {
    id: box
    anchors.fill: parent
    color: "#f5000000"
    visible: false
    z: 100
    property string title: ""
    property variant labels: []
    property int selectedIndex: 0
    signal chosen(int index)

    function open() { visible = true }
    function close() { visible = false }

    MouseArea { anchors.fill: parent; onClicked: box.close() }   // tap outside = cancel

    Column {
        anchors.centerIn: parent
        width: parent.width - 48
        Text {
            width: parent.width
            text: box.title
            wrapMode: Text.WordWrap
            font.family: "Nokia Pure Text Light"
            font.pixelSize: 32
            color: "white"
        }
        Item { width: 1; height: 16 }
        Repeater {
            model: box.labels
            Rectangle {
                width: parent.width
                height: 76
                radius: 8
                color: area.pressed ? "#5f7f45" : (index == box.selectedIndex ? "#2a3a1c" : "transparent")
                border.color: index == box.selectedIndex ? "#5f7f45" : "transparent"
                Text {
                    anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                    text: modelData
                    font.family: "Nokia Pure Text"
                    font.pixelSize: 28
                    color: index == box.selectedIndex ? "#cfeca0" : "white"
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    onClicked: { box.selectedIndex = index; box.close(); box.chosen(index) }
                }
            }
        }
    }
}
