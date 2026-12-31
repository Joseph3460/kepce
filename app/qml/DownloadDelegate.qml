import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

QQC2.ItemDelegate {
    id: item

    required property int index
    required property var downloadId
    required property string name
    required property string status
    required property real progress
    required property string detail
    required property string fix
    required property string iconName
    required property string url
    required property bool isVideo
    required property bool watchable

    signal removeRequested(var id, string name, string status)
    signal refreshRequested(var id, string name)
    signal scheduleRequested(var id, string name)
    signal renameRequested(var id, string name)
    signal phoneRequested(var id)
    signal checkRequested(var id)
    signal message(string text)

    readonly property bool compact: width < Kirigami.Units.gridUnit * 30  // dosya adına yer kalsın
    readonly property bool running: status === "active" || status === "queued"

    hoverEnabled: true
    highlighted: false
    down: false
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing
    topPadding: Kirigami.Units.largeSpacing
    bottomPadding: Kirigami.Units.largeSpacing
    Accessible.name: name + ", " + detail

    onDoubleClicked: if (status === "done") item.message(Backend.openFile(downloadId))
    onClicked: ListView.view.currentIndex = index

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: menu.popup()
    }

    component IconButton: QQC2.ToolButton {
        display: QQC2.AbstractButton.IconOnly
        QQC2.ToolTip.text: text
        QQC2.ToolTip.visible: hovered
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.Icon {
            source: item.iconName
            implicitWidth: Kirigami.Units.iconSizes.large
            implicitHeight: Kirigami.Units.iconSizes.large
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing

            QQC2.Label {
                Layout.fillWidth: true
                text: item.name
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.weight: Font.DemiBold
            }
            RowLayout {
                visible: item.status !== "done" && (item.progress >= 0 || item.status === "active")
                spacing: Kirigami.Units.largeSpacing
                ProgressLine {
                    Layout.fillWidth: true
                    value: item.progress
                    active: item.status === "active"
                }
                QQC2.Label {
                    visible: item.progress >= 0
                    text: "%" + Math.floor(item.progress * 100)
                    horizontalAlignment: Text.AlignRight
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 2
                    font.features: { "tnum": 1 }
                }
            }
            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    visible: item.status === "error" || item.status === "done" || item.status === "scheduled"
                    source: item.status === "error" ? "dialog-warning-symbolic" : item.status === "scheduled" ? "clock" : "checkmark"
                    color: item.status === "error" ? Kirigami.Theme.negativeTextColor
                         : item.status === "scheduled" ? Kirigami.Theme.textColor : Kirigami.Theme.positiveTextColor
                    isMask: true
                    implicitWidth: Kirigami.Units.iconSizes.small
                    implicitHeight: Kirigami.Units.iconSizes.small
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: item.detail
                    elide: Text.ElideRight
                    color: item.status === "error" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    opacity: item.status === "error" ? 1 : 0.75
                    font.features: { "tnum": 1 }
                }
            }
        }

        QQC2.Button {
            visible: item.status === "done"
            text: "Aç"
            icon.name: "document-open"
            display: item.compact ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: item.compact && hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: item.message(Backend.openFile(item.downloadId))
        }
        QQC2.Button {
            visible: item.status === "done"
            text: "Klasör"
            icon.name: "folder-open"
            display: item.compact ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: item.compact && hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: item.message(Backend.openFolder(item.downloadId))
        }
        IconButton {
            visible: item.status === "done"
            text: "Telefona gönder"
            icon.name: "smartphone-symbolic"
            onClicked: item.phoneRequested(item.downloadId)
        }
        QQC2.Button {
            visible: item.status === "error"
            enabled: item.fix !== "update" || !Backend.updating
            text: item.fix === "update" ? Backend.updateLabel : item.fix === "refresh" ? "Linki yenile" : item.fix === "restart" ? "Baştan indir" : "Tekrar dene"
            icon.name: item.fix === "refresh" ? "edit-link" : "view-refresh"
            onClicked: {
                if (item.fix === "update") item.message(Backend.updateAndRetry(item.downloadId));
                else if (item.fix === "refresh") item.refreshRequested(item.downloadId, item.name);
                else if (item.fix === "restart") Backend.restart(item.downloadId);
                else Backend.resume(item.downloadId);
            }
        }
        IconButton {
            visible: item.watchable
            text: "İnerken aç"
            icon.name: "view-visible"
            onClicked: item.message(Backend.watch(item.downloadId))
        }
        IconButton {
            visible: item.running
            text: "Duraklat"
            icon.name: "media-playback-pause"
            onClicked: Backend.pause(item.downloadId)
        }
        IconButton {
            visible: item.status === "paused" || item.status === "scheduled"
            text: item.status === "scheduled" ? "Şimdi başlat" : "Sürdür"
            icon.name: "media-playback-start"
            onClicked: Backend.resume(item.downloadId)
        }
        IconButton {
            text: item.status === "done" ? "Listeden kaldır" : "İptal et"
            icon.name: "window-close"
            onClicked: item.removeRequested(item.downloadId, item.name, item.status)
        }
    }

    Kirigami.Separator {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        opacity: 0.5
    }

    QQC2.Menu {
        id: menu
        QQC2.MenuItem {
            text: "Yeniden adlandır…"
            icon.name: "edit-rename"
            enabled: item.status === "done"
            onTriggered: item.renameRequested(item.downloadId, item.name)
        }
        QQC2.MenuItem {
            text: "Linki kopyala"
            icon.name: "edit-copy"
            onTriggered: Backend.copyText(item.url)
        }
        QQC2.MenuItem {
            text: "Linki yenile…"
            icon.name: "edit-link"
            enabled: item.status !== "done" && !item.isVideo
            onTriggered: item.refreshRequested(item.downloadId, item.name)
        }
        QQC2.MenuItem {
            text: "Dosyayı denetle…"
            icon.name: "document-preview"
            enabled: item.status === "done"
            onTriggered: item.checkRequested(item.downloadId)
        }
        QQC2.MenuItem {
            text: item.status === "scheduled" ? "Saatini değiştir…" : "Saatini seç…"
            icon.name: "clock"
            enabled: item.status !== "done"
            onTriggered: item.scheduleRequested(item.downloadId, item.name)
        }
        QQC2.MenuItem {
            text: "Zamanlamayı kaldır"
            icon.name: "media-playback-pause"
            enabled: item.status === "scheduled"
            onTriggered: Backend.pause(item.downloadId)
        }
        QQC2.MenuItem {
            text: "Baştan indir"
            icon.name: "view-refresh"
            onTriggered: Backend.restart(item.downloadId)
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            text: item.status === "done" ? "Listeden kaldır…" : "İptal et…"
            icon.name: "window-close"
            onTriggered: item.removeRequested(item.downloadId, item.name, item.status)
        }
    }
}
