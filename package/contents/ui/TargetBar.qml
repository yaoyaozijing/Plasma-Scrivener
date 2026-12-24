import QtQuick

import org.kde.kirigami as Kirigami

// A plain progress bar that can be made as thin as a panel needs.
Rectangle {
    id: bar

    property double count: 0
    property double target: 0
    property color fillColor: Kirigami.Theme.highlightColor
    readonly property bool active: target > 0

    implicitHeight: Kirigami.Units.smallSpacing * 2
    radius: Math.min(height / 2, Kirigami.Units.cornerRadius)
    color: Qt.alpha(Kirigami.Theme.textColor, active ? 0.2 : 0.1)

    Rectangle {
        readonly property double fraction: bar.active ? Math.max(0, Math.min(1, bar.count / bar.target)) : 0

        anchors {
            left: parent.left
            top: parent.top
            bottom: parent.bottom
        }
        visible: fraction > 0
        // Something written shows, however little it is.
        width: Math.max(bar.width * fraction, Math.min(bar.height, bar.width))
        radius: bar.radius
        color: bar.fillColor

        Behavior on width {
            NumberAnimation {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }
    }
}
