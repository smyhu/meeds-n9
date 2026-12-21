// Login: NAS address, account, optional 2-step verification code.
// Copyright (c) 2026 smyhu. MIT License.
import QtQuick 1.1
import com.nokia.meego 1.1
import "i18n.js" as T

Page {
    id: page
    objectName: "loginPage"
    orientationLock: PageOrientation.LockPortrait
    property int errorCode: 0
    property string errorText: ""
    property bool askCode: errorCode == 403 || errorCode == 404
    property bool working: false

    function doLogin() {
        nas.setSetting("host", hostField.text.replace(/^\s+|\s+$/g, ""))
        nas.setSetting("https", "" + httpsSwitch.checked)
        nas.setSetting("port", portField.text.replace(/\s/g, ""))
        nas.setSetting("user", userField.text.replace(/^\s+|\s+$/g, ""))
        nas.setSetting("remember", "" + rememberSwitch.checked)
        nas.setPassword(passField.text, rememberSwitch.checked)
        errorText = ""
        working = true
        hostField.platformCloseSoftwareInputPanel()
        nas.login(askCode ? codeField.text : "")
    }

    Connections {
        target: nas
        onLoginDone: {
            page.working = false
            if (ok) {
                appWindow.showShares()
                return
            }
            page.errorCode = code
            page.errorText = T.netText(message)
            if (code == 403 || code == 404) {
                codeField.text = ""
                codeField.forceActiveFocus()
            }
        }
        onCertificateQuestion: {
            page.working = false
            certDialog.titleText = changed ? T.t("The NAS certificate has changed") : T.t("Unknown certificate")
            certDialog.message = T.t("Trust this certificate only if this is your NAS. Fingerprint (SHA-1):") + "\n\n" + fingerprint.replace(/((?:[0-9A-F]{2}:){7})/g, "$1\n")
            certDialog.open()
        }
    }

    QueryDialog {
        id: certDialog
        acceptButtonText: T.t("Trust")
        rejectButtonText: T.t("Cancel")
        onAccepted: { nas.trustCertificate(); page.doLogin() }
    }

    Image { source: "background.png"; y: -36; smooth: false }
    Header { id: header; text: "MeeDS"; subText: T.t("Browse the files on your Synology NAS.") }

    Flickable {
        id: flick
        anchors { top: header.bottom; left: parent.left; right: parent.right; bottom: parent.bottom }
        contentHeight: col.height + 40
        clip: true
        Column {
            id: col
            x: 16
            width: parent.width - 32
            spacing: 8
            Item { width: 1; height: 8 }
            Text {
                visible: page.errorText != ""
                width: parent.width
                wrapMode: Text.WordWrap
                font.pixelSize: 22
                color: "#ff8a7a"
                text: page.errorText
            }
            Label { text: T.t("NAS address") }
            TextField {
                id: hostField
                width: parent.width
                text: nas.setting("host", "")
                placeholderText: T.t("e.g. 192.168.0.100")
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhUrlCharactersOnly
                Keys.onReturnPressed: userField.forceActiveFocus()
            }
            Item {
                width: parent.width
                height: 64
                Label {
                    anchors { left: parent.left; right: httpsSwitch.left; verticalCenter: parent.verticalCenter }
                    text: T.t("Secure connection (HTTPS)")
                    wrapMode: Text.WordWrap
                }
                Switch {
                    id: httpsSwitch
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    checked: nas.setting("https", "false") == "true"
                }
            }
            Label { text: T.t("Port") }
            TextField {
                id: portField
                width: parent.width
                text: nas.setting("port", "")
                placeholderText: T.t("default %1", httpsSwitch.checked ? "5001" : "5000")
                inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhNoPredictiveText
            }
            Label { text: T.t("User name") }
            TextField {
                id: userField
                width: parent.width
                text: nas.setting("user", "")
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                Keys.onReturnPressed: passField.forceActiveFocus()
            }
            Label { text: T.t("Password") }
            TextField {
                id: passField
                width: parent.width
                text: nas.password()
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                Keys.onReturnPressed: if (!page.askCode) page.doLogin(); else codeField.forceActiveFocus()
            }
            Item {
                width: parent.width
                height: 64
                Label {
                    anchors { left: parent.left; right: rememberSwitch.left; verticalCenter: parent.verticalCenter }
                    text: T.t("Remember password")
                }
                Switch {
                    id: rememberSwitch
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    checked: nas.setting("remember", "true") == "true"
                }
            }
            Label { text: T.t("Verification code"); visible: page.askCode }
            TextField {
                id: codeField
                visible: page.askCode
                width: parent.width
                inputMethodHints: Qt.ImhDigitsOnly | Qt.ImhNoPredictiveText
                Keys.onReturnPressed: page.doLogin()
            }
            Text {
                visible: page.askCode
                width: parent.width
                wrapMode: Text.WordWrap
                font.pixelSize: 20
                color: "#8C8C8C"
                text: T.t("After this code the NAS remembers this phone and does not ask again.")
            }
            Item { width: 1; height: 8 }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 300
                text: page.working ? T.t("Logging in…") : T.t("Log in")
                enabled: !page.working
                onClicked: page.doLogin()
            }
            BusyIndicator {
                anchors.horizontalCenter: parent.horizontalCenter
                running: page.working
                visible: page.working
                platformStyle: BusyIndicatorStyle { size: "medium" }
            }
            Item { width: 1; height: 8 }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                font.pixelSize: 20
                color: "#8C8C8C"
                text: T.t("Tip: create a separate DSM account for the phone with access only to the folders you need.")
                      + " " + T.t("Outside home, connect the VPN first.")
            }
        }
    }

    Component.onCompleted: if (errorText != "") errorText = T.netText(errorText)
}
