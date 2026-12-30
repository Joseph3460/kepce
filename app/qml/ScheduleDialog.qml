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
        errorMessage.text = "";
        picker.set("23:00");
        open();
    }

    title: "Saatini seç"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: "Zamanla"
        icon.name: "clock"
        onTriggered: {
            errorMessage.text = Backend.schedule(dialog.downloadId, picker.time);
            if (!errorMessage.text) dialog.close();
        }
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
            text: dialog.name
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.weight: Font.DemiBold
        }
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            TimePicker { id: picker }
            QQC2.Label {
                Layout.fillWidth: true
                opacity: 0.75
                text: Backend.nextTimeText(picker.time)
            }
        }
    }
}
