import QtQuick
import org.kde.kirigami as Kirigami

// İlerleme çubuğu; value < 0 ise boyut bilinmiyordur ve hareketli çizgi gösterilir.
Rectangle {
    id: line

    property real value: 0
    property bool active: true

    implicitHeight: Math.round(Kirigami.Units.gridUnit / 3)
    radius: height / 2
    color: Qt.alpha(Kirigami.Theme.textColor, 0.15)
    clip: true

    Accessible.role: Accessible.ProgressBar
    Accessible.name: value < 0 ? "Boyut bilinmiyor" : "%" + Math.floor(value * 100)

    Rectangle {
        id: fill
        readonly property bool unknown: line.value < 0
        height: parent.height
        radius: parent.radius
        width: unknown ? parent.width / 4 : Math.max(line.value > 0 ? height : 0, parent.width * Math.min(1, line.value))
        color: line.active ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor

        Behavior on width {
            enabled: !fill.unknown
            NumberAnimation { duration: Kirigami.Units.longDuration }
        }
        NumberAnimation on x {
            running: fill.unknown && line.active && line.visible
            from: 0
            to: line.width * 3 / 4
            duration: 1200
            easing.type: Easing.InOutQuad
            loops: Animation.Infinite
            onStopped: fill.x = 0
        }
    }
}
