import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property string chosenFolder: ""
    readonly property bool isVideo: Backend.isVideoPage(urlField.text)
    readonly property bool isPlaylist: Backend.isPlaylist(urlField.text)
    readonly property bool onlyPlaylist: Backend.isOnlyPlaylist(urlField.text)
    readonly property bool wholeList: isPlaylist && (onlyPlaylist || listBox.checked)
    property var previous: ({})  // daha önce indiyse bilgisi; bir kez uyarılır
    signal playlistRequested(string url, string quality, string when)
    readonly property string shownName: nameField.text || Backend.suggestedName(urlField.text)

    function openWith(url) {
        urlField.text = url;
        nameField.text = "";
        chosenFolder = "";
        errorMessage.text = "";
        previous = {};
        ruleBox.checked = false;
        listBox.checked = false;
        clipBox.checked = false;
        clipFrom.text = clipTo.text = "";
        whenBox.currentIndex = 0;
        timePicker.set("23:00");
        open();
    }

    // Açılış bitmeden verilen odak, pencerenin son hatırladığı düğmeye geri kayıyor.
    onOpened: {
        urlField.forceActiveFocus();
        urlField.selectAll();
    }

    function submit() {
        const when = whenBox.currentValue === "at" ? timePicker.time : whenBox.currentValue;
        if (wholeList) {
            playlistRequested(urlField.text, qualityBox.currentValue, when);
            return close();
        }
        if (isVideo && clipBox.visible && clipBox.checked && !clipFrom.text.trim() && !clipTo.text.trim()) {
            errorMessage.text = "Bölümün başını veya sonunu yaz.";
            return;
        }
        const from = clipBox.visible && clipBox.checked ? clipFrom.text : "";
        const to = clipBox.visible && clipBox.checked ? clipTo.text : "";
        if (!previous.name) {
            previous = Backend.previousDownload(urlField.text, isVideo ? qualityBox.currentValue : "", from, to);
            if (previous.name) return;
        }
        if (ruleBox.visible && ruleBox.checked) Backend.setFolderRule(Backend.siteOf(urlField.text), chosenFolder);
        errorMessage.text = isVideo ? Backend.addVideo(urlField.text, "", qualityBox.currentValue, when,
                                                       from, to)
                                    : Backend.add(urlField.text, nameField.text, chosenFolder, when);
        if (!errorMessage.text) close();
    }

    title: "Link ekle"
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: dialog.previous.name ? "Yine de indir" : dialog.wholeList ? "Videoları göster" : whenBox.currentValue === "now" ? "İndir" : whenBox.currentValue === "later" ? "Listeye ekle" : "Zamanla"
            icon.name: whenBox.currentValue === "now" ? "download" : whenBox.currentValue === "later" ? "list-add" : "clock"
            enabled: urlField.text.trim() !== ""
            onTriggered: dialog.submit()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            visible: !!dialog.previous.name
            text: dialog.previous.name ? "Bunu " + dialog.previous.date + " günü indirmiştin: " + dialog.previous.name
                                         + (dialog.previous.exists ? "" : " (dosya artık yerinde değil)") : ""
            actions: Kirigami.Action {
                text: "Dosyayı aç"
                icon.name: "document-open"
                visible: dialog.previous.exists === true
                onTriggered: {
                    applicationWindow().tell(Backend.openPrevious(urlField.text, dialog.isVideo ? qualityBox.currentValue : "",
                                                                  clipBox.checked ? clipFrom.text : "", clipBox.checked ? clipTo.text : ""));
                    dialog.close();
                }
            }
        }
        Kirigami.FormLayout {
            Layout.fillWidth: true
            QQC2.TextField {
                id: urlField
                Kirigami.FormData.label: "Link:"
                Layout.fillWidth: true
                placeholderText: "https://…"
                inputMethodHints: Qt.ImhUrlCharactersOnly
                onTextEdited: errorMessage.text = ""
                onTextChanged: dialog.previous = {}
                onAccepted: dialog.submit()
            }
            QQC2.ComboBox {
                id: qualityBox
                onActivated: dialog.previous = {}
                Kirigami.FormData.label: "Kalite:"
                visible: dialog.isVideo
                textRole: "text"
                valueRole: "value"
                model: [
                    { value: "best", text: "En iyi kalite" },
                    { value: "1080", text: "1080p" },
                    { value: "720", text: "720p" },
                    { value: "audio", text: "Yalnızca ses (MP3)" },
                    { value: "subs", text: "Yalnızca altyazı" }
                ]
            }
            QQC2.CheckBox {
                id: listBox
                visible: dialog.isPlaylist && !dialog.onlyPlaylist
                text: "Oynatma listesinin tamamını indir"
            }
            QQC2.CheckBox {
                id: clipBox
                visible: dialog.isVideo && !dialog.wholeList && qualityBox.currentValue !== "subs"
                text: "Yalnızca bir bölümünü indir"
                onToggled: if (checked) clipFrom.forceActiveFocus()
            }
            RowLayout {
                Kirigami.FormData.label: "Bölüm:"
                visible: clipBox.visible && clipBox.checked
                QQC2.TextField {
                    id: clipFrom
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                    placeholderText: "Baştan"
                    Accessible.name: "Bölümün başı"
                    onAccepted: dialog.submit()
                }
                QQC2.Label { text: "–" }
                QQC2.TextField {
                    id: clipTo
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                    placeholderText: "Sonuna kadar"
                    Accessible.name: "Bölümün sonu"
                    onAccepted: dialog.submit()
                }
                QQC2.Label {
                    opacity: 0.75
                    text: "Örnek: 12:30"
                }
            }
            QQC2.TextField {
                id: nameField
                visible: !dialog.isVideo
                Kirigami.FormData.label: "Dosya adı:"
                Layout.fillWidth: true
                placeholderText: Backend.suggestedName(urlField.text) || "Kendiliğinden seçilir"
                onAccepted: dialog.submit()
            }
            RowLayout {
                Kirigami.FormData.label: "Klasör:"
                visible: !dialog.isVideo
                Layout.fillWidth: true
                QQC2.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: dialog.chosenFolder || (dialog.shownName ? Backend.suggestedFolder(dialog.shownName, urlField.text) : Backend.downloadFolder)
                }
                QQC2.Button {
                    text: "Değiştir"
                    icon.name: "folder-open"
                    onClicked: folderDialog.open()
                }
            }
            QQC2.CheckBox {
                id: ruleBox
                visible: !dialog.isVideo && dialog.chosenFolder !== "" && Backend.siteOf(urlField.text) !== ""
                text: Backend.siteOf(urlField.text) + " sitesinden gelenleri hep buraya indir"
            }
            QQC2.ComboBox {
                id: whenBox
                Kirigami.FormData.label: "Ne zaman:"
                Layout.fillWidth: true
                textRole: "text"
                valueRole: "value"
                model: [{ value: "now", text: "Hemen" }, { value: "at", text: "Seçtiğim saatte" }]
                    .concat(Backend.windowEnabled ? [{ value: "window", text: "İndirme saatlerinde (" + Backend.windowText + ")" }] : [])
                    .concat([{ value: "later", text: "Ben başlatınca" }])
            }
            RowLayout {
                Kirigami.FormData.label: "Saat:"
                visible: whenBox.currentValue === "at"
                spacing: Kirigami.Units.largeSpacing
                TimePicker { id: timePicker }
                QQC2.Label {
                    opacity: 0.75
                    text: Backend.nextTimeText(timePicker.time)
                }
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: "İndirme klasörünü seç"
        onAccepted: dialog.chosenFolder = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
    }
}
