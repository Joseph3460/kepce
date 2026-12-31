import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    title: "Ayarlar"
    preferredWidth: Kirigami.Units.gridUnit * 32
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    Kirigami.FormLayout {
        RowLayout {
            Kirigami.FormData.label: "İndirme klasörü:"
            Layout.fillWidth: true
            QQC2.Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: Backend.downloadFolder
            }
            QQC2.Button {
                text: "Değiştir"
                icon.name: "folder-open"
                onClicked: folderDialog.open()
            }
        }
        QQC2.CheckBox {
            text: "Türüne göre klasörlere ayır (Video, Müzik, Belge…)"
            checked: Backend.sortIntoFolders
            onToggled: Backend.sortIntoFolders = checked
        }
        QQC2.Button {
            Kirigami.FormData.label: "Siteye göre klasör:"
            text: Backend.folderRules.length ? Backend.folderRules.length + " kural" : "Kural ekle"
            icon.name: "folder-symbolic"
            onClicked: rulesDialog.open()
        }
        QQC2.SpinBox {
            Kirigami.FormData.label: "Aynı anda inecek dosya:"
            from: 1
            to: 10
            value: Backend.maxActive
            onValueModified: Backend.maxActive = value
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: "Akıllı hız:"
            text: "Oyun oynarken ve görüşmede yavaşla"
            checked: Backend.smartSpeed
            onToggled: Backend.smartSpeed = checked
        }
        QQC2.ComboBox {
            readonly property var steps: [262144, 524288, 1048576, 2097152, 5242880]
            Kirigami.FormData.label: "Yavaşlayınca hız:"
            enabled: Backend.smartSpeed
            model: ["256 KB/sn", "512 KB/sn", "1 MB/sn", "2 MB/sn", "5 MB/sn"]
            currentIndex: Math.max(0, steps.indexOf(Number(Backend.slowLimit)))
            onActivated: index => Backend.slowLimit = steps[index]
        }

        QQC2.Button {
            Kirigami.FormData.label: "Tarayıcı eklentisi:"
            text: "Klasörünü aç"
            icon.name: "folder-open"
            onClicked: applicationWindow().tell(Backend.openExtensionFolder())
        }

        QQC2.CheckBox {
            Kirigami.FormData.label: "Video indirici:"
            visible: Backend.updaterSupported
            text: "Kendiliğinden güncelle"
            checked: Backend.autoUpdate
            onToggled: Backend.autoUpdate = checked
        }
        QQC2.Label {
            visible: Backend.updaterSupported
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            opacity: 0.75
            text: "Kapalıyken yalnızca bir video inmeyince sorulur. Ayda bir kadar gelir, yaklaşık 23 MB'tır."
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: "Gelişmiş"
        }
        QQC2.SpinBox {
            Kirigami.FormData.label: "Dosya başına bağlantı:"
            from: 1
            to: 32
            value: Backend.connections
            onValueModified: Backend.connections = value
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 18
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            opacity: 0.75
            text: "Çoğu site için 8 iyi seçimdir. Yeni eklenen indirmelere uygulanır."
        }
    }

    RulesDialog { id: rulesDialog }

    FolderDialog {
        id: folderDialog
        title: "İndirme klasörünü seç"
        onAccepted: Backend.downloadFolder = selectedFolder.toString()
    }
}
