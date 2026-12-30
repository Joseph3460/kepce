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
    readonly property string shownName: nameField.text || Backend.suggestedName(urlField.text)

    function openWith(url) {
        urlField.text = url;
        nameField.text = "";
        chosenFolder = "";
        errorMessage.text = "";
        open();
    }

    // Açılış bitmeden verilen odak, pencerenin son hatırladığı düğmeye geri kayıyor.
    onOpened: {
        urlField.forceActiveFocus();
        urlField.selectAll();
    }

    function submit(startNow) {
        errorMessage.text = isVideo ? Backend.addVideo(urlField.text, "", qualityBox.currentValue)
                                    : Backend.add(urlField.text, nameField.text, chosenFolder, startNow);
        if (!errorMessage.text) close();
    }

    title: "Link ekle"
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Sonra indir"
            visible: !dialog.isVideo
            icon.name: "clock"
            enabled: urlField.text.trim() !== ""
            tooltip: "Listeye duraklatılmış olarak ekler"
            onTriggered: dialog.submit(false)
        },
        Kirigami.Action {
            text: "İndir"
            icon.name: "download"
            enabled: urlField.text.trim() !== ""
            onTriggered: dialog.submit(true)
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
        Kirigami.FormLayout {
            Layout.fillWidth: true
            QQC2.TextField {
                id: urlField
                Kirigami.FormData.label: "Link:"
                Layout.fillWidth: true
                placeholderText: "https://…"
                inputMethodHints: Qt.ImhUrlCharactersOnly
                onTextEdited: errorMessage.text = ""
                onAccepted: dialog.submit(true)
            }
            QQC2.ComboBox {
                id: qualityBox
                Kirigami.FormData.label: "Kalite:"
                visible: dialog.isVideo
                textRole: "text"
                valueRole: "value"
                model: [
                    { value: "best", text: "En iyi kalite" },
                    { value: "1080", text: "1080p" },
                    { value: "720", text: "720p" },
                    { value: "audio", text: "Yalnızca ses (MP3)" }
                ]
            }
            QQC2.TextField {
                id: nameField
                visible: !dialog.isVideo
                Kirigami.FormData.label: "Dosya adı:"
                Layout.fillWidth: true
                placeholderText: Backend.suggestedName(urlField.text) || "Kendiliğinden seçilir"
                onAccepted: dialog.submit(true)
            }
            RowLayout {
                Kirigami.FormData.label: "Klasör:"
                visible: !dialog.isVideo
                Layout.fillWidth: true
                QQC2.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: dialog.chosenFolder || (dialog.shownName ? Backend.suggestedFolder(dialog.shownName) : Backend.downloadFolder)
                }
                QQC2.Button {
                    text: "Değiştir"
                    icon.name: "folder-open"
                    onClicked: folderDialog.open()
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
