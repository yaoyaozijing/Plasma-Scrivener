pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasmoid

import io.github.yaoyaozijing.scrivenertargets

PlasmaExtras.Representation {
    id: full

    required property var applet
    required property ScrivenerProject project

    function day(date: date): string {
        return date.toLocaleDateString(Qt.locale(), Locale.ShortFormat);
    }

    readonly property string deadlineNote: {
        if (!project.hasDeadline) {
            return "";
        }
        const date = day(project.deadline);
        if (project.daysLeft < 0) {
            return i18n("Deadline: %1 (passed)", date);
        }
        return project.daysLeft === 0 ? i18n("Deadline: %1 (today)", date)
                                      : i18np("Deadline: %2 (%1 day left)", "Deadline: %2 (%1 days left)", project.daysLeft, date);
    }

    Layout.minimumWidth: Kirigami.Units.gridUnit * 18
    Layout.minimumHeight: Kirigami.Units.gridUnit * 20
    Layout.preferredWidth: Kirigami.Units.gridUnit * 22
    Layout.preferredHeight: Kirigami.Units.gridUnit * 25
    collapseMarginsHint: true

    header: PlasmaExtras.PlasmoidHeading {
        visible: full.project.path !== ""

        RowLayout {
            anchors.fill: parent

            PlasmaExtras.Heading {
                Layout.fillWidth: true
                level: 3
                text: full.project.name
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }

            PlasmaComponents.ToolButton {
                icon.name: "document-open"
                display: PlasmaComponents.AbstractButton.IconOnly
                text: i18nc("@action:button", "Choose Project…")
                onClicked: Plasmoid.internalAction("configure").trigger()

                PlasmaComponents.ToolTip.text: text
                PlasmaComponents.ToolTip.visible: hovered
                PlasmaComponents.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }
    }

    contentItem: Item {
        PlasmaExtras.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !full.applet.ready
            iconName: full.project.status === ScrivenerProject.NoProject ? "document-open"
                    : full.project.status === ScrivenerProject.Loading ? "view-refresh" : "dialog-warning"
            text: full.applet.problem
            explanation: full.project.status === ScrivenerProject.Missing || full.project.status === ScrivenerProject.Unreadable
                ? full.project.path : ""
            helpfulAction: full.project.status === ScrivenerProject.Loading ? null : chooseAction

            Kirigami.Action {
                id: chooseAction
                icon.name: "document-open"
                text: i18nc("@action:button", "Choose Project…")
                onTriggered: Plasmoid.internalAction("configure").trigger()
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Kirigami.Units.largeSpacing
            visible: full.applet.ready
            spacing: Kirigami.Units.largeSpacing

            TargetSection {
                Layout.fillWidth: true
                applet: full.applet
                title: i18nc("@title the session target", "Session")
                count: full.project.sessionCount
                target: full.project.sessionTarget
                words: full.project.sessionInWords
            }

            TargetSection {
                Layout.fillWidth: true
                applet: full.applet
                title: full.applet.draftTitle
                count: full.project.draftCount
                target: full.project.draftTarget
                words: full.project.draftInWords
                fillColor: Kirigami.Theme.positiveTextColor
                note: full.deadlineNote
            }

            Kirigami.Separator {
                Layout.fillWidth: true
            }

            PlasmaExtras.Heading {
                Layout.fillWidth: true
                level: 4
                text: i18nc("@title", "Writing History")
            }

            PlasmaComponents.Label {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: full.project.history.length === 0
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                opacity: 0.75
                text: i18n("No writing history yet")
            }

            HistoryChart {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: full.project.history.length > 0
                applet: full.applet
                project: full.project
            }

            RowLayout {
                visible: full.project.history.length > 0

                PlasmaComponents.Label {
                    Layout.fillWidth: true
                    font: Kirigami.Theme.smallFont
                    opacity: 0.75
                    text: full.project.history.length > 0 ? full.day(full.project.history[0].date) : ""
                }

                PlasmaComponents.Label {
                    font: Kirigami.Theme.smallFont
                    opacity: 0.75
                    visible: full.project.history.length > 1
                    text: full.project.history.length > 0 ? full.day(full.project.history[full.project.history.length - 1].date) : ""
                }
            }

            GridLayout {
                Layout.fillWidth: true
                visible: full.project.history.length > 0
                columns: 2
                uniformCellWidths: true
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: [
                        { label: i18n("Days written"), value: full.applet.number(full.project.writingDays) },
                        { label: i18n("Total"), value: full.applet.amount(full.project.totalWritten, full.project.sessionInWords) },
                        { label: i18n("Average on days written"), value: full.applet.amount(full.project.averageWritten, full.project.sessionInWords) },
                        { label: full.project.bestWritten > 0 ? i18n("Best day (%1)", full.day(full.project.bestDate)) : i18n("Best day"),
                          value: full.applet.amount(full.project.bestWritten, full.project.sessionInWords) }
                    ]

                    delegate: ColumnLayout {
                        id: figure

                        required property var modelData

                        Layout.fillWidth: true
                        spacing: 0

                        PlasmaComponents.Label {
                            Layout.fillWidth: true
                            text: figure.modelData.value
                            elide: Text.ElideRight
                        }

                        PlasmaComponents.Label {
                            Layout.fillWidth: true
                            text: figure.modelData.label
                            font: Kirigami.Theme.smallFont
                            opacity: 0.75
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
    }
}
