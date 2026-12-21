// The running download or upload, at the bottom of the page. Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import "i18n.js" as T

Rectangle {
    id: bar
    property bool up: nas.uploading
    property bool active: nas.downloading || nas.uploading
    property double done: up ? nas.uploadDone : nas.downloadDone
    property double total: up ? nas.uploadTotal : nas.downloadTotal
    height: active ? 96 : 0
    visible: active
    color: "#e0101010"
    Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: appWindow.tintBorder }
    Column {
        anchors { left: parent.left; leftMargin: 16; right: cancel.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
        spacing: 6
        Text {
            width: parent.width
            text: bar.up ? nas.uploadName : nas.downloadName
            elide: Text.ElideMiddle
            font.family: "Nokia Pure Text"
            font.pixelSize: 22
            color: "white"
        }
        ProgressBar {
            width: parent.width
            minimumValue: 0
            maximumValue: bar.total > 0 ? bar.total : 1
            value: bar.done
            indeterminate: bar.total <= 0
        }
        Text {
            text: (bar.up ? T.t("Uploading") : T.t("Downloading")) + "   " + T.size(bar.done)
                  + (bar.total > 0 ? " / " + T.size(bar.total) : "")
                  + (bar.up && nas.uploadLeft > 0 ? "   " + T.t("%1 more", nas.uploadLeft) : "")
            font.family: "Nokia Pure Text"
            font.pixelSize: 18
            color: "#8C8C8C"
        }
    }
    Button {
        id: cancel
        anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
        width: 150
        text: T.t("Cancel")
        onClicked: bar.up ? nas.cancelUpload() : nas.cancelDownload()
    }
}
