import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property var downloadId
    property string extension  // ".mp4"; yanlışlıkla silinmesin diye ayrı durur

    function ask(id, fileName) {
        downloadId = id;
        const dot = fileName.lastIndexOf(".");
        extension = dot > 0 ? fileName.slice(dot) : "";
        nameField.text = dot > 0 ? fileName.slice(0, dot) : fileName;
        errorMessage.text = "";
        open();
    }

    // Açılış bitmeden verilen odak, pencerenin son hatırladığı düğmeye geri kayıyor.
    onOpened: {
        nameField.forceActiveFocus();
        nameField.selectAll();
    }

    function submit() {
        errorMessage.text = Backend.rename(downloadId, nameField.text);
        if (!errorMessage.text) close();
    }

    title: "Yeniden adlandır"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: "Adını değiştir"
        icon.name: "edit-rename"
        enabled: nameField.text.trim() !== ""
        onTriggered: dialog.submit()
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            QQC2.TextField {
                id: nameField
                Layout.fillWidth: true
                Accessible.name: "Yeni ad"
                onAccepted: dialog.submit()
            }
            QQC2.Label {
                text: dialog.extension
                textFormat: Text.PlainText
                opacity: 0.75
            }
        }
    }
}
