import QtQuick
import org.kde.prison as Prison

// Koyu temada da okunsun diye her zaman beyaz zemin üstünde siyah.
Rectangle {
    property alias content: code.content
    color: "white"
    radius: 8
    Prison.Barcode {
        id: code
        anchors.fill: parent
        anchors.margins: 16
        barcodeType: Prison.Barcode.QRCode
        foregroundColor: "black"
        backgroundColor: "white"
    }
}
