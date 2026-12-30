import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property var downloadId
    property string name

    function ask(id, fileName) {
        downloadId = id;
        name = fileName;
        urlField.text = Backend.clipboardUrl();
        errorMessage.text = "";
        open();
    }

    // Açılış bitmeden verilen odak, pencerenin son hatırladığı düğmeye geri kayıyor.
    onOpened: {
        urlField.forceActiveFocus();
        urlField.selectAll();
    }

    function submit() {
        errorMessage.text = Backend.refreshUrl(downloadId, urlField.text);
        if (!errorMessage.text) close();
    }

    title: "Linki yenile"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: "Yenile ve sürdür"
        icon.name: "view-refresh"
        enabled: urlField.text.trim() !== ""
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
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: "“" + dialog.name + "” için indirme sayfasına git, yeni linki kopyala ve buraya yapıştır. İnen kısım korunur."
        }
        QQC2.TextField {
            id: urlField
            Layout.fillWidth: true
            placeholderText: "https://…"
            Accessible.name: "Yeni link"
            onAccepted: dialog.submit()
        }
    }
}
