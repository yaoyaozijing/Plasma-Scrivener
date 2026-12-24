pragma ComponentBehavior: Bound

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents

import io.github.yaoyaozijing.scrivenertargets

// One bar for each day of the history, the session target as a line.
Item {
    id: chart

    required property var applet
    required property ScrivenerProject project

    readonly property var days: project.history
    readonly property double highest: Math.max(1, project.sessionTarget, ...days.map(day => day.written))
    readonly property double lowest: Math.min(0, ...days.map(day => day.written))
    readonly property double zero: position(0)

    function position(value: double): double {
        return height * (highest - value) / (highest - lowest);
    }

    Row {
        anchors.fill: parent

        Repeater {
            model: chart.days

            delegate: Item {
                id: day

                required property var modelData
                readonly property double end: chart.position(modelData.written)

                width: chart.width / chart.days.length
                height: chart.height

                Rectangle {
                    anchors.fill: parent
                    visible: hover.hovered
                    color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
                }

                Rectangle {
                    // A few days alone would be blocks rather than bars.
                    width: Math.min(Kirigami.Units.gridUnit * 1.5, Math.max(2, parent.width * 0.7))
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Math.min(day.end, chart.zero)
                    height: day.modelData.written === 0 ? 0 : Math.max(1, Math.abs(day.end - chart.zero))
                    radius: Math.min(3, width / 2, height / 2)
                    color: day.modelData.written < 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.highlightColor
                }

                HoverHandler {
                    id: hover
                }

                PlasmaComponents.ToolTip.visible: hover.hovered
                PlasmaComponents.ToolTip.text: day.modelData.date.toLocaleDateString(Qt.locale(), Locale.ShortFormat) + "\n"
                    + i18n("Draft: %1", chart.applet.amount(day.modelData.draft, chart.project.sessionInWords)) + "\n"
                    + i18n("Other documents: %1", chart.applet.amount(day.modelData.other, chart.project.sessionInWords))
            }
        }
    }

    Rectangle {
        width: parent.width
        height: 1
        y: Math.min(chart.zero, parent.height - 1)
        color: Qt.alpha(Kirigami.Theme.textColor, 0.3)
    }

    // The session target, dashed.
    Row {
        y: Math.max(0, chart.position(chart.project.sessionTarget))
        width: parent.width
        clip: true
        spacing: 4
        visible: chart.project.sessionTarget > 0

        Repeater {
            model: Math.ceil(chart.width / 8)

            delegate: Rectangle {
                width: 4
                height: 1
                color: Kirigami.Theme.neutralTextColor
            }
        }
    }
}
