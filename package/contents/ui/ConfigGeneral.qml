pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts

import org.kde.kcmutils as KCMUtils
import org.kde.kirigami as Kirigami

import io.github.yaoyaozijing.scrivenertargets

KCMUtils.SimpleKCM {
    id: page

    property alias cfg_projectPath: pathField.text
    property int cfg_source
    property alias cfg_settingsFile: settingsField.text
    property alias cfg_winePrefix: prefixField.text
    property alias cfg_barLength: lengthBox.value

    ProjectListModel {
        id: projects
        source: page.cfg_source
        settingsFile: page.cfg_settingsFile
        winePrefix: page.cfg_winePrefix
        Component.onCompleted: refresh()
    }

    FolderDialog {
        id: projectDialog
        title: i18nc("@title:window", "Select a Scrivener Project (.scriv Folder)")
        onAccepted: {
            const folder = projects.projectFromUrl(selectedFolder);
            notProject.visible = folder === "";
            if (folder !== "") {
                pathField.text = folder;
            }
        }
    }

    FileDialog {
        id: settingsDialog
        title: i18nc("@title:window", "Select Scrivener Settings File")
        nameFilters: [i18n("Config files (*.conf *.ini)"), i18n("All files (*)")]
        onAccepted: settingsField.text = projects.localPath(selectedFile)
    }

    FolderDialog {
        id: prefixDialog
        title: i18nc("@title:window", "Select Wine Prefix")
        onAccepted: prefixField.text = projects.localPath(selectedFolder)
    }

    Kirigami.FormLayout {
        RowLayout {
            Kirigami.FormData.label: i18nc("@label:textbox", "Project:")

            QQC2.TextField {
                id: pathField
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 20
                placeholderText: i18n("Path of a .scriv folder")
                onTextChanged: notProject.visible = false
            }

            QQC2.Button {
                icon.name: "document-open-folder"
                text: i18nc("@action:button", "Browse…")
                onClicked: projectDialog.open()
            }
        }

        Kirigami.InlineMessage {
            id: notProject
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            text: i18n("The selected folder is not a Scrivener project.")
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "Favorite and Recent Projects")
        }

        QQC2.ComboBox {
            Kirigami.FormData.label: i18nc("@label:listbox", "Read projects from:")
            model: [i18nc("@item:inlistbox", "Same as Scrivener search in KRunner"), i18nc("@item:inlistbox", "Scrivener settings file"), i18nc("@item:inlistbox", "Wine registry")]
            implicitContentWidthPolicy: QQC2.ComboBox.WidestText
            currentIndex: page.cfg_source
            onActivated: index => page.cfg_source = index
        }

        RowLayout {
            Kirigami.FormData.label: i18nc("@label:textbox", "Scrivener settings file:")
            visible: page.cfg_source === 1

            QQC2.TextField {
                id: settingsField
                Layout.fillWidth: true
                placeholderText: projects.defaultSettingsFile
            }

            QQC2.Button {
                icon.name: "document-open"
                text: i18nc("@action:button", "Browse…")
                onClicked: settingsDialog.open()
            }
        }

        RowLayout {
            Kirigami.FormData.label: i18nc("@label:textbox", "Wine prefix:")
            visible: page.cfg_source === 2

            QQC2.TextField {
                id: prefixField
                Layout.fillWidth: true
                placeholderText: projects.defaultWinePrefix
            }

            QQC2.Button {
                icon.name: "document-open-folder"
                text: i18nc("@action:button", "Browse…")
                onClicked: prefixDialog.open()
            }
        }

        QQC2.Label {
            visible: projects.count === 0
            text: i18n("No projects found there.")
            opacity: 0.75
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Repeater {
                model: projects

                delegate: QQC2.ItemDelegate {
                    id: entry

                    required property string name
                    required property string path
                    required property bool favorite

                    Layout.fillWidth: true
                    highlighted: path === pathField.text
                    onClicked: pathField.text = path

                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        Kirigami.Icon {
                            implicitWidth: Kirigami.Units.iconSizes.small
                            implicitHeight: Kirigami.Units.iconSizes.small
                            source: entry.favorite ? "starred-symbolic" : "document-open-recent"
                        }

                        ColumnLayout {
                            spacing: 0

                            QQC2.Label {
                                Layout.fillWidth: true
                                text: entry.name
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                            }

                            QQC2.Label {
                                Layout.fillWidth: true
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 20
                                text: entry.path
                                textFormat: Text.PlainText
                                font: Kirigami.Theme.smallFont
                                opacity: 0.75
                                elide: Text.ElideMiddle
                            }
                        }
                    }
                }
            }
        }

        Kirigami.Separator {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "Panel")
        }

        QQC2.SpinBox {
            id: lengthBox
            Kirigami.FormData.label: i18nc("@label:spinbox", "Length of the bars:")
            from: 2
            to: 40
        }
    }
}
