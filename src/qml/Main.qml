pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

import de.berny23.virtual_surround_manager

// Provides basic features needed for all kirigami applications
Kirigami.ApplicationWindow {
    id: root
    width: 560
    height: 720
    minimumWidth: Kirigami.Units.gridUnit * 22
    minimumHeight: Kirigami.Units.gridUnit * 28
    title: i18nc("@title:window", "Manager")

    // Intercept close event to minimize to tray instead of quitting
    onClosing: event => {
        // Only intercept if tray icon is visible, to prevent being unable to close app after changing tray icon setting from hidden to visible
        if (trayIcon.is_visible()) {
            event.accepted = false;
            if (trayIcon !== null && trayIcon.hide_main_window !== undefined) {
                trayIcon.hide_main_window();
            }
        }
    }

    // Load the additional pages
    Component {
        id: settingsPage
        Settings {}
    }
    Component {
        id: aboutPage
        Kirigami.AboutPage {
            aboutData: About
        }
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: true
        actions: [
            Kirigami.Action {
                text: i18nc("@title:window", "Settings")
                icon.name: "preferences-other"
                onTriggered: pageStack.layers.push(settingsPage)
            },
            Kirigami.Action {
                text: i18nc("@action", "About Virtual Surround")
                icon.name: "help-about"
                onTriggered: pageStack.layers.push(aboutPage)
            }
        ]
    }

    // Maps a profile's device class to an icon
    function iconForClass(deviceClass) {
        switch (deviceClass) {
        case "headphones":
            return "audio-headphones";
        case "speakers":
            return "audio-speakers";
        case "laptop":
            return "computer-laptop";
        case "handheld":
            return "input-gamepad";
        default:
            return "audio-card";
        }
    }

    // Help that is useful once, so it lives in a sheet instead of taking up space on the page
    Kirigami.OverlaySheet {
        id: tipsSheet
        title: i18nc("@title:window", "Tips")

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            Controls.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 28
                wrapMode: Text.WordWrap
                textFormat: Text.RichText
                text: i18nc("@message", "<b>Adding HRIR files</b><br>Open the folder and place your WAV files there. You can find hundreds of these files in the <a href=\"https://airtable.com/appayGNkn3nSuXkaz/shruimhjdSakUPg2m/tbloLjoZKWJDnLtTc\">HRTF Database</a>.")
                onLinkActivated: link => Qt.openUrlExternally(link)
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 28
                wrapMode: Text.WordWrap
                textFormat: Text.RichText
                text: i18nc("@message", "<b>Custom output profiles</b><br>Put a profile JSON file in the profiles folder, then press Reload. Use it to tune the EQ and stereo width for your own device.")
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 28
                wrapMode: Text.WordWrap
                textFormat: Text.RichText
                text: i18nc("@message", "<b>Using with EasyEffects</b><br>Exclude applications in EasyEffects that use surround sound. Apply your effects on this program instead.")
            }
        }
    }

    pageStack.initialPage: Kirigami.ScrollablePage {
        id: mainPage
        title: i18nc("@page:title", "Quick Settings")
        actions: [
            Kirigami.Action {
                text: i18nc("@action", "Tips")
                icon.name: "help-hint"
                onTriggered: tipsSheet.open()
            }
        ]

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing

            // This shows error messages, normally hidden
            Kirigami.InlineMessage {
                id: errorMessage
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                text: i18nc("@label", "An error occured: %1", frontendManager.errorMessage)
                visible: frontendManager.errorMessage.length > 0
                showCloseButton: true
            }

            StatusBanner {
                Layout.fillWidth: true
                active: frontendManager.virtualSurroundEnabled
                canToggle: !frontendManager.profileUsesHrir || frontendManager.hrirWavFileNames.length > 0
                iconName: root.iconForClass(frontendManager.profileDeviceClasses[frontendManager.profileIndex])
                title: active ? i18nc("@title", "Virtual surround is on") : i18nc("@title", "Virtual surround is off")
                subtitle: {
                    if (!canToggle)
                        return i18nc("@info", "Add an HRIR file to use this profile.");
                    if (active)
                        return i18nc("@info", "All apps play through %1.", frontendManager.profileNames[frontendManager.profileIndex] || "");
                    return i18nc("@info", "Apps play normally.");
                }
                onToggled: checked => frontendManager.virtualSurroundEnabled = checked
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing

                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 3
                    text: i18nc("@title:group", "Listening on")
                }
                Controls.ToolButton {
                    icon.name: "folder-open"
                    text: i18nc("@action:button", "Open profiles folder")
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.text: text
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: frontendManager.open_profiles_folder()
                }
                Controls.ToolButton {
                    icon.name: "view-refresh"
                    text: i18nc("@action:button", "Reload profiles")
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.text: text
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: frontendManager.load_profiles()
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columnSpacing: Kirigami.Units.smallSpacing
                rowSpacing: Kirigami.Units.smallSpacing
                columns: Math.max(1, Math.floor((width + columnSpacing) / (Kirigami.Units.gridUnit * 7 + columnSpacing)))

                Repeater {
                    model: frontendManager.profileNames

                    delegate: ProfileTile {
                        required property string modelData
                        required property int index

                        Layout.fillWidth: true
                        text: modelData
                        iconName: root.iconForClass(frontendManager.profileDeviceClasses[index])
                        selected: index === frontendManager.profileIndex
                        onClicked: frontendManager.profileIndex = index
                    }
                }
            }

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                opacity: 0.7
                text: frontendManager.profileDescription
                visible: text.length > 0
            }

            Kirigami.Heading {
                Layout.topMargin: Kirigami.Units.largeSpacing
                level: 3
                text: i18nc("@title:group", "What happens to your audio")
            }

            SignalPath {
                Layout.fillWidth: true
                stages: frontendManager.profileSignalPath
            }

            // Only relevant for profiles that use an HRIR file
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.largeSpacing
                visible: frontendManager.profileUsesHrir

                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 3
                    text: i18nc("@title:group", "Surround preset")
                }
                Controls.ToolButton {
                    icon.name: "folder-open"
                    text: i18nc("@action:button", "Open HRIR folder")
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.text: text
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: frontendManager.open_hrir_wav_folder()
                }
                Controls.ToolButton {
                    icon.name: "view-refresh"
                    text: i18nc("@action:button", "Reload HRIR files")
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.text: text
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: frontendManager.load_hrir_wav_files()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 12
                visible: frontendManager.profileUsesHrir

                Kirigami.Theme.colorSet: Kirigami.Theme.View
                Kirigami.Theme.inherit: false

                radius: Kirigami.Units.gridUnit * 0.5
                color: Kirigami.Theme.backgroundColor
                border.width: 1
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.2)

                ListView {
                    id: hrirList
                    anchors.fill: parent
                    anchors.margins: 1
                    clip: true
                    model: frontendManager.hrirWavFileNames

                    Controls.ScrollBar.vertical: Controls.ScrollBar {}

                    delegate: Controls.RadioDelegate {
                        required property string modelData
                        required property int index

                        width: ListView.view ? ListView.view.width : 0
                        text: modelData.replace(/\.wav$/i, "")
                        checked: index === frontendManager.hrirWavFileNameIndex
                        onClicked: frontendManager.hrirWavFileNameIndex = index
                    }

                    Kirigami.PlaceholderMessage {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.gridUnit * 4
                        visible: hrirList.count === 0
                        text: i18nc("@info:placeholder", "No HRIR files found")
                        explanation: i18nc("@info:placeholder", "Add WAV files to the HRIR folder to use this profile.")
                        helpfulAction: Kirigami.Action {
                            icon.name: "folder-open"
                            text: i18nc("@action:button", "Open HRIR folder")
                            onTriggered: frontendManager.open_hrir_wav_folder()
                        }
                    }
                }
            }
        }
    }
}
