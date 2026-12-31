import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.Dialog {
    id: dialog

    readonly property var phone: Backend.phone
    property string directlySentTo: ""  // basılan telefon
    property bool handedOver: false

    function ask(id) {
        directlySentTo = "";
        handedOver = false;
        errorMessage.text = Backend.sharePhone(id);
        open();
    }

    onClosed: phone.stop()

    Connections {
        target: dialog.phone
        function onHandedOver(error) {
            errorMessage.text = error;
            if (error) dialog.directlySentTo = "";
            else dialog.handedOver = true;
        }
    }

    title: "Telefona gönder"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            id: errorMessage
            Layout.fillWidth: true
            type: Kirigami.MessageType.Error
            visible: text !== ""
        }
        QQC2.Label {
            Layout.fillWidth: true
            text: dialog.phone.fileName
            textFormat: Text.PlainText
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            Layout.alignment: Qt.AlignHCenter
            elide: Text.ElideMiddle
            horizontalAlignment: Text.AlignHCenter
            font.weight: Font.DemiBold
        }

        Repeater {
            model: dialog.phone.devices
            QQC2.Button {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.name + " telefonuna gönder"
                icon.name: "smartphone-symbolic"
                enabled: dialog.directlySentTo === ""
                onClicked: {
                    dialog.directlySentTo = modelData.name;
                    dialog.phone.sendTo(modelData.id);
                }
            }
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: dialog.handedOver
            horizontalAlignment: Text.AlignHCenter
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            Layout.alignment: Qt.AlignHCenter
            wrapMode: Text.Wrap
            text: "✓ KDE Connect'e verildi. İlerlemeyi telefonun bildirimlerinde görebilirsin."
        }

        Loader {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 13
            Layout.preferredHeight: Kirigami.Units.gridUnit * 13
            visible: dialog.phone.url !== ""
            active: dialog.phone.url !== ""
            source: "QrCode.qml"  // ayrı dosya: prison kurulu değilse yalnızca kare eksik kalır
            onLoaded: item.content = Qt.binding(() => dialog.phone.url || " ")
        }
        QQC2.ProgressBar {
            Layout.fillWidth: true
            visible: dialog.phone.status === "sending"
            value: dialog.phone.progress
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: dialog.phone.url !== ""
            horizontalAlignment: Text.AlignHCenter
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            Layout.alignment: Qt.AlignHCenter
            wrapMode: Text.Wrap
            text: dialog.phone.status === "done" ? "✓ Telefona gönderildi"
                : dialog.phone.status === "sending" ? "Gönderiliyor… %" + Math.floor(dialog.phone.progress * 100)
                : "Telefonun kamerasıyla okut. Telefon bu bilgisayarla aynı Wi-Fi'de olmalı."
        }
        QQC2.Label {
            Layout.fillWidth: true
            visible: dialog.phone.url !== ""
            horizontalAlignment: Text.AlignHCenter
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            Layout.alignment: Qt.AlignHCenter
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            opacity: 0.75
            text: "Kare yalnızca bu dosyayı açar, pencereyi kapatınca geçersiz olur. Aktarım şifresizdir; ortak Wi-Fi'de özel dosyalar için kullanma."
        }
    }
}
