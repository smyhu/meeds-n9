// Asks for a name (new folder, rename). Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import "i18n.js" as T

Sheet {
    id: sheet
    property string titleText: ""
    property string name: ""
    signal done(string name)

    acceptButtonText: T.t("OK")
    rejectButtonText: T.t("Cancel")

    function ask(title, start) {
        titleText = title
        field.text = start
        open()
    }
    onStatusChanged: {
        if (status == DialogStatus.Open) {
            field.forceActiveFocus()
            // select the name without the extension, like a desktop file manager
            var dot = field.text.lastIndexOf(".")
            field.select(0, dot > 0 ? dot : field.text.length)
        }
    }
    onAccepted: {
        var n = field.text.replace(/^\s+|\s+$/g, "")
        if (n != "") done(n)
    }

    content: Item {
        anchors.fill: parent
        Image { source: "background.png"; y: -36 - 72; smooth: false }
        Column {
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
            spacing: 16
            Text {
                text: sheet.titleText
                font.family: "Nokia Pure Text"
                font.pixelSize: 26
                color: appWindow.accent
            }
            TextField {
                id: field
                width: parent.width
                inputMethodHints: Qt.ImhNoPredictiveText
                Keys.onReturnPressed: { field.platformCloseSoftwareInputPanel(); sheet.accept() }
            }
        }
    }
}
