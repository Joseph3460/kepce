import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    readonly property var reader: Backend.playlist
    property string quality
    property string when
    property var chosen: ({})  // sıra -> false: seçilmeyenler
    readonly property int count: reader.entries.filter((e, i) => chosen[i] !== false).length

    function openWith(url, quality, when) {
        dialog.quality = quality;
        dialog.when = when;
        chosen = {};
        errorMessage.text = "";
        Backend.readPlaylist(url);
        open();
    }

    function choose(index, on) {
        const next = Object.assign({}, chosen);
        next[index] = on;
        chosen = next;
    }

    function durationText(s) {
        const two = n => String(n).padStart(2, "0");
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
        return s <= 0 ? "" : h ? h + ":" + two(m) + ":" + two(s % 60) : m + ":" + two(s % 60);
    }

    onClosed: reader.cancel()

    title: reader.title || "Oynatma listesi"
    preferredWidth: Kirigami.Units.gridUnit * 32
    preferredHeight: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: dialog.count + " videoyu indir"
        icon.name: "download"
        enabled: dialog.count > 0
        onTriggered: {
            errorMessage.text = Backend.addPlaylist(dialog.reader.entries.map((e, i) => dialog.chosen[i] !== false), dialog.quality, dialog.when);
            if (!errorMessage.text) dialog.close();
        }
    }

    ColumnLayout {
        spacing: 0

        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        Kirigami.LoadingPlaceholder {
            Layout.alignment: Qt.AlignCenter
            Layout.margins: Kirigami.Units.gridUnit * 2
            visible: dialog.reader.loading
            text: "Liste okunuyor…"
        }
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit * 2
            visible: dialog.reader.error !== ""
            icon.name: "dialog-warning-symbolic"
            text: dialog.reader.error
        }
        QQC2.CheckBox {
            Layout.margins: Kirigami.Units.largeSpacing
            visible: dialog.reader.entries.length > 0
            text: "Hepsini seç" + (dialog.reader.truncated ? " (ilk " + dialog.reader.entries.length + " video gösteriliyor)" : "")
            tristate: checkState === Qt.PartiallyChecked
            checkState: dialog.count === 0 ? Qt.Unchecked : dialog.count === dialog.reader.entries.length ? Qt.Checked : Qt.PartiallyChecked
            nextCheckState: () => {
                const all = dialog.count < dialog.reader.entries.length;
                const next = {};
                if (!all) dialog.reader.entries.forEach((e, i) => next[i] = false);
                dialog.chosen = next;
                return all ? Qt.Checked : Qt.Unchecked;
            }
        }
        Repeater {
            model: dialog.reader.entries
            QQC2.CheckDelegate {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                checked: dialog.chosen[index] !== false
                onToggled: dialog.choose(index, checked)
                Accessible.name: modelData.title
                contentItem: RowLayout {
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: (row.index + 1) + ". " + row.modelData.title
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        opacity: 0.75
                        text: dialog.durationText(row.modelData.duration)
                    }
                }
            }
        }
    }
}
