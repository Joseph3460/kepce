import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    onAboutToShow: {
        enabledBox.checked = Backend.windowEnabled;
        startPicker.set(Backend.windowStart);
        endPicker.set(Backend.windowEnd);
    }

    title: "İndirme saatleri"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: "Kaydet"
        icon.name: "document-save"
        onTriggered: {
            Backend.setWindow(enabledBox.checked, startPicker.time, endPicker.time);
            dialog.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        QQC2.CheckBox {
            id: enabledBox
            text: "Yalnızca bu saatler arasında indir"
        }
        RowLayout {
            enabled: enabledBox.checked
            spacing: Kirigami.Units.largeSpacing
            TimePicker { id: startPicker; label: "Başlangıç" }
            QQC2.Label { text: "ile" }
            TimePicker { id: endPicker; label: "Bitiş" }
            QQC2.Label { text: "arası" }
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            opacity: 0.75
            text: "Saat dışında inenler durur, saati gelince kaldığı yerden sürer. Elle başlattıkların her saatte iner. "
                + "O saatte bilgisayar açık, Kepçe çalışıyor olmalı."
        }
    }
}
