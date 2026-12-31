import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.ApplicationWindow {
    id: root

    title: "Kepçe"
    width: Kirigami.Units.gridUnit * 54
    height: Kirigami.Units.gridUnit * 34
    minimumWidth: Kirigami.Units.gridUnit * 34
    minimumHeight: Kirigami.Units.gridUnit * 20

    readonly property bool narrow: width < Kirigami.Units.gridUnit * 44

    function openAddDialog(url) {
        addDialog.openWith(url || Backend.clipboardUrl());
    }

    function tell(message) {
        if (message) showPassiveNotification(message, "long");
    }

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.None

    header: QQC2.ToolBar {
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Button {
                text: "Link ekle"
                icon.name: "list-add"
                highlighted: true
                onClicked: root.openAddDialog("")
            }
            Kirigami.SearchField {
                id: searchField
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                placeholderText: "İndirmelerde ara…"
                onTextChanged: Backend.downloads.search = text
            }
            Item { Layout.fillWidth: true }
            Kirigami.Icon {
                source: "download"
                visible: speedLabel.visible
                implicitWidth: Kirigami.Units.iconSizes.small
                implicitHeight: Kirigami.Units.iconSizes.small
            }
            QQC2.Label {
                id: speedLabel
                visible: Backend.speedText !== ""
                text: Backend.speedText
                font.bold: true
                Accessible.name: "Toplam hız: " + text
            }
            QQC2.ToolButton {
                icon.name: "configure"
                text: "Ayarlar"
                display: QQC2.AbstractButton.IconOnly
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: settingsDialog.open()
            }
        }
    }

    footer: ColumnLayout {
        spacing: 0

        // Yalnızca yavaşlatıldığında görünür.
        QQC2.ToolBar {
            Layout.fillWidth: true
            visible: Backend.slowReason !== "" && Backend.counts.active > 0
            position: QQC2.ToolBar.Footer
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    source: "speedometer"
                    fallback: "clock"
                    implicitWidth: Kirigami.Units.iconSizes.small
                    implicitHeight: Kirigami.Units.iconSizes.small
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: Backend.slowReason + ", indirmeler yavaşlatıldı. Bitince hızlanacak."
                }
                QQC2.ToolButton {
                    text: "Yine de hızlı indir"
                    onClicked: Backend.ignoreActivity()
                }
            }
        }

        QQC2.ToolBar {
        Layout.fillWidth: true
        position: QQC2.ToolBar.Footer
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label { text: "Hız sınırı:" }
            QQC2.ComboBox {
                id: limitBox
                readonly property var steps: [0, 512 * 1024, 1048576, 2097152, 5242880, 10485760, 20971520, 52428800]
                Accessible.name: "Hız sınırı"
                model: ["Sınırsız", "512 KB/sn", "1 MB/sn", "2 MB/sn", "5 MB/sn", "10 MB/sn", "20 MB/sn", "50 MB/sn"]
                currentIndex: Math.max(0, steps.indexOf(Number(Backend.rateLimit)))
                onActivated: index => Backend.rateLimit = steps[index]
            }
            QQC2.ToolButton {
                text: Backend.windowText || "Saatler"
                icon.name: "clock"
                Accessible.name: "İndirme saatleri: " + (Backend.windowText || "kapalı")
                QQC2.ToolTip.text: "İndirme saatleri: " + (Backend.windowText || "kapalı")
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: hoursDialog.open()
            }
            QQC2.ToolButton {
                text: checked ? "Bitince kapanacak" : "Hepsi bitince bilgisayarı kapat"
                icon.name: "system-shutdown-symbolic"
                display: checked && !root.narrow ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
                checkable: true
                checked: Backend.shutdownWhenDone
                enabled: checked || Backend.counts.active > 0 || Backend.counts.waiting > 0
                QQC2.ToolTip.text: "Hepsi bitince bilgisayarı kapat"
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                onToggled: {
                    Backend.shutdownWhenDone = checked;
                    if (checked !== Backend.shutdownWhenDone) root.tell("Şu an inen veya sırada bekleyen bir şey yok.");
                    checked = Qt.binding(() => Backend.shutdownWhenDone);
                }
            }
            Item { Layout.fillWidth: true }
            QQC2.ToolButton {
                text: "Tümünü duraklat"
                icon.name: "media-playback-pause"
                enabled: Backend.counts.active > 0
                onClicked: Backend.pauseAll()
            }
            QQC2.ToolButton {
                text: "Tümünü sürdür"
                icon.name: "media-playback-start"
                enabled: Backend.counts.waiting > 0
                onClicked: Backend.resumeAll()
            }
            QQC2.ToolButton {
                id: clearButton
                text: "Bitenleri temizle"
                display: root.narrow ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
                icon.name: "edit-clear-history"
                enabled: Backend.counts.done > 0
                QQC2.ToolTip.text: "Seçtiğin türün bitenlerini listeden kaldırır, dosyalara dokunmaz"
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: {
                    clearMenu.kinds = Backend.categories.filter(c => c.done > 0);
                    clearMenu.open();
                }

                QQC2.Menu {
                    id: clearMenu
                    popupType: QQC2.Popup.Item
                    x: clearButton.width - width
                    y: -height
                    property var kinds: []
                    Instantiator {
                        model: clearMenu.kinds
                        delegate: QQC2.MenuItem {
                            required property var modelData
                            text: modelData.name + " (" + modelData.done + ")"
                            icon.name: modelData.icon
                            onTriggered: Backend.clearFinished(modelData.index)
                        }
                        onObjectAdded: (index, object) => clearMenu.insertItem(index, object)
                        onObjectRemoved: (index, object) => clearMenu.removeItem(object)
                    }
                }
            }
        }
        }
    }

    pageStack.initialPage: Kirigami.Page {
        padding: 0

        RowLayout {
            anchors.fill: parent
            spacing: 0

            Sidebar {
                onSummaryRequested: summaryDialog.open()
                Layout.fillHeight: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 11
            }
            Kirigami.Separator { Layout.fillHeight: true }

            QQC2.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Kirigami.Theme.colorSet: Kirigami.Theme.View
                Kirigami.Theme.inherit: false
                background: Rectangle { color: Kirigami.Theme.backgroundColor }
                QQC2.ScrollBar.horizontal.policy: QQC2.ScrollBar.AlwaysOff

                ListView {
                    id: list
                    clip: true
                    model: Backend.downloads
                    reuseItems: true
                    keyNavigationEnabled: true
                    activeFocusOnTab: true
                    currentIndex: -1

                    delegate: DownloadDelegate {
                        width: ListView.view.width
                        onRemoveRequested: (id, name, status) => removeDialog.ask(id, name, status)
                        onRefreshRequested: (id, name) => refreshDialog.ask(id, name)
                        onCheckRequested: id => checkDialog.ask(id)
                        onPhoneRequested: id => phoneDialog.ask(id)
                        onScheduleRequested: (id, name) => scheduleDialog.ask(id, name)
                        onRenameRequested: (id, name) => renameDialog.ask(id, name)
                        onMessage: text => root.tell(text)
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.gridUnit * 4
                        visible: list.count === 0
                        readonly property bool nothingYet: Backend.counts.all === 0
                        icon.name: nothingYet ? "folder-download" : "search"
                        text: nothingYet ? "Henüz indirme yok" : "Burada gösterilecek indirme yok"
                        explanation: nothingYet ? "Bir indirme linki kopyala, sonra aşağıdaki düğmeye bas. Linki pencereye sürükleyip bırakabilirsin de." : ""
                        helpfulAction: Kirigami.Action {
                            enabled: Backend.counts.all === 0
                            text: "Link ekle"
                            icon.name: "list-add"
                            onTriggered: root.openAddDialog("")
                        }
                    }
                }
            }
        }

        DropArea {
            anchors.fill: parent
            onDropped: drop => {
                const text = drop.hasUrls ? drop.urls[0].toString() : drop.text;
                if (text) root.openAddDialog(text);
            }
            Rectangle {
                anchors.fill: parent
                visible: parent.containsDrag
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.2)
                border { color: Kirigami.Theme.highlightColor; width: 2 }
                Kirigami.Heading {
                    anchors.centerIn: parent
                    text: "İndirmek için bırak"
                }
            }
        }
    }

    AddDialog {
        id: addDialog
        onPlaylistRequested: (url, quality, when) => playlistDialog.openWith(url, quality, when)
    }
    PlaylistDialog { id: playlistDialog }
    SettingsDialog { id: settingsDialog }
    RefreshDialog { id: refreshDialog }
    RemoveDialog { id: removeDialog }
    ScheduleDialog { id: scheduleDialog }
    RenameDialog { id: renameDialog }
    HoursDialog { id: hoursDialog }
    PhoneDialog { id: phoneDialog }
    SummaryDialog { id: summaryDialog }
    CheckDialog { id: checkDialog }
    ShutdownDialog {}

    Connections {
        target: Backend
        function onUpdateFinished(message) { root.tell(message); }
    }

    // Ctrl+V, bir yazı kutusunda değilken doğrudan link ekler.
    Shortcut {
        sequences: [StandardKey.New, StandardKey.Paste]
        enabled: !addDialog.visible && !refreshDialog.visible && !searchField.activeFocus
        onActivated: root.openAddDialog("")
    }
    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: searchField.forceActiveFocus()
    }
    Shortcut {
        sequences: [StandardKey.Close]
        onActivated: root.close()
    }
}
