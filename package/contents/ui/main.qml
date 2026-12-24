pragma ComponentBehavior: Bound

import QtQuick

import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

import io.github.yaoyaozijing.scrivenertargets

PlasmoidItem {
    id: root

    readonly property bool ready: scrivener.status === ScrivenerProject.Ready

    function number(value: double): string {
        return Math.round(value).toLocaleString(Qt.locale(), "f", 0);
    }

    function amount(value: double, words: bool): string {
        // The plural form follows the number, the text shows it formatted.
        const n = Math.abs(Math.round(value));
        return words ? i18ncp("%2 is the formatted number", "%2 word", "%2 words", n, number(value))
                     : i18ncp("%2 is the formatted number", "%2 character", "%2 characters", n, number(value));
    }

    function percent(count: double, target: double): int {
        return target > 0 ? Math.floor(Math.max(0, count) * 100 / target) : 0;
    }

    function shortSummary(count: double, target: double, words: bool): string {
        return target > 0 ? i18nc("written / target", "%1 / %2", number(count), amount(target, words)) : summary(count, target, words);
    }

    function summary(count: double, target: double, words: bool): string {
        return target > 0 ? i18nc("written / target (percent)", "%1 / %2 (%3%)", number(count), amount(target, words), percent(count, target))
                          : i18nc("%1 is e.g. '120 words'", "%1, no target set", amount(count, words));
    }

    readonly property string draftTitle: scrivener.draftTitle !== "" ? scrivener.draftTitle : i18nc("@label the Draft folder", "Draft")

    readonly property string problem: {
        switch (scrivener.status) {
        case ScrivenerProject.NoProject:
            return i18n("No project selected");
        case ScrivenerProject.Loading:
            return i18n("Reading the project…");
        case ScrivenerProject.Missing:
            return i18n("The project was not found");
        case ScrivenerProject.Unreadable:
            return i18n("The project could not be read");
        default:
            return "";
        }
    }

    // On the desktop everything shows at once, whatever the size.
    readonly property bool onDesktop: Plasmoid.formFactor === PlasmaCore.Types.Planar
    preferredRepresentation: onDesktop ? fullRepresentation : null
    switchWidth: onDesktop ? -1 : Kirigami.Units.gridUnit * 14
    switchHeight: onDesktop ? -1 : Kirigami.Units.gridUnit * 14

    Plasmoid.icon: "view-task"
    Plasmoid.busy: scrivener.status === ScrivenerProject.Loading
    toolTipMainText: scrivener.name !== "" ? scrivener.name : Plasmoid.title
    toolTipSubText: ready
        ? i18n("Session: %1", summary(scrivener.sessionCount, scrivener.sessionTarget, scrivener.sessionInWords)) + "\n"
          + i18nc("%1 is the title of the draft folder", "%1: %2", draftTitle,
                  summary(scrivener.draftCount, scrivener.draftTarget, scrivener.draftInWords))
        : problem
    toolTipTextFormat: Text.PlainText

    onExpandedChanged: {
        if (root.expanded) {
            scrivener.check();
        }
    }

    ScrivenerProject {
        id: scrivener
        path: Plasmoid.configuration.projectPath
    }

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            text: i18nc("@action", "Refresh")
            icon.name: "view-refresh"
            enabled: scrivener.path !== ""
            onTriggered: scrivener.check()
        }
    ]

    compactRepresentation: CompactRepresentation {
        applet: root
        project: scrivener
    }

    fullRepresentation: FullRepresentation {
        applet: root
        project: scrivener
    }
}
