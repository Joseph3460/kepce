import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property var downloadId
    property string name
    property bool finished

    function ask(id, fileName, status) {
        downloadId = id;
        name = fileName;
        finished = status === "done";
        trashBox.checked = false;
        open();
    }

    title: finished ? "Listeden kaldır" : "İndirmeyi iptal et"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Vazgeç"
            icon.name: "dialog-cancel"
            onTriggered: dialog.close()
        },
        Kirigami.Action {
            text: dialog.finished ? "Kaldır" : "İptal et ve sil"
            icon.name: dialog.finished ? "list-remove" : "edit-delete"
            onTriggered: {
                Backend.remove(dialog.downloadId, trashBox.checked);
                dialog.close();
            }
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: dialog.finished ? "“" + dialog.name + "” listeden kaldırılacak."
                                  : "“" + dialog.name + "” iptal edilecek ve inen kısmı silinecek."
        }
        QQC2.CheckBox {
            id: trashBox
            visible: dialog.finished
            text: "Dosyayı da çöp kutusuna taşı"
        }
    }
}
