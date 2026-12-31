import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    property int monthsAgo: 0
    property var summary: ({})

    function show(ago) {
        monthsAgo = ago;
        summary = Backend.monthSummary(ago);
    }

    onAboutToShow: show(0)

    title: "Aylık özet"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close
    customFooterActions: Kirigami.Action {
        text: "Geçmişi temizle"
        icon.name: "edit-clear-history"
        enabled: (dialog.summary.count || 0) > 0 || dialog.summary.hasOlder === true
        tooltip: "Yalnızca kayıtları siler, dosyalara dokunmaz"
        onTriggered: {
            Backend.clearHistory();
            dialog.show(0);
        }
    }

    component Rows: ColumnLayout {
        id: rows
        property string heading
        property var model: []
        visible: model.length > 0
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { level: 4; text: rows.heading }
        Repeater {
            model: rows.model
            ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        opacity: 0.75
                        text: modelData.count + " dosya · " + modelData.sizeText
                        font.features: { "tnum": 1 }
                    }
                }
                ProgressLine {
                    Layout.fillWidth: true
                    value: modelData.share
                }
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        RowLayout {
            Layout.fillWidth: true
            QQC2.ToolButton {
                icon.name: "go-previous"
                display: QQC2.AbstractButton.IconOnly
                text: "Önceki ay"
                enabled: dialog.summary.hasOlder === true
                onClicked: dialog.show(dialog.monthsAgo + 1)
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 2
                horizontalAlignment: Text.AlignHCenter
                text: dialog.summary.title || ""
            }
            QQC2.ToolButton {
                icon.name: "go-next"
                display: QQC2.AbstractButton.IconOnly
                text: "Sonraki ay"
                enabled: dialog.monthsAgo > 0
                onClicked: dialog.show(dialog.monthsAgo - 1)
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: dialog.summary.count > 0 ? dialog.summary.count + " dosya, toplam " + dialog.summary.sizeText : "Bu ay biten indirme yok."
        }
        Rows { heading: "Türler"; model: dialog.summary.categories || [] }
        Rows { heading: "En çok indirdiğin siteler"; model: dialog.summary.sites || [] }
    }
}
