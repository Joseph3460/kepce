import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property var downloadId
    readonly property var checker: Backend.checker
    readonly property string comparison: {
        checker.sha256; // hesap bitince yeniden karşılaştır
        return checker.compare(expected.text);
    }
    readonly property bool broken: checker.verdict === "bad" || comparison === "different"

    function ask(id) {
        downloadId = id;
        expected.text = "";
        errorMessage.text = Backend.checkFile(id);
        open();
    }

    onClosed: checker.stop()

    title: "Dosyayı denetle"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close
    customFooterActions: Kirigami.Action {
        text: "Baştan indir"
        icon.name: "view-refresh"
        visible: dialog.broken
        onTriggered: {
            dialog.close();
            Backend.restart(dialog.downloadId);
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 26
            text: dialog.checker.fileName
            textFormat: Text.PlainText
            elide: Text.ElideMiddle
            font.weight: Font.DemiBold
        }
        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        QQC2.ProgressBar {
            Layout.fillWidth: true
            visible: dialog.checker.running
            value: dialog.checker.progress
            indeterminate: dialog.checker.progress >= 1
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: dialog.checker.verdict !== ""
            type: ({ ok: Kirigami.MessageType.Positive, bad: Kirigami.MessageType.Error, maybe: Kirigami.MessageType.Warning })[dialog.checker.verdict]
                  ?? Kirigami.MessageType.Information
            text: ({
                ok: "Dosya sağlam görünüyor.",
                bad: "Dosya bozuk.",
                maybe: "İçinde hatalı yerler var; oynarken takılabilir.",
                locked: "Arşiv şifreli olduğu için içi denetlenemedi.",
                unknown: "Bu dosya türü kendi içinden denetlenemiyor. Site bir denetim kodu veriyorsa aşağıya yapıştır."
            })[dialog.checker.verdict] ?? ""
        }
        QQC2.TextField {
            id: expected
            Layout.fillWidth: true
            placeholderText: "Sitenin verdiği denetim kodu (SHA-256, MD5…), varsa"
            Accessible.name: "Sitenin verdiği denetim kodu"
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            color: dialog.comparison === "match" ? Kirigami.Theme.positiveTextColor
                 : dialog.comparison === "different" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            text: dialog.comparison === "match" ? "✓ Kod aynı: dosya sitedekinin birebir aynısı."
                : dialog.comparison === "different" ? "✗ Kod farklı: dosya bozuk veya başka bir sürüm."
                : dialog.comparison === "invalid" ? "Bu bir denetim koduna benzemiyor."
                : expected.text.trim() && dialog.checker.running ? "Hesaplanıyor…" : ""
        }
    }
}
