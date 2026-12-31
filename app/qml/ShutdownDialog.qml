import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import Kepce.Backend

Kirigami.PromptDialog {
    id: dialog

    readonly property int left: Backend.shutdownIn
    onLeftChanged: left > 0 ? open() : close()
    onClosed: if (left > 0) Backend.shutdownWhenDone = false  // Esc veya çarpı da vazgeçmektir

    title: "Bilgisayar kapanacak"
    subtitle: "Bütün indirmeler bitti. " + left + " saniye sonra kapanıyor."
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: Kirigami.Action {
        text: "Vazgeç"
        icon.name: "dialog-cancel"
        onTriggered: Backend.shutdownWhenDone = false
    }
}
