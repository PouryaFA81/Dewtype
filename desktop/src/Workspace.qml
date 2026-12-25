import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: workspace
    visible: false
    transientParent: null
    property bool compactMode: true
    property int page: 0
    width: 460
    height: 580
    minimumWidth: 420
    minimumHeight: 390
    title: compactMode ? qsTr("Dewtype · Workspace") : qsTr("Dewtype · Full Workspace")
    flags: compactMode ? Qt.Dialog | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint : Qt.Window
    color: theme.light ? "#faf1e7" : "#000000"
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    readonly property color ink: theme.light ? "#252021" : "#f7f0e9"
    readonly property color muted: theme.light ? "#655658" : "#c4b6be"
    readonly property color plate: theme.light ? "#f1e4da" : "#18201e"
    readonly property color stroke: theme.light ? "#ccbfb7" : "#34403a"
    onClosing: function(event) {
        // The edge panel already keeps the process alive. On a standalone
        // desktop, hiding a busy or edited workspace protects the current job.
        if (!compactEdge && (files.active || dirty)) {
            event.accepted = false
            hide()
        }
    }
    property string saveFormat: "txt"
    property string pendingFormat: "txt"
    property bool timestamps: true
    property bool dirty: false
    property url pendingSource

    function openDictationSettings() { page = 1 }
    function openWorkspace() {
        if (!visible) page = 0
        show()
        requestActivate()
    }
    Timer {
        id: modeReveal
        interval: 120
        onTriggered: { workspace.show(); workspace.requestActivate() }
    }
    function toggleWindowMode() {
        const wasVisible = visible
        // Recreate only the platform surface, not the QML workspace or draft.
        if (wasVisible) hide()
        compactMode = !compactMode
        width = compactMode ? 460 : 780
        height = compactMode ? 580 : 630
        if (wasVisible) modeReveal.restart()
    }

    Popup {
        id: updateDialog
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape
        anchors.centerIn: parent
        width: Math.min(390, workspace.width - 40)
        padding: 20
        background: Rectangle {
            radius: 18
            color: theme.light ? "#f9f0e7" : "#111614"
            border.color: theme.light ? "#ded1c5" : "#34403a"
        }
        contentItem: ColumnLayout {
            spacing: 12
            Label {
                Layout.fillWidth: true
                text: qsTr("Desktop updates")
                color: workspace.ink
                font.pixelSize: 21
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                text: desktopUpdates.message
                color: workspace.ink
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                ActionButton {
                    text: qsTr("Open release page")
                    glyph: "export"
                    visible: desktopUpdates.releasePage.toString() !== ""
                    onClicked: Qt.openUrlExternally(desktopUpdates.releasePage)
                }
                ActionButton {
                    text: qsTr("Close")
                    highlighted: false
                    onClicked: updateDialog.close()
                }
            }
        }
    }


    Dialog {
        id: quitConfirm
        title: qsTr("Quit Dewtype?")
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            width: Math.min(workspace.width - 100, 330)
            wrapMode: Text.Wrap
            text: qsTr("The current transcript has unsaved edits. Export or keep a draft before quitting if you want to keep them.")
        }
        onAccepted: Qt.quit()
    }

    function openSource(file) {
        if (files.active) return
        if (dirty || paragraphs.count > 0) {
            pendingSource = file
            replace.open()
        } else {
            files.start(file, backend.language)
        }
    }

    Connections {
        target: picker
        function onOpened(path) { workspace.openSource(path) }
        function onSaved(path) {
            if (files.exportTo(path, workspace.pendingFormat, workspace.timestamps)) workspace.dirty = false
        }
    }
    Dialog {
        id: replace
        title: qsTr("Start a new transcript?")
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            text: qsTr("This replaces the transcript in the workspace. Export anything you want to keep first.")
            width: 310
            wrapMode: Text.Wrap
        }
        onAccepted: {
            files.start(workspace.pendingSource, backend.language)
            if (files.active) workspace.dirty = false
        }
    }
    Dialog {
        id: discard
        title: qsTr("Clear the transcript?")
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            text: qsTr("This removes the current workspace and its saved draft, but leaves the original recording untouched.")
            width: 310
            wrapMode: Text.Wrap
        }
        onAccepted: {
            files.clearDraft()
            if (files.state === "idle") workspace.dirty = false
        }
    }
    Dialog {
        id: textSettings
        objectName: "transcriptSettings"
        title: qsTr("Transcript settings")
        width: Math.min(workspace.width - 32, 460)
        height: Math.min(workspace.height - 28, 560)
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Close
        background: Rectangle {
            radius: 18
            color: workspace.plate
            border.color: workspace.stroke
        }
        Overlay.modal: Rectangle { color: "#80000000" }
        property int editIndex: -1
        property string problem: ""
        readonly property bool editingAllowed: !files.active && backend.state !== "listening" && backend.state !== "processing"

        function clearForm() {
            editIndex = -1
            phrase.clear()
            expansion.clear()
            problem = ""
        }
        onClosed: clearForm()
        contentItem: ScrollView {
            id: textScroll
            contentWidth: availableWidth
            contentHeight: textFields.implicitHeight + 8
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: contentHeight > availableHeight ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            ColumnLayout {
                id: textFields
                width: textScroll.availableWidth - 8
                spacing: 6
                CheckBox {
                    text: qsTr("Filter repeated and stray words")
                    checked: textPolicy.guardEnabled
                    enabled: textSettings.editingAllowed
                    onToggled: textPolicy.guardEnabled = checked
                }
                Label {
                    text: qsTr("Turn filtering off to keep mixed-script recognition. Changes apply to new transcripts.")
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                Label { text: qsTr("Dictation snippets"); font.bold: true }
                Label {
                    text: qsTr("A spoken phrase expands to your saved text. Snippets stay on this device and do not change file transcripts.")
                    wrapMode: Text.Wrap
                    Layout.fillWidth: true
                }
                ListView {
                    id: snippets
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(84, count * 40)
                    clip: true
                    model: textPolicy.snippets
                    ScrollBar.vertical: ScrollBar {}
                    delegate: RowLayout {
                        required property var modelData
                        required property int index
                        width: snippets.width - 14
                        height: 40
                        Label {
                            text: modelData.trigger
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }
                        ToolButton {
                            text: qsTr("Edit")
                            enabled: textSettings.editingAllowed
                            onClicked: {
                                textSettings.editIndex = index
                                phrase.text = modelData.trigger
                                expansion.text = modelData.expansion
                                phrase.forceActiveFocus()
                            }
                        }
                        ToolButton {
                            text: qsTr("Remove")
                            enabled: textSettings.editingAllowed
                            onClicked: {
                                textPolicy.removeSnippet(index)
                                textSettings.clearForm()
                            }
                        }
                    }
                }
                TextField {
                    id: phrase
                    placeholderText: qsTr("Spoken phrase")
                    Accessible.name: placeholderText
                    maximumLength: 80
                    Layout.fillWidth: true
                    enabled: textSettings.editingAllowed
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 62
                    TextArea {
                        id: expansion
                        placeholderText: qsTr("Expanded text")
                        Accessible.name: placeholderText
                        wrapMode: TextEdit.Wrap
                        enabled: textSettings.editingAllowed
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        visible: textSettings.problem.length > 0
                        text: textSettings.problem
                        wrapMode: Text.Wrap
                    }
                    Button {
                        text: textSettings.editIndex < 0 ? qsTr("Save snippet") : qsTr("Save changes")
                        enabled: textSettings.editingAllowed && phrase.text.trim().length > 0 && expansion.text.trim().length > 0
                        onClicked: {
                            if (textPolicy.saveSnippet(phrase.text, expansion.text, textSettings.editIndex))
                                textSettings.clearForm()
                            else
                                textSettings.problem = qsTr("Use a unique phrase and up to 1,024 characters. You can save up to 48 snippets.")
                        }
                    }
                    Button {
                        visible: textSettings.editIndex >= 0
                        text: qsTr("Cancel edit")
                        onClicked: textSettings.clearForm()
                    }
                }
            }
        }
    }
    Dialog {
        id: profileSettings
        objectName: "profileSettings"
        title: qsTr("Offline language profiles")
        modal: true
        anchors.centerIn: parent
        width: Math.min(workspace.width - 32, 460)
        standardButtons: Dialog.Close
        property int editIndex: -1
        property string problem: ""
        readonly property bool editingAllowed: !files.active && !packs.running &&
            backend.state !== "listening" && backend.state !== "processing"
        function resetForm() {
            editIndex = -1
            problem = ""
            profileName.clear()
            profileLanguage.currentIndex = profileLanguage.indexOfValue(backend.language)
        }
        onOpened: resetForm()
        ColumnLayout {
            width: profileSettings.availableWidth
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: qsTr("Save a language for quick reuse in dictation or files. Selecting a profile never starts recording or downloads a model.")
            }
            ListView {
                id: profilesList
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(104, count * 42)
                clip: true
                model: localProfiles.entries
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    required property int index
                    width: profilesList.width - 12
                    height: 42
                    Label { text: modelData.name; elide: Text.ElideRight; Layout.fillWidth: true }
                    ToolButton {
                        text: qsTr("Use")
                        Accessible.name: qsTr("Use %1").arg(modelData.name)
                        enabled: profileSettings.editingAllowed
                        onClicked: { backend.autoDetect = false; localProfiles.use(index); profileSettings.close() }
                    }
                    ToolButton {
                        text: qsTr("Edit")
                        Accessible.name: qsTr("Edit %1").arg(modelData.name)
                        enabled: profileSettings.editingAllowed
                        onClicked: {
                            profileSettings.editIndex = index
                            profileName.text = modelData.name
                            profileLanguage.currentIndex = profileLanguage.indexOfValue(modelData.language)
                            profileName.forceActiveFocus()
                        }
                    }
                    ToolButton {
                        text: qsTr("Remove")
                        Accessible.name: qsTr("Remove %1").arg(modelData.name)
                        enabled: profileSettings.editingAllowed
                        onClicked: { localProfiles.remove(index); profileSettings.resetForm() }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TextField {
                    id: profileName
                    placeholderText: qsTr("Profile name")
                    Accessible.name: placeholderText
                    maximumLength: 60
                    Layout.fillWidth: true
                    enabled: profileSettings.editingAllowed
                }
                ComboBox {
                    id: profileLanguage
                    Accessible.name: qsTr("Profile language")
                    model: languageOptions
                    textRole: "label"
                    valueRole: "code"
                    enabled: profileSettings.editingAllowed
                }
            }
            Label {
                text: profileSettings.problem
                visible: text.length > 0
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            RowLayout {
                Button {
                    text: profileSettings.editIndex < 0 ? qsTr("Save profile") : qsTr("Save changes")
                    enabled: profileSettings.editingAllowed && profileName.text.trim().length > 0
                    onClicked: {
                        if (localProfiles.save(profileName.text, profileLanguage.currentValue, profileSettings.editIndex))
                            profileSettings.resetForm()
                        else
                            profileSettings.problem = qsTr("Use a unique name. You can save up to 24 profiles.")
                    }
                }
                Button {
                    visible: profileSettings.editIndex >= 0
                    text: qsTr("Cancel edit")
                    onClicked: profileSettings.resetForm()
                }
            }
        }
    }
    Dialog {
        id: serverSettings
        objectName: "serverSettings"
        title: qsTr("Optional own server")
        modal: true
        anchors.centerIn: parent
        width: Math.min(workspace.width - 32, 510)
        height: Math.min(workspace.height - 28, 525)
        standardButtons: Dialog.Close
        readonly property bool editingAllowed: backend.state !== "listening" && backend.state !== "processing"
        onClosed: {
            serverAddress.clear(); serverModel.clear(); serverTerms.clear(); serverToken.clear()
            cleanupName.clear(); cleanOnServer.checked = false
        }
        contentItem: ScrollView {
            id: serverScroll
            clip: true
            contentWidth: availableWidth
            contentHeight: serverForm.implicitHeight + 8
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: contentHeight > availableHeight ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            ColumnLayout {
                id: serverForm
                width: serverScroll.availableWidth - 8
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: qsTr("Off by default. If enabled, new dictation audio and dictionary words are sent to this server after local speech detection. Imports stay offline. Closing Dewtype turns uploads off.")
                }
                Label {
                    Layout.fillWidth: true
                    visible: ownServer.enabled
                    wrapMode: Text.Wrap
                    text: qsTr("Enabled for this session: %1").arg(ownServer.address)
                }
                Button {
                    visible: ownServer.enabled
                    enabled: serverSettings.editingAllowed
                    text: qsTr("Stop sending audio")
                    onClicked: ownServer.disable()
                }
                TextField {
                    id: serverAddress
                    Layout.fillWidth: true
                    visible: !ownServer.enabled
                    enabled: serverSettings.editingAllowed
                    placeholderText: qsTr("Own-server HTTPS URL")
                    Accessible.name: placeholderText
                    inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText
                    maximumLength: 1024
                }
                TextField {
                    id: serverModel
                    Layout.fillWidth: true
                    visible: !ownServer.enabled
                    enabled: serverSettings.editingAllowed
                    placeholderText: qsTr("Speech model name")
                    Accessible.name: placeholderText
                    maximumLength: 128
                }
                TextField {
                    id: serverToken
                    Layout.fillWidth: true
                    visible: !ownServer.enabled
                    enabled: serverSettings.editingAllowed
                    placeholderText: qsTr("Bearer token (optional, not saved)")
                    Accessible.name: placeholderText
                    echoMode: TextInput.Password
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                    maximumLength: 2048
                }
                ScrollView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 56
                    visible: !ownServer.enabled
                    TextArea {
                        id: serverTerms
                        enabled: serverSettings.editingAllowed
                        placeholderText: qsTr("Dictionary, one word or phrase per line (optional)")
                        Accessible.name: placeholderText
                        wrapMode: TextEdit.Wrap
                    }
                }
                CheckBox {
                    id: cleanOnServer
                    visible: !ownServer.enabled
                    enabled: serverSettings.editingAllowed
                    text: qsTr("Send transcript for cleanup too")
                }
                TextField {
                    id: cleanupName
                    Layout.fillWidth: true
                    visible: !ownServer.enabled && cleanOnServer.checked
                    enabled: serverSettings.editingAllowed
                    placeholderText: qsTr("Cleanup model name on the same server")
                    Accessible.name: placeholderText
                    maximumLength: 128
                }
                Label {
                    Layout.fillWidth: true
                    visible: ownServer.problem.length > 0
                    text: ownServer.problem
                    wrapMode: Text.Wrap
                }
                ActionButton {
                    visible: !ownServer.enabled
                    enabled: serverSettings.editingAllowed && serverAddress.text.trim().length > 0 &&
                             serverModel.text.trim().length > 0 && serverTerms.length <= 4096 &&
                             (!cleanOnServer.checked || cleanupName.text.trim().length > 0)
                    text: qsTr("Enable audio upload for this session")
                    highlighted: true
                    onClicked: {
                        if (ownServer.enable(serverAddress.text, serverModel.text, serverTerms.text, serverToken.text,
                                             cleanOnServer.checked ? cleanupName.text : "")) {
                            serverToken.clear()
                            serverSettings.close()
                        }
                    }
                }
            }
        }
    }
    Dialog {
        id: historyDialog
        objectName: "historyDialog"
        title: qsTr("Local dictation history")
        modal: true
        anchors.centerIn: parent
        width: Math.min(workspace.width - 32, 560)
        height: Math.min(workspace.height - 28, 510)
        standardButtons: Dialog.Close
        ColumnLayout {
            anchors.fill: parent
            CheckBox {
                text: qsTr("Keep future dictations on this device")
                checked: dictationHistory.enabled
                onToggled: dictationHistory.enabled = checked
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: dictationHistory.problem || qsTr("Keeps up to 200 final dictations. Turning this off stops saving new entries; it does not erase old ones.")
            }
            ListView {
                id: savedDictations
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: dictationHistory.entries
                spacing: 6
                ScrollBar.vertical: ScrollBar {}
                delegate: ColumnLayout {
                    required property int index
                    required property var modelData
                    width: savedDictations.width - 16
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: new Date(modelData.timeMillis).toLocaleString()
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                        }
                        ToolButton { text: qsTr("Remove"); onClicked: dictationHistory.remove(index) }
                    }
                    TextArea {
                        Layout.fillWidth: true
                        text: modelData.text
                        readOnly: true
                        selectByMouse: true
                        wrapMode: TextEdit.Wrap
                    }
                }
                Label {
                    anchors.centerIn: parent
                    visible: savedDictations.count === 0
                    text: qsTr("No saved dictations")
                }
            }
            Button {
                text: qsTr("Clear all history")
                enabled: savedDictations.count > 0 || dictationHistory.problem.length > 0
                onClicked: clearDictations.open()
            }
        }
    }
    Dialog {
        id: clearDictations
        title: qsTr("Clear all saved dictations?")
        modal: true
        anchors.centerIn: parent
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            text: qsTr("This permanently removes the saved dictations from this device. File transcripts are not affected.")
            width: Math.min(workspace.width - 100, 330)
            wrapMode: Text.Wrap
        }
        onAccepted: dictationHistory.clear()
    }
    DropArea {
        id: dropTarget
        anchors.fill: parent
        enabled: !files.active && workspace.page === 0
        onDropped: function(drop) {
            if (drop.hasUrls && drop.urls.length === 1) {
                workspace.openSource(drop.urls[0])
                drop.acceptProposedAction()
            }
        }
    }

    ColumnLayout {
        anchors { fill: parent; margins: workspace.compactMode ? 16 : 22 }
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Image {
                source: "qrc:/dewtype.svg"
                Layout.preferredWidth: 34
                Layout.preferredHeight: 34
                Accessible.ignored: true
            }
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: brand.implicitHeight
                ColumnLayout {
                    id: brand
                    anchors.fill: parent
                    spacing: 0
                    Label { text: qsTr("Dewtype"); color: workspace.ink; font.pixelSize: 23; font.weight: Font.DemiBold }
                    Label { text: qsTr("Voice & transcripts"); color: workspace.muted; font.pixelSize: 12 }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: workspace.compactMode
                    cursorShape: Qt.SizeAllCursor
                    onPressed: workspace.startSystemMove()
                }
            }
            ToolButton {
                objectName: "workspaceModeButton"
                text: workspace.compactMode ? qsTr("Open as normal window") : qsTr("Open compact window")
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.text: text
                implicitWidth: 38
                implicitHeight: 38
                padding: 0
                contentItem: Item { DewIcon { anchors.centerIn: parent; width: 24; height: 24; name: workspace.compactMode ? "expand" : "compact"; ink: workspace.ink } }
                onClicked: workspace.toggleWindowMode()
            }
            ToolButton {
                text: qsTr("Dewtype settings")
                objectName: "workspaceSettingsButton"
                Accessible.name: text
                hoverEnabled: true
                ToolTip.visible: hovered && !preferences.visible
                ToolTip.text: text
                implicitWidth: 38
                implicitHeight: 38
                padding: 0
                background: Rectangle {
                    radius: 13
                    color: theme.light ? "#e9ddd3" : "#202624"
                    opacity: parent.hovered || parent.down || parent.visualFocus || preferences.visible ? 1 : 0.72
                    border.width: parent.visualFocus ? 1 : 0
                    border.color: theme.light ? "#1b7464" : "#8fe6d3"
                }
                contentItem: Item {
                    DewIcon { anchors.centerIn: parent; width: 24; height: 24; name: "sliders"; ink: workspace.ink }
                }
                onClicked: preferences.open()
                Menu {
                    id: preferences
                    width: Math.min(260, workspace.width - 32)
                    x: parent.width - width
                    y: parent.height + 4
                    background: Rectangle {
                        radius: 14
                        color: theme.light ? "#f9f0e7" : "#111614"
                        border.color: theme.light ? "#ded1c5" : "#34403a"
                    }
                    MenuItem { text: qsTr("Dictation"); onTriggered: workspace.openDictationSettings() }
                    MenuItem { text: qsTr("Offline language profiles"); onTriggered: profileSettings.open() }
                    MenuItem { text: qsTr("Transcript settings"); onTriggered: textSettings.open() }
                    MenuItem { text: qsTr("Optional own server"); onTriggered: serverSettings.open() }
                    MenuItem { text: qsTr("Local dictation history"); onTriggered: historyDialog.open() }
                    MenuSeparator {}
                    MenuItem {
                        text: qsTr("Check for updates")
                        enabled: !desktopUpdates.checking
                        onTriggered: { desktopUpdates.check(); updateDialog.open() }
                    }
                    MenuItem {
                        text: qsTr("Quit Dewtype")
                        enabled: !files.active && backend.state !== "listening" && backend.state !== "processing"
                        onTriggered: workspace.dirty ? quitConfirm.open() : Qt.quit()
                    }
                }
            }
            ToolButton {
                visible: workspace.compactMode
                text: qsTr("Hide workspace")
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.text: text
                implicitWidth: 38; implicitHeight: 38; padding: 0
                contentItem: Item { DewIcon { anchors.centerIn: parent; width: 24; height: 24; name: "close"; ink: workspace.ink } }
                onClicked: workspace.close()
            }
        }
        TabBar {
            id: modes
            objectName: "workspaceModes"
            Layout.fillWidth: true
            currentIndex: workspace.page
            background: Rectangle { radius: 17; color: workspace.plate }
            onCurrentIndexChanged: if (currentIndex >= 0 && currentIndex !== workspace.page) workspace.page = currentIndex
            TabButton { text: qsTr("File transcription"); onClicked: workspace.page = 0 }
            TabButton { text: qsTr("Dictation"); onClicked: workspace.page = 1 }
        }
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: workspace.page
            ColumnLayout {
                spacing: 10
                Label {
                    text: qsTr("Audio & video")
                    color: workspace.ink
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
                RowLayout {
                    Layout.fillWidth: true
                    ComboBox {
                        Layout.fillWidth: true
                        model: languageOptions
                        textRole: "label"
                        valueRole: "code"
                        currentIndex: backend.languageIndex
                        enabled: !files.active && !packs.running && backend.state !== "listening" && backend.state !== "processing"
                        onActivated: backend.language = currentValue
                        Accessible.name: qsTr("Transcription language")
                    }
                    ActionButton {
                        text: files.active ? qsTr("Cancel") : qsTr("Open file")
                        glyph: files.active ? "stop" : "folder"
                        enabled: !picker.busy
                        onClicked: files.active ? files.cancel() : picker.openMedia()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: files.sourceName.length > 0
                    Label {
                        text: files.sourceName
                        Layout.fillWidth: true
                        color: workspace.muted
                        elide: Text.ElideMiddle
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    CheckBox {
                        text: qsTr("Keep draft locally")
                        checked: files.keepDraft
                        onToggled: files.keepDraft = checked
                    }
                    Button { text: qsTr("Resume"); visible: files.resumable; onClicked: files.resume() }
                    Button {
                        text: qsTr("Clear")
                        visible: files.sourceName.length > 0
                        enabled: !files.active
                        onClicked: discard.open()
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 92
                    radius: 20
                    color: workspace.plate
                    border.width: 1
                    border.color: dropTarget.containsDrag ? theme.accent : workspace.stroke

                    Loader {
                        anchors.centerIn: parent
                        active: paragraphs.count === 0
                        width: Math.min(parent.width - 32, 330)
                        sourceComponent: ColumnLayout {
                            spacing: 8
                            Label {
                                text: files.sourceName.length ? files.sourceName : qsTr("Bring a recording")
                                color: workspace.ink
                                font.pixelSize: 22
                                horizontalAlignment: Qt.AlignHCenter
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                            Label {
                                text: files.sourceName.length ? files.message : qsTr("Drop an audio or video file here, or choose Open file.")
                                wrapMode: Text.Wrap
                                Layout.fillWidth: true
                                horizontalAlignment: Qt.AlignHCenter
                                color: workspace.muted
                            }
                            ProgressBar { visible: files.active; indeterminate: true; Layout.fillWidth: true }
                        }
                    }

                    ListView {
                        id: paragraphs
                        anchors { fill: parent; margins: 12 }
                        clip: true
                        spacing: 9
                        model: files.paragraphs
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}
                        delegate: ColumnLayout {
                            id: row
                            required property int index
                            required property string stamp
                            required property string content
                            width: ListView.view.width - 14
                            spacing: 0
                            Label { text: row.stamp; color: workspace.muted; font.pixelSize: 12; leftPadding: 10 }
                            TextArea {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(54, contentHeight + topPadding + bottomPadding)
                                text: row.content
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                color: workspace.ink
                                Accessible.name: qsTr("Transcript at %1").arg(row.stamp)
                                onTextChanged: if (activeFocus && text !== row.content) {
                                    files.paragraphs.edit(row.index, text)
                                    workspace.dirty = true
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: picker.error.length > 0 || files.sourceName.length > 0
                    Label {
                        text: picker.error.length ? picker.error : files.message
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                        color: workspace.muted
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    CheckBox { text: qsTr("Timestamps"); checked: true; onToggled: workspace.timestamps = checked }
                    ComboBox {
                        id: format
                        Layout.fillWidth: true
                        model: [qsTr("Text"), qsTr("Markdown"), qsTr("Word")]
                        enabled: !picker.busy
                        onActivated: workspace.saveFormat = ["txt", "md", "docx"][currentIndex]
                        Accessible.name: qsTr("Export format")
                    }
                    ActionButton {
                        text: qsTr("Export")
                        highlighted: false
                        glyph: "export"
                        enabled: !files.active && paragraphs.count > 0 && !picker.busy
                        onClicked: { workspace.pendingFormat = workspace.saveFormat; picker.saveTranscript(workspace.pendingFormat) }
                    }
                }
            }
            ScrollView {
                id: dictationScroll
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    id: dictationFields
                    width: dictationScroll.availableWidth - 8
                    height: Math.max(implicitHeight, dictationScroll.availableHeight)
                    spacing: 8
                    Label { text: qsTr("Dictation"); color: workspace.ink; font.pixelSize: 24; font.weight: Font.DemiBold }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: workspace.muted
                        text: compositorShortcuts
                              ? qsTr("Hold Right Super to talk. Right Super + Space starts or stops dictation.")
                              : qsTr("Choose a language for offline dictation.")
                    }
                    ComboBox {
                        Layout.fillWidth: true
                        model: [{code: "auto", label: qsTr("Auto: English / Persian")}].concat(Array.from(languageOptions))
                        textRole: "label"
                        valueRole: "code"
                        currentIndex: backend.autoDetect ? 0 : backend.languageIndex + 1
                        enabled: !packs.running && backend.state !== "listening" && backend.state !== "processing"
                        Accessible.name: qsTr("Dictation language")
                        onActivated: {
                            backend.autoDetect = currentValue === "auto"
                            if (!backend.autoDetect) backend.language = currentValue
                        }
                    }
                    RowLayout {
                        visible: globalShortcut.available
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: globalShortcut.status || qsTr("Enable the system-wide hold shortcut.")
                        }
                        Button {
                            text: globalShortcut.pending ? qsTr("Cancel") : globalShortcut.registered ? qsTr("Turn off") : qsTr("Enable")
                            enabled: backend.state !== "listening" && backend.state !== "processing"
                            onClicked: globalShortcut.toggle()
                        }
                    }
                    CheckBox {
                        visible: compositorShortcuts
                        text: qsTr("Paste after dictating with a shortcut")
                        checked: backend.autoPaste
                        onToggled: backend.autoPaste = checked
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: packs.problem || (packs.running ? qsTr("Downloading verified models…") : backend.message)
                    }
                    RowLayout {
                        ActionButton {
                            glyph: backend.state === "listening" ? "stop" : "wave"
                            text: packs.running ? qsTr("Cancel download") : !packs.installed ? qsTr("Download")
                                : backend.state === "listening" ? qsTr("Finish") : qsTr("Start")
                            enabled: backend.state !== "processing"
                            onClicked: {
                                if (packs.running) packs.cancel()
                                else if (!packs.installed) packs.download()
                                else if (backend.state === "listening") backend.finish()
                                else backend.begin()
                            }
                        }
                        ActionButton {
                            text: qsTr("Copy text")
                            glyph: "copy"
                            highlighted: false
                            enabled: backend.transcript.length > 0
                            onClicked: backend.copy()
                        }
                    }
                    Label { text: qsTr("Latest dictation"); color: workspace.ink; font.bold: true }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.minimumHeight: 86
                        Layout.preferredHeight: 86
                        Layout.fillHeight: true
                        TextArea {
                            readOnly: true
                            wrapMode: TextEdit.Wrap
                            placeholderText: qsTr("Your latest transcript")
                            text: backend.transcript
                        }
                    }
                }
            }
        }
    }
}
