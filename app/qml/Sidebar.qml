import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

QQC2.ScrollView {
    id: sidebar

    signal summaryRequested

    component Entry: QQC2.ItemDelegate {
        id: entry
        required property string label
        required property int count
        Layout.fillWidth: true
        text: label
        Accessible.name: label + ", " + count
        // Windows stili seçili satırı vurgu rengine boyamaz; yazı okunmaz kalırdı.
        Component.onCompleted: if (Qt.platform.os === "windows") background = plainBackground.createObject(entry)
        Component {
            id: plainBackground
            Rectangle {
                radius: Kirigami.Units.cornerRadius
                color: entry.highlighted ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                opacity: entry.highlighted ? 1 : entry.hovered ? 0.08 : 0
            }
        }
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing * 2
            Kirigami.Icon {
                source: entry.icon.name
                selected: entry.highlighted
                implicitWidth: Kirigami.Units.iconSizes.smallMedium
                implicitHeight: Kirigami.Units.iconSizes.smallMedium
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: entry.label
                elide: Text.ElideRight
                color: entry.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            }
            QQC2.Label {
                visible: entry.count > 0
                text: entry.count
                opacity: 0.7
                color: entry.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            }
        }
    }

    contentWidth: availableWidth
    QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

    ColumnLayout {
        width: sidebar.availableWidth
        spacing: 0

        Repeater {
            model: [
                { group: "all", label: "Tümü", icon: "view-list-details" },
                { group: "active", label: "İniyor", icon: "folder-download-symbolic" },
                { group: "waiting", label: "Bekleyen", icon: "clock" },
                { group: "done", label: "Bitti", icon: "checkmark" }
            ]
            Entry {
                required property var modelData
                label: modelData.label
                icon.name: modelData.icon
                count: Backend.counts[modelData.group]
                highlighted: Backend.downloads.group === modelData.group
                onClicked: Backend.downloads.group = modelData.group
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
        }

        // Seçili kategoriye yeniden basmak süzmeyi kaldırır.
        Repeater {
            model: Backend.categories.length
            Entry {
                required property int index
                readonly property var info: Backend.categories[index]
                label: info.name
                icon.name: info.icon
                count: info.count
                highlighted: Backend.downloads.category === index
                onClicked: Backend.downloads.category = highlighted ? -1 : index
            }
        }

        Kirigami.Separator {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
        }
        Entry {
            label: "Aylık özet"
            icon.name: "office-chart-bar"
            count: 0
            Accessible.name: label
            onClicked: sidebar.summaryRequested()
        }
    }
}
