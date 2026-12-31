import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    title: "Siteye göre klasör"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 28
            wrapMode: Text.Wrap
            opacity: 0.75
            text: "Bu sitelerden gelenler türüne bakılmadan seçtiğin klasöre iner."
        }
        Repeater {
            model: Backend.folderRules
            RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                QQC2.Label {
                    text: modelData.site
                    textFormat: Text.PlainText
                    font.weight: Font.DemiBold
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: modelData.folder
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    opacity: 0.75
                }
                QQC2.ToolButton {
                    text: "Kuralı sil"
                    icon.name: "window-close"
                    display: QQC2.AbstractButton.IconOnly
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    onClicked: Backend.setFolderRule(modelData.site, "")
                }
            }
        }
        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        RowLayout {
            Layout.fillWidth: true
            QQC2.TextField {
                id: siteField
                Layout.fillWidth: true
                placeholderText: "ornek.com"
                Accessible.name: "Site"
                onTextEdited: errorMessage.text = ""
                onAccepted: if (text.trim()) folderDialog.open()
            }
            QQC2.Button {
                text: "Klasör seç ve ekle"
                icon.name: "folder-open"
                enabled: siteField.text.trim() !== ""
                onClicked: folderDialog.open()
            }
        }
    }

    FolderDialog {
        id: folderDialog
        title: siteField.text + " için klasör"
        onAccepted: {
            errorMessage.text = Backend.setFolderRule(siteField.text, selectedFolder.toString());
            if (!errorMessage.text) siteField.text = "";
        }
    }
}
