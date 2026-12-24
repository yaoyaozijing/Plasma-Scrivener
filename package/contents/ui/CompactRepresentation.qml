import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

import io.github.yaoyaozijing.scrivenertargets

// Two bars on top of each other: the session above, the draft below.
MouseArea {
    id: compact

    required property var applet
    required property ScrivenerProject project

    readonly property bool vertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical
    readonly property bool horizontal: Plasmoid.formFactor === PlasmaCore.Types.Horizontal
    readonly property bool configured: project.status !== ScrivenerProject.NoProject
    readonly property int margin: Kirigami.Units.smallSpacing
    // In a vertical panel the width is given, otherwise the height is.
    readonly property int barHeight: vertical
        ? Math.max(4, Math.min(Kirigami.Units.gridUnit * 0.6, Math.round(width / 6)))
        : Math.max(3, Math.min(Kirigami.Units.gridUnit * 0.6, Math.floor((height - margin) / 3)))
    readonly property int barSpacing: Math.max(2, Math.round(barHeight / 2))

    property bool wasExpanded: false

    Layout.minimumWidth: vertical ? 0 : (configured ? Kirigami.Units.gridUnit * Plasmoid.configuration.barLength : height)
    Layout.maximumWidth: horizontal ? Layout.minimumWidth : -1
    Layout.minimumHeight: vertical ? (configured ? barHeight * 2 + barSpacing + margin * 2 : width) : 0
    Layout.maximumHeight: vertical ? Layout.minimumHeight : -1

    hoverEnabled: true
    onPressed: wasExpanded = applet.expanded
    onClicked: applet.expanded = !wasExpanded

    Accessible.role: Accessible.Button
    Accessible.name: applet.toolTipMainText
    Accessible.description: applet.toolTipSubText

    Kirigami.Icon {
        anchors.fill: parent
        visible: !compact.configured
        source: Plasmoid.icon
        active: compact.containsMouse
    }

    Column {
        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            leftMargin: compact.margin
            rightMargin: compact.margin
        }
        visible: compact.configured
        opacity: compact.applet.ready ? 1 : 0.4
        spacing: compact.barSpacing

        TargetBar {
            width: parent.width
            height: compact.barHeight
            count: compact.project.sessionCount
            target: compact.project.sessionTarget
        }

        TargetBar {
            width: parent.width
            height: compact.barHeight
            count: compact.project.draftCount
            target: compact.project.draftTarget
            fillColor: Kirigami.Theme.positiveTextColor
        }
    }
}
