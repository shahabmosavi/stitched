import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: 740
    height: 650
    minimumWidth: 480
    minimumHeight: 550
    visible: true
    title: qsTr("Stitched")
    color: "#18191d"
    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    onClosing: function(event) {
        if (backend.busy) {
            event.accepted = false
            confirm.open()
        }
    }

    readonly property bool splitMode: modeTabs.currentIndex === 1
    readonly property bool musicMode: modeTabs.currentIndex === 2
    readonly property bool outputForTab: backend.output !== ""
                                          && backend.splitting === splitMode && backend.addingMusic === musicMode
    readonly property bool editing: soundtrackPath.activeFocus || path.activeFocus || musicPath.activeFocus || videoPath.activeFocus
                                    || speed.contentItem.activeFocus || clipMinutes.contentItem.activeFocus

    Shortcut {
        sequence: "Ctrl+O"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (window.musicMode)
                backend.chooseSoundtrackVideo()
            else if (window.splitMode)
                backend.chooseVideo()
            else
                backend.chooseFolder()
        }
    }
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: help.open() }
    Shortcut {
        sequence: "Q"; context: Qt.ApplicationShortcut
        enabled: !window.editing && !help.visible && !confirm.visible
        onActivated: window.close()
    }
    Shortcut {
        sequence: "Space"; context: Qt.ApplicationShortcut
        enabled: !window.editing && !help.visible && !confirm.visible
                 && (window.musicMode ? musicButton.enabled : window.splitMode ? splitButton.enabled : exportButton.enabled)
        onActivated: {
            if (window.musicMode)
                backend.addMusic()
            else if (window.splitMode)
                backend.split(clipMinutes.value * 60)
            else
                backend.start(speed.value, "", false)
        }
    }

    Dialog {
        id: help
        width: Math.min(window.width - 48, 380)
        implicitWidth: 380
        title: qsTr("Keyboard shortcuts")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Close
        contentItem: Label {
            text: qsTr("Ctrl+O   Browse for input\nSpace    Export\n?        Show shortcuts\nQ        Quit")
        }
    }

    Dialog {
        id: confirm
        width: Math.min(window.width - 48, 400)
        implicitWidth: 400
        anchors.centerIn: parent
        title: qsTr("Cancel export and quit?")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Item { implicitWidth: 300; implicitHeight: 0 }
        onAccepted: {
            backend.cancel()
            Qt.quit()
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: translator.language.length > 0 && Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("Stitched")
                    font.pixelSize: 34
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                ToolButton {
                    text: "?"
                    Accessible.name: qsTr("Keyboard shortcuts")
                    onClicked: help.open()
                }
            }

            TabBar {
                id: modeTabs
                objectName: "modeTabs"
                Layout.fillWidth: true
                enabled: !backend.busy
                TabButton { text: qsTr("Timelapse") }
                TabButton { text: qsTr("Split Video") }
                TabButton { text: qsTr("Add Music") }
            }

            StackLayout {
                currentIndex: modeTabs.currentIndex
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: path
                            objectName: "folderPath"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Video folder")
                            enabled: !backend.busy
                            selectByMouse: true
                            text: backend.folder
                            onEditingFinished: if (text !== backend.folder) backend.setFolder(text)
                        }
                        Button {
                            text: qsTr("Browse")
                            enabled: !backend.busy
                            onClicked: backend.chooseFolder()
                        }
                    }

                    Label {
                        text: qsTr("%n clip(s) in filename order", "", backend.clips.length)
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        color: "#222329"
                        border.color: "#3a3b43"
                        radius: theme.radius
                        clip: true

                        Label {
                            anchors.centerIn: parent
                            width: parent.width - 32
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            color: "#bec0ca"
                            visible: backend.clips.length === 0
                            text: backend.folder === "" ? qsTr("Choose the folder containing your video clips.")
                                                          : qsTr("No supported videos found in this folder.")
                        }

                        ListView {
                            anchors.fill: parent
                            anchors.margins: 5
                            clip: true
                            model: backend.clips
                            ScrollBar.vertical: ScrollBar {}
                            delegate: Rectangle {
                                required property int index
                                required property string modelData
                                width: ListView.view.width
                                height: 36
                                color: index === backend.completed && backend.busy ? "#34353e"
                                      : index % 2 ? "#26272e" : "transparent"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 14
                                    spacing: 12
                                    Label {
                                        Layout.preferredWidth: 32
                                        color: theme.accent
                                        text: translator.language.length ? (index + 1).toLocaleString(Qt.locale(), 'f', 0) : ""
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: modelData
                                        elide: Text.ElideMiddle
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Label { text: qsTr("Speed") }
                        SpinBox {
                            id: speed
                            objectName: "speed"
                            from: 1
                            to: 120
                            value: 10
                            editable: true
                            enabled: !backend.busy
                            Accessible.name: qsTr("Speed")
                        }
                        Label { text: "×" }
                        Item { Layout.fillWidth: true }
                        ActionButton {
                            id: exportButton
                            objectName: "exportButton"
                            text: qsTr("Export MP4")
                            enabled: !backend.busy && backend.clips.length > 0
                            onClicked: backend.start(speed.value, "", false)
                        }
                    }

                }

                ColumnLayout {
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: videoPath
                            objectName: "videoPath"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Video file")
                            enabled: !backend.busy
                            selectByMouse: true
                            text: backend.video
                            onEditingFinished: if (text !== backend.video) backend.setVideo(text)
                        }
                        Button {
                            text: qsTr("Browse")
                            enabled: !backend.busy
                            onClicked: backend.chooseVideo()
                        }
                    }

                    RowLayout {
                        spacing: 12
                        Label { text: qsTr("Clip length") }
                        SpinBox {
                            id: clipMinutes
                            from: 1
                            to: 1440
                            value: 1
                            editable: true
                            enabled: !backend.busy
                            Accessible.name: qsTr("Clip length in minutes")
                        }
                        Label { text: qsTr("min") }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: "#bec0ca"
                        text: qsTr("Saves numbered MP4s next to the source video. The final clip can be shorter.")
                    }

                    Item { Layout.fillHeight: true }

                    ActionButton {
                        id: splitButton
                        objectName: "splitButton"
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("Split Video")
                        enabled: !backend.busy && backend.video !== ""
                        onClicked: backend.split(clipMinutes.value * 60)
                    }
                }

                ColumnLayout {
                    spacing: 14

                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: soundtrackPath
                            objectName: "soundtrackPath"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Video file")
                            enabled: !backend.busy
                            selectByMouse: true
                            text: backend.soundtrackVideo
                            onEditingFinished: if (text !== backend.soundtrackVideo) backend.setSoundtrackVideo(text)
                        }
                        Button {
                            text: qsTr("Browse")
                            enabled: !backend.busy
                            onClicked: backend.chooseSoundtrackVideo()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField {
                            id: musicPath
                            objectName: "musicPath"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Music file")
                            enabled: !backend.busy
                            selectByMouse: true
                            text: backend.music
                            onEditingFinished: if (text !== backend.music) backend.setMusic(text)
                        }
                        Button {
                            text: qsTr("Browse")
                            enabled: !backend.busy
                            onClicked: backend.chooseMusic()
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: "#bec0ca"
                        text: qsTr("Replaces the original audio and saves a new MP4. Music loops or trims to fit.")
                    }

                    Item { Layout.fillHeight: true }

                    ActionButton {
                        id: musicButton
                        objectName: "musicButton"
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("Add Music")
                        enabled: !backend.busy && backend.soundtrackVideo !== "" && backend.music !== ""
                        onClicked: backend.addMusic()
                    }
                }
            }

            ProgressBar {
                visible: backend.busy
                Layout.fillWidth: true
                to: Math.max(1, backend.clips.length)
                value: backend.completed
                indeterminate: window.splitMode || window.musicMode || backend.completed >= backend.clips.length
            }

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    color: backend.error ? "#ffb3ae" : "#bec0ca"
                    text: backend.error || (backend.busy
                        ? window.musicMode ? qsTr("Adding music…")
                        : window.splitMode ? qsTr("Splitting video…")
                        : (backend.completed < backend.clips.length
                           ? qsTr("Processing %1").arg(backend.clips[backend.completed])
                           : qsTr("Joining clips…"))
                        : window.outputForTab ? qsTr("Saved %1").arg(backend.output)
                        : (window.splitMode || window.musicMode) ? ""
                        : qsTr("Silent • 1080p • 30 fps"))
                }
                Button {
                    visible: backend.busy
                    text: qsTr("Cancel")
                    onClicked: backend.cancel()
                }
                Button {
                    visible: window.outputForTab
                    text: window.splitMode ? qsTr("Open clips folder") : qsTr("Play")
                    onClicked: backend.showOutput()
                }
            }
        }
    }

    component ActionButton: Button {
        id: action
        highlighted: true
        leftPadding: 18
        rightPadding: 18
        background: Rectangle {
            implicitHeight: 44
            radius: theme.radius
            color: action.enabled ? theme.accent : "#2c2d34"
            opacity: action.down ? 0.8 : 1
        }
        contentItem: Label {
            text: action.text
            font.weight: Font.DemiBold
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            color: action.enabled ? theme.accentForeground : "#a9aab2"
        }
    }
}
