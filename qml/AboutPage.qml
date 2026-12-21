// About. Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import "i18n.js" as T

Page {
    orientationLock: PageOrientation.LockPortrait
    Image { source: "background.png"; y: -36; smooth: false }
    Header { id: header; text: T.t("About") }
    Column {
        anchors { top: header.bottom; topMargin: 32; left: parent.left; leftMargin: 24; right: parent.right; rightMargin: 24 }
        spacing: 16
        Image { anchors.horizontalCenter: parent.horizontalCenter; source: "meeds80.png" }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "MeeDS"
            font.family: "Nokia Pure Text Light"; font.pixelSize: 40; color: "white"
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: T.t("Version %1", nas.version)
            font.pixelSize: 22; color: "#8C8C8C"
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            text: T.t("Browse the files on your Synology NAS.")
            font.pixelSize: 24; color: "white"
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            text: T.t("Designed and written by Claude (Anthropic) together with smyhu for the Nokia N9.")
            font.pixelSize: 22; color: "white"
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "<a href=\"https://github.com/smyhu/meeds-n9\" style=\"color:#cfeca0\">github.com/smyhu/meeds-n9</a>"
            textFormat: Text.RichText
            font.pixelSize: 22
            onLinkActivated: Qt.openUrlExternally(link)
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            text: T.t("Downloaded files: %1", T.shortDir(nas.downloadDir + "/x"))
            font.pixelSize: 20; color: "#8C8C8C"
        }
        Text {
            width: parent.width; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            text: "MIT License · Copyright (c) 2026 smyhu\n" + T.t("Not affiliated with Synology Inc.")
            font.pixelSize: 18; color: "#8C8C8C"
        }
    }
    tools: ToolBarLayout {
        ToolIcon { iconId: "toolbar-back"; onClicked: pageStack.pop() }
    }
}
