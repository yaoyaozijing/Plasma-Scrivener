import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras

ColumnLayout {
    id: section

    required property var applet
    property string title
    property string note
    property double count: 0
    property double target: 0
    property bool words: true
    property color fillColor: Kirigami.Theme.highlightColor

    spacing: Kirigami.Units.smallSpacing

    RowLayout {
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.Heading {
            Layout.fillWidth: true
            level: 4
            text: section.title
            textFormat: Text.PlainText
            elide: Text.ElideRight
        }

        PlasmaExtras.Heading {
            level: 4
            visible: section.target > 0
            text: i18nc("progress", "%1%", section.applet.percent(section.count, section.target))
        }
    }

    TargetBar {
        Layout.fillWidth: true
        count: section.count
        target: section.target
        fillColor: section.fillColor
    }

    RowLayout {
        spacing: Kirigami.Units.largeSpacing

        PlasmaComponents.Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            text: section.applet.shortSummary(section.count, section.target, section.words)
        }

        PlasmaComponents.Label {
            visible: section.target > 0
            opacity: 0.75
            text: section.count >= section.target ? i18n("Target reached")
                                                  : i18nc("%1 is e.g. '120 words'", "%1 to go", section.applet.amount(section.target - section.count, section.words))
        }
    }

    PlasmaComponents.Label {
        Layout.fillWidth: true
        visible: section.note !== ""
        text: section.note
        elide: Text.ElideRight
        opacity: 0.75
    }
}
