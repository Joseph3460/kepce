import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Saat ve dakika kutusu. time: "SS:dd"
RowLayout {
    id: picker

    property string label: "Saat"
    readonly property string time: two(hour.value) + ":" + two(minute.value)

    function two(n) { return String(n).padStart(2, "0"); }
    function set(text) {
        const parts = text.split(":");
        hour.value = Number(parts[0]);
        minute.value = Number(parts[1]);
    }

    component Part: QQC2.SpinBox {
        from: 0
        wrap: true
        editable: true
        textFromValue: value => picker.two(value)
        valueFromText: text => Math.min(to, Math.max(0, parseInt(text) || 0))
    }

    spacing: Kirigami.Units.smallSpacing
    Part {
        id: hour
        to: 23
        Accessible.name: picker.label + ", saat"
    }
    QQC2.Label { text: ":" }
    Part {
        id: minute
        to: 59
        stepSize: 5
        Accessible.name: picker.label + ", dakika"
    }
}
