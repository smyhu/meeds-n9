// MeeDS for Nokia N9 - application window.
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import com.nokia.extras 1.1
import "i18n.js" as T

PageStackWindow {
    id: appWindow
    showStatusBar: true

    property color accent: "#cfeca0"
    property color tintBorder: "#5f7f45"
    property string sortBy: nas.setting("sortBy", "name")
    property bool sortDesc: nas.setting("sortDesc", "false") == "true"
    property bool gridView: nas.setting("grid", "false") == "true"
    onGridViewChanged: nas.setSetting("grid", "" + gridView)

    property int uploadedOk: 0
    property variant uploadErrors: []
    function showBanner(text) { banner.text = text; banner.show() }

    function configured() {
        return nas.setting("host", "") != "" && nas.setting("user", "") != "" && nas.password() != ""
    }

    // the list of shared folders, after a successful login
    function showShares() {
        pageStack.clear()
        pageStack.push(Qt.resolvedUrl("FolderPage.qml"), { path: "", title: nas.setting("host", "NAS") })
    }
    function showLogin(code, message) {
        pageStack.clear()
        pageStack.push(Qt.resolvedUrl("LoginPage.qml"), { errorCode: code, errorText: message })
    }

    // downloads: one at a time, shown at the bottom of every folder page
    property string pendingOpen: ""
    function fetch(path, size, openAfter) {
        if (nas.downloading) {
            showBanner(T.t("Wait until the current download ends."))
            return
        }
        nas.download(path, size, openAfter)
    }
    // open a NAS file: the copy on the phone if there is one, else download first
    function openFile(path, size, name) {
        var local = nas.localCopy(path, size)
        if (local != "") {
            openLocal(local)
            return
        }
        if (size > 50 * 1024 * 1024) {
            bigDialog.path = path
            bigDialog.size = size
            bigDialog.titleText = T.t("Download %1?", name)
            var free = nas.freeSpace()
            bigDialog.message = T.t("The file is %1. Free on the phone: %2.", T.size(size), free >= 0 ? T.size(free) : "?")
            bigDialog.open()
            return
        }
        fetch(path, size, true)
    }
    function save(path, size) {
        var local = nas.localCopy(path, size)
        if (local != "") showBanner(T.t("Saved: %1", T.shortDir(local)))
        else fetch(path, size, false)
    }
    QueryDialog {
        id: bigDialog
        property string path: ""
        property double size: 0
        acceptButtonText: T.t("Download")
        rejectButtonText: T.t("Cancel")
        onAccepted: appWindow.fetch(path, size, true)
    }
    function openLocal(file) {
        if (!nas.openFile(file))
            showBanner(T.t("Saved in %1. No app on the phone opens this kind of file.", T.shortDir(file)))
    }
    Connections {
        target: nas
        onDownloadFinished: {
            if (!ok) {
                if (error != "cancelled") appWindow.showBanner(T.netText(error))
                return
            }
            if (openAfter)
                appWindow.openLocal(localPath)
            else
                appWindow.showBanner(T.t("Saved: %1", T.shortDir(localPath)))
        }
        onLoginDone: {
            if (!ok) {
                // a login started by the app itself (start, session ended) failed
                if (pageStack.currentPage && pageStack.currentPage.objectName != "loginPage")
                    appWindow.showLogin(code, message)
            }
        }
        onUploadFinished: {
            if (ok) appWindow.uploadedOk++
            else if (error != "cancelled" && error != "skipped") { var e = appWindow.uploadErrors; e.push(name); appWindow.uploadErrors = e }
            if (!last) return
            var bad = appWindow.uploadErrors
            if (bad.length == 1 && appWindow.uploadedOk == 0 && error != "" && error != "cancelled" && error != "skipped")
                appWindow.showBanner(T.netText(error))
            else if (bad.length > 0)
                appWindow.showBanner(T.t("Not uploaded: %1", bad.join(", ")))
            else if (appWindow.uploadedOk == 1)
                appWindow.showBanner(T.t("Uploaded: %1", name))
            else if (appWindow.uploadedOk > 1)
                appWindow.showBanner(T.t("Uploaded %1 files", appWindow.uploadedOk))
            appWindow.uploadedOk = 0
            appWindow.uploadErrors = []
        }
        onActionDone: {
            if (!ok) appWindow.showBanner(T.netText(error))
            else if (kind == "delete") appWindow.showBanner(T.t("Deleted: %1", path.substring(path.lastIndexOf("/") + 1)))
        }
        onNetworkError: appWindow.showBanner(T.netText(message))
    }

    InfoBanner { id: banner; y: 36 + 8; z: 200 }

    Component.onCompleted: {
        theme.inverted = true
        if (configured())
            showShares()
        else
            showLogin(0, "")
    }
}
