pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "modernNavigationRoot"

    // qmllint disable unqualified
    readonly property bool darkMode: workspace ? workspace.darkTheme : false
    readonly property string themeMode: workspace ? workspace.themeMode : "system"
    readonly property var themeTokens: workspace && workspace.themeTokens ? workspace.themeTokens : ({})
    readonly property var savedSessions: workspace ? workspace.savedSessionEntries : []
    readonly property var autoSavedSessions: workspace ? workspace.savedEntries : []
    readonly property string versionText: applicationVersion + " · 会话主页"
    readonly property string shortVersion: applicationVersion
    // qmllint enable unqualified

    function tok(name, fallback) {
        return themeTokens && themeTokens[name] !== undefined ? themeTokens[name] : fallback
    }

    function toIconHex(c) {
        const s = String(c)
        if (s.startsWith("#"))
            return s.length === 9 ? s.substring(3) : s.substring(1)
        return s
    }

    // Authentic Apple macOS hierarchy: soft sidebar + canvas backdrop + crisp elevated cards
    readonly property color bgCanvas: tok("canvas", "transparent")
    readonly property color bgRail: tok("sidebar", tok("canvas", "transparent"))
    readonly property color bgCard: tok("surface", "transparent")
    readonly property color bgCardHover: tok("cardHover", "transparent")
    readonly property color cardShadow: tok("cardShadow", "transparent")
    readonly property color bgSubtle: tok("segmentedTrack", tok("sunken", "transparent"))
    readonly property color bgPillActive: tok("accentSoft", "transparent")
    readonly property color borderHairline: tok("border", "transparent")
    readonly property color borderControl: tok("borderStrong", "transparent")
    readonly property color textPrimary: tok("textPrimary", "transparent")
    readonly property color textSecondary: tok("textSecondary", "transparent")
    readonly property color textMuted: tok("textMuted", "transparent")
    readonly property color accent: tok("accent", "transparent")
    readonly property color accentFill: tok("accentFill", "transparent")
    readonly property color accentFillHover: tok("accentHover", "transparent")
    readonly property color accentForeground: tok("accentForeground", "white")
    readonly property color dangerText: tok("dangerText", "transparent")
    readonly property color dangerBorder: tok("dangerBorder", "transparent")
    readonly property color dangerBgHover: tok("dangerSoft", "transparent")
    readonly property string iconHex: toIconHex(textPrimary)
    readonly property string iconMutedHex: toIconHex(textMuted)
    readonly property string iconSecondaryHex: toIconHex(textSecondary)
    readonly property string iconAccentHex: toIconHex(accent)

    color: bgCanvas
    focus: true

    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

    Keys.onPressed: event => {
        if ((event.key === Qt.Key_F && (event.modifiers & Qt.ControlModifier))
                || event.matches(StandardKey.Find)) {
            sessionRail.focusSearch()
            event.accepted = true
        } else if (event.key === Qt.Key_Escape && root.sessionSearchText.length > 0) {
            root.sessionSearchText = ""
            event.accepted = true
        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                   && root.hasSelectedSession) {
            root.openSelectedHomeSession()
            event.accepted = true
        }
    }

    readonly property int workflowCount: workflows.length
    readonly property string workflowIds: "binary,folder,foldersync,text,merge,foldermerge,image,archive,table,executable,media,registry"
    property string sessionSearchText: ""
    property string selectedFolderFilter: ""
    property var collapsedFolders: ({})
    readonly property var savedFolders: {
        let seen = Object.create(null)
        let out = []
        for (let i = 0; i < savedSessions.length; ++i) {
            const f = savedSessions[i].folder ? String(savedSessions[i].folder) : "默认"
            if (!seen[f]) {
                seen[f] = true
                out.push(f)
            }
        }
        return out
    }
    readonly property var filteredSavedSessions: savedSessions.filter(
        entry => root.sessionMatches(entry)
                 && (root.selectedFolderFilter.length === 0
                     || (entry.folder ? String(entry.folder) : "默认") === root.selectedFolderFilter
                     || (entry.folder ? String(entry.folder) : "默认").indexOf(root.selectedFolderFilter + "/") === 0))
    readonly property var savedSessionTreeRows: {
        const list = root.filteredSavedSessions
        const searching = root.sessionSearchText.trim().length > 0
        const rows = []
        let flatIdx = 0

        const pinned = list.filter(e => Boolean(e.pinned))
        if (pinned.length > 0) {
            rows.push({ kind: "section", label: "已置顶", count: pinned.length, depth: 0, path: "__pinned__" })
            for (let i = 0; i < pinned.length; ++i) {
                rows.push({ kind: "session", entry: pinned[i], depth: 0, flatIndex: flatIdx++, pinnedRow: true })
            }
        }

        const rootNode = { name: "", path: "", children: Object.create(null), order: [], sessions: [] }
        for (let i = 0; i < list.length; ++i) {
            const e = list[i]
            const folderPath = e.folder ? String(e.folder) : "默认"
            const parts = folderPath.split("/").filter(p => p.length > 0)
            let cur = rootNode
            let acc = ""
            for (let d = 0; d < parts.length; ++d) {
                const seg = parts[d]
                acc = acc.length > 0 ? (acc + "/" + seg) : seg
                if (!cur.children[seg]) {
                    cur.children[seg] = { name: seg, path: acc, children: Object.create(null), order: [], sessions: [] }
                    cur.order.push(seg)
                }
                cur = cur.children[seg]
            }
            cur.sessions.push(e)
        }

        const singleDefault = rootNode.order.length === 1 && rootNode.order[0] === "默认"
            && rootNode.children["默认"].order.length === 0
        function countSubtree(node) {
            let n = node.sessions.length
            for (let i = 0; i < node.order.length; ++i) {
                n += countSubtree(node.children[node.order[i]])
            }
            return n
        }
        function emitNode(node, depth) {
            const sorted = node.order.slice().sort((a, b) => a.localeCompare(b))
            for (let i = 0; i < sorted.length; ++i) {
                const child = node.children[sorted[i]]
                const collapsed = !searching && Boolean(root.collapsedFolders[child.path])
                const cnt = countSubtree(child)
                if (!singleDefault) {
                    rows.push({ kind: "folder", name: child.name, path: child.path,
                                depth: depth, count: cnt, expanded: !collapsed })
                }
                if (!collapsed) {
                    emitNode(child, singleDefault ? depth : (depth + 1))
                    for (let j = 0; j < child.sessions.length; ++j) {
                        rows.push({ kind: "session", entry: child.sessions[j],
                                    depth: singleDefault ? depth : (depth + 1),
                                    flatIndex: flatIdx++, pinnedRow: false })
                    }
                }
            }
        }
        emitNode(rootNode, 0)
        return rows
    }
    readonly property var filteredAutoSavedSessions: autoSavedSessions.filter(
        entry => root.sessionMatches(entry))
    readonly property int totalSavedSessionCount: savedSessions.length
    readonly property int totalAutoSavedSessionCount: autoSavedSessions.length
    readonly property int savedSessionCount: filteredSavedSessions.length
    readonly property int autoSavedSessionCount: filteredAutoSavedSessions.length
    property string selectedSessionGroup: autoSavedSessionCount > 0
        ? "auto" : (savedSessionCount > 0 ? "saved" : "")
    property int selectedSessionIndex: 0
    readonly property var selectedSessionEntry: selectedSessionGroup === "auto"
        && selectedSessionIndex >= 0 && selectedSessionIndex < autoSavedSessionCount
        ? filteredAutoSavedSessions[selectedSessionIndex]
        : (selectedSessionGroup === "saved"
           && selectedSessionIndex >= 0 && selectedSessionIndex < savedSessionCount
           ? filteredSavedSessions[selectedSessionIndex] : null)
    readonly property bool hasSelectedSession: selectedSessionEntry !== null
    onSessionSearchTextChanged: {
        selectedSessionGroup = autoSavedSessionCount > 0
            ? "auto" : (savedSessionCount > 0 ? "saved" : "")
        selectedSessionIndex = 0
    }
    signal workflowActivated(string workflowId)

    function activateWorkflow(workflowId) {
        workflowActivated(workflowId)
        // qmllint disable unqualified
        workspace.launchWorkflow(workflowId)
        // qmllint enable unqualified
    }

    function openDroppedUrls(urls) {
        // qmllint disable unqualified
        workspace.openDroppedUrls(urls)
        // qmllint enable unqualified
    }

    function openHomeSession(group, index) {
        // qmllint disable unqualified
        workspace.openHomeSession(group, index)
        // qmllint enable unqualified
    }

    function openSelectedHomeSession() {
        const entry = root.selectedSessionEntry
        if (!entry || !entry.available)
            return
        root.openHomeSession(root.selectedSessionGroup, entry.sourceIndex)
    }

    function editHomeSession(group, index) {
        // qmllint disable unqualified
        workspace.editHomeSession(group, index)
        // qmllint enable unqualified
    }

    function renameHomeSession(index, title) {
        // qmllint disable unqualified
        workspace.renameHomeSession(index, title)
        // qmllint enable unqualified
    }

    function promptHomeSessionFolder(index) {
        // qmllint disable unqualified
        workspace.promptHomeSessionFolder(index)
        // qmllint enable unqualified
    }

    function togglePinHomeSession(index) {
        // qmllint disable unqualified
        workspace.togglePinHomeSession(index)
        // qmllint enable unqualified
    }

    function openHomeSessionFolder(folderPath) {
        // qmllint disable unqualified
        workspace.openHomeSessionFolder(folderPath)
        // qmllint enable unqualified
    }

    function toggleFolderExpanded(folderPath) {
        const next = Object.assign({}, collapsedFolders)
        next[folderPath] = !next[folderPath]
        collapsedFolders = next
    }

    function removeHomeSession(index) {
        // qmllint disable unqualified
        workspace.removeHomeSession(index)
        // qmllint enable unqualified
    }

    function lockHome(index, locked) {
        // qmllint disable unqualified
        workspace.lockHome(index, locked)
        // qmllint enable unqualified
    }

    function setTheme(mode) {
        // qmllint disable unqualified
        if (workspace) workspace.setThemeMode(mode)
        // qmllint enable unqualified
    }

    function openCmdPalette() {
        // qmllint disable unqualified
        if (workspace) workspace.openCmdPalette()
        // qmllint enable unqualified
    }

    function sessionMatches(entry) {
        const needle = sessionSearchText.trim().toLocaleLowerCase()
        if (needle.length === 0)
            return true
        const haystack = (entry.title + " " + entry.type + " "
                          + (entry.folder ? String(entry.folder) : "") + " "
                          + entry.leftPath + " " + entry.rightPath)
            .toLocaleLowerCase()
        return haystack.indexOf(needle) >= 0
    }

    function selectHomeSession(group, index) {
        selectedSessionGroup = group
        selectedSessionIndex = index
    }

    function iconUrl(name, hex) {
        return "image://themeicon/" + name + "/" + hex
    }

    // Restrained Apple monochrome palette (no 12-color rainbow box wall)
    readonly property var workflows: [
        { id: "binary", icon: "binary", title: "二进制比较", description: "64 位流式 Hex 编辑" },
        { id: "folder", icon: "foldercompare", title: "文件夹比较", description: "目录对比、过滤与快照" },
        { id: "foldersync", icon: "sync", title: "文件夹同步", description: "双向/镜像同步预览、冲突裁决与覆盖前备份" },
        { id: "text", icon: "text", title: "文本比较", description: "行词差异与语法高亮" },
        { id: "merge", icon: "merge", title: "三方文本合并", description: "基于基准文件解决左右冲突并输出" },
        { id: "foldermerge", icon: "foldermerge", title: "三方文件夹合并", description: "分析三方目录差异并安全输出" },
        { id: "image", icon: "image", title: "图像比较", description: "并排热力图、卷帘滑块与洋葱皮" },
        { id: "archive", icon: "archive", title: "压缩包比较", description: "比对 ZIP/TAR/GZ/7z/RAR 条目与下钻内容比较" },
        { id: "table", icon: "table", title: "表格比较", description: "CSV / XLSX / SQLite 比对" },
        { id: "executable", icon: "executable", title: "EXE / DLL 信息", description: "比对 PE 架构与版本资源元数据" },
        { id: "media", icon: "media", title: "媒体标签", description: "比对音视频编码参数与元数据标签" },
        { id: "registry", icon: "registry", title: "注册表导出", description: "比对两个 .reg 文件的键、值与数据" }
    ]

    RowLayout {
        anchors.fill: parent
        spacing: 0

        HomeSessionRail {
            id: sessionRail
            Layout.preferredWidth: Math.max(232, Math.min(272, root.width * 0.23))
            bgRail: root.bgRail
            bgSubtle: root.bgSubtle
            bgPillActive: root.bgPillActive
            borderHairline: root.borderHairline
            textPrimary: root.textPrimary
            textSecondary: root.textSecondary
            textMuted: root.textMuted
            accent: root.accent
            iconMutedHex: root.iconMutedHex

            sessionSearchText: root.sessionSearchText
            selectedFolderFilter: root.selectedFolderFilter
            savedFolders: root.savedFolders
            filteredAutoSavedSessions: root.filteredAutoSavedSessions
            filteredSavedSessions: root.filteredSavedSessions
            savedSessionTreeRows: root.savedSessionTreeRows
            totalAutoSavedSessionCount: root.totalAutoSavedSessionCount
            totalSavedSessionCount: root.totalSavedSessionCount
            autoSavedSessionCount: root.autoSavedSessionCount
            savedSessionCount: root.savedSessionCount
            selectedSessionGroup: root.selectedSessionGroup
            selectedSessionIndex: root.selectedSessionIndex
            selectedSessionEntry: root.selectedSessionEntry

            onSearchTextEdited: text => root.sessionSearchText = text
            onFolderFilterSelected: folder => root.selectedFolderFilter = folder
            onFolderExpandedToggled: path => root.toggleFolderExpanded(path)
            onFolderBatchOpenRequested: path => root.openHomeSessionFolder(path)
            onSessionSelected: (group, idx) => root.selectHomeSession(group, idx)
            onSessionOpened: (group, sourceIndex) => root.openHomeSession(group, sourceIndex)
            onOpenSelectedRequested: root.openSelectedHomeSession()
            onPinSessionRequested: sourceIndex => root.togglePinHomeSession(sourceIndex)
            onAssignFolderRequested: sourceIndex => root.promptHomeSessionFolder(sourceIndex)
            onUtilityActivated: workflowId => root.activateWorkflow(workflowId)
        }

        Rectangle {
            id: homePrimaryArea
            objectName: "homePrimaryArea"
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: root.bgCanvas

            Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

            ScrollView {
                anchors.fill: parent
                clip: true
                contentWidth: availableWidth

                Item {
                    width: parent.width
                    implicitHeight: centeredCol.implicitHeight + 36

                    ColumnLayout {
                        id: centeredCol
                        width: Math.min(parent.width - 48, 980)
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: parent.top
                        anchors.topMargin: 22
                        spacing: 18

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            Image {
                                objectName: "brandIcon"
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                source: "qrc:/app/app_icon_1024.png"
                                sourceSize.width: 64
                                sourceSize.height: 64
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                mipmap: true
                            }

                            ColumnLayout {
                                spacing: 2
                                RowLayout {
                                    spacing: 8
                                    Label {
                                        text: "开始新的比较"
                                        color: root.textPrimary
                                        font.pixelSize: 22
                                        font.weight: Font.DemiBold
                                    }

                                    Rectangle {
                                        Layout.preferredHeight: 20
                                        Layout.preferredWidth: versionPillLabel.implicitWidth + 14
                                        radius: 10
                                        color: root.bgSubtle

                                        Label {
                                            id: versionPillLabel
                                            anchors.centerIn: parent
                                            text: root.shortVersion
                                            color: root.textSecondary
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                        }
                                    }
                                }
                                Label {
                                    text: "选择比较类型、拖入文件，或从左侧继续最近会话"
                                    color: root.textSecondary
                                    font.pixelSize: 12
                                }
                            }

                            Item { Layout.fillWidth: true }

                            Button {
                                id: clipboardCompareBtn
                                objectName: "homeClipboardCompareButton"
                                Layout.preferredHeight: 32
                                implicitWidth: clipBtnContent.implicitWidth + 20
                                activeFocusOnTab: true
                                Accessible.name: "剪贴板比较"
                                ToolTip.visible: hovered
                                ToolTip.text: "新建剪贴板文本比较，粘贴两段文本即时对比 (Ctrl+Shift+C)"
                                onClicked: root.activateWorkflow("clipboard")

                                background: Rectangle {
                                    radius: 8
                                    color: clipboardCompareBtn.hovered ? root.bgPillActive : root.bgCard
                                    border.width: 1
                                    border.color: clipboardCompareBtn.hovered ? root.accent : root.borderHairline
                                    Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                    Behavior on border.color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                }
                                contentItem: RowLayout {
                                    id: clipBtnContent
                                    spacing: 6
                                    Image {
                                        Layout.preferredWidth: 14
                                        Layout.preferredHeight: 14
                                        source: root.iconUrl(
                                            "clipboard",
                                            clipboardCompareBtn.hovered ? root.iconAccentHex : root.iconHex)
                                        sourceSize.width: 28
                                        sourceSize.height: 28
                                        smooth: true
                                    }
                                    Label {
                                        text: "剪贴板比较"
                                        color: clipboardCompareBtn.hovered ? root.accent : root.textPrimary
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                }
                            }

                            // Recessed Apple segmented theme switcher (elevated card thumb)
                            Rectangle {
                                objectName: "themeModeSwitcher"
                                Layout.preferredHeight: 32
                                Layout.preferredWidth: themeRow.implicitWidth + 6
                                radius: 9
                                color: root.darkMode ? root.tok("sunken", "#141416") : root.bgSubtle
                                border.width: root.darkMode ? 1 : 0
                                border.color: root.borderHairline

                                RowLayout {
                                    id: themeRow
                                    anchors.centerIn: parent
                                    spacing: 2

                                    Repeater {
                                        model: [
                                            { mode: "system", icon: "monitor", label: "系统", tip: "跟随 Windows 系统浅/深主题" },
                                            { mode: "light", icon: "sun", label: "浅色", tip: "切换到现代浅色主题" },
                                            { mode: "dark", icon: "moon", label: "深色", tip: "切换到现代深色主题" }
                                        ]

                                        delegate: Button {
                                            id: themeBtn
                                            required property var modelData
                                            readonly property bool active: root.themeMode === modelData.mode
                                            objectName: "themeMode_" + modelData.mode
                                            Layout.preferredHeight: 26
                                            implicitWidth: themeBtnContent.implicitWidth + 14
                                            activeFocusOnTab: true
                                            Accessible.name: modelData.tip
                                            ToolTip.visible: hovered
                                            ToolTip.text: modelData.tip
                                            onClicked: root.setTheme(modelData.mode)

                                            background: Rectangle {
                                                radius: 7
                                                color: themeBtn.active
                                                    ? (root.darkMode ? root.tok("elevated", "#3A3A3C") : root.bgCard)
                                                    : (themeBtn.hovered ? root.bgCardHover : "transparent")
                                                border.width: themeBtn.active ? 1 : 0
                                                border.color: root.darkMode ? root.borderControl : root.borderHairline
                                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                            }
                                            contentItem: RowLayout {
                                                id: themeBtnContent
                                                spacing: 4
                                                Image {
                                                    Layout.preferredWidth: 12
                                                    Layout.preferredHeight: 12
                                                    source: root.iconUrl(
                                                        themeBtn.modelData.icon,
                                                        themeBtn.active ? root.iconAccentHex : (root.darkMode ? root.iconHex : root.iconSecondaryHex))
                                                    sourceSize.width: 24
                                                    sourceSize.height: 24
                                                    smooth: true
                                                }
                                                Label {
                                                    text: themeBtn.modelData.label
                                                    color: themeBtn.active ? root.textPrimary : (root.darkMode ? root.tok("textPrimary", "#F5F5F7") : root.textSecondary)
                                                    opacity: themeBtn.active ? 1.0 : (root.darkMode ? 0.72 : 1.0)
                                                    font.pixelSize: 11
                                                    font.weight: themeBtn.active ? Font.DemiBold : Font.Normal
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        HomeDropZone {
                            bgCard: root.bgCard
                            bgPillActive: root.bgPillActive
                            borderControl: root.borderControl
                            accent: root.accent
                            accentFill: root.accentFill
                            accentFillHover: root.accentFillHover
                            accentForeground: root.accentForeground
                            textPrimary: root.textPrimary
                            textSecondary: root.textSecondary
                            iconAccentHex: root.iconAccentHex
                            onUrlsDropped: urls => root.openDroppedUrls(urls)
                            onQuickStartRequested: root.openCmdPalette()
                        }

                        // 4 core workflows in spacious vertical Apple cards
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Label {
                                text: "常用比较"
                                color: root.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                            GridLayout {
                                objectName: "homePrimaryActions"
                                Layout.fillWidth: true
                                columns: centeredCol.width >= 580 ? 4 : 2
                                columnSpacing: 12
                                rowSpacing: 12

                                Repeater {
                                    model: [
                                        root.workflows[3],
                                        root.workflows[0],
                                        root.workflows[1],
                                        root.workflows[8]
                                    ]

                                    delegate: Button {
                                        id: primaryCard
                                        required property var modelData
                                        objectName: "homePrimaryAction_" + modelData.id
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 114
                                        activeFocusOnTab: true
                                        Accessible.name: "打开" + modelData.title
                                        onClicked: root.activateWorkflow(modelData.id)
                                        Keys.onPressed: event => {
                                            if (event.key === Qt.Key_Return
                                                    || event.key === Qt.Key_Enter
                                                    || event.key === Qt.Key_Space) {
                                                root.activateWorkflow(modelData.id)
                                                event.accepted = true
                                            }
                                        }

                                        background: Item {
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.topMargin: 2
                                                anchors.bottomMargin: -1
                                                radius: 13
                                                color: root.cardShadow
                                            }
                                            Rectangle {
                                                anchors.fill: parent
                                                radius: 13
                                                color: primaryCard.down
                                                    ? root.bgPillActive
                                                    : (primaryCard.hovered ? root.bgCardHover : root.bgCard)
                                                border.width: 1
                                                border.color: primaryCard.hovered || primaryCard.activeFocus
                                                    ? root.accent
                                                    : root.borderHairline
                                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                                Behavior on border.color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                                            }
                                        }

                                        contentItem: ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 14
                                            spacing: 8

                                            Rectangle {
                                                Layout.preferredWidth: 38
                                                Layout.preferredHeight: 38
                                                radius: 10
                                                color: root.bgPillActive

                                                Image {
                                                    anchors.centerIn: parent
                                                    width: 19
                                                    height: 19
                                                    source: root.iconUrl(primaryCard.modelData.icon, root.iconAccentHex)
                                                    sourceSize.width: 38
                                                    sourceSize.height: 38
                                                    smooth: true
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 3
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: primaryCard.modelData.title
                                                    color: root.textPrimary
                                                    font.pixelSize: 14
                                                    font.weight: Font.DemiBold
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: primaryCard.modelData.description
                                                    color: root.textSecondary
                                                    font.pixelSize: 11
                                                    elide: Text.ElideRight
                                                }
                                            }
                                            Item { Layout.fillHeight: true }
                                        }
                                    }
                                }
                            }
                        }

                        // 8 secondary & merge tools inside one Unified 4×2 hairline-divided panel
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Label {
                                text: "更多比较与合并工具"
                                color: root.textSecondary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: startGrid.implicitHeight + 2
                                radius: 12
                                color: root.bgCard
                                border.width: 1
                                border.color: root.borderHairline
                                clip: true

                                readonly property int gridCols: centeredCol.width >= 580 ? 4 : (centeredCol.width >= 440 ? 3 : 2)

                                GridLayout {
                                    id: startGrid
                                    objectName: "homeStartList"
                                    anchors.fill: parent
                                    anchors.margins: 1
                                    columns: parent.gridCols
                                    columnSpacing: 0
                                    rowSpacing: 0

                                    Repeater {
                                        model: [
                                            root.workflows[2],
                                            root.workflows[4],
                                            root.workflows[5],
                                            root.workflows[6],
                                            root.workflows[7],
                                            root.workflows[9],
                                            root.workflows[10],
                                            root.workflows[11]
                                        ]

                                        delegate: Button {
                                            id: sessionButton
                                            required property int index
                                            required property var modelData
                                            objectName: "workflowCard_" + modelData.id
                                            readonly property int cols: startGrid.columns
                                            readonly property bool isRightEdge: (index % cols) === (cols - 1)
                                            readonly property bool isBottomRow: index >= (8 - cols)
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 42
                                            activeFocusOnTab: true
                                            Accessible.name: "新建" + modelData.title + "会话"
                                            ToolTip.visible: hovered
                                            ToolTip.text: modelData.description
                                            onClicked: root.activateWorkflow(modelData.id)
                                            Keys.onPressed: event => {
                                                if (event.key === Qt.Key_Return
                                                        || event.key === Qt.Key_Enter
                                                        || event.key === Qt.Key_Space) {
                                                    root.activateWorkflow(modelData.id)
                                                    event.accepted = true
                                                }
                                            }

                                            background: Rectangle {
                                                color: sessionButton.down
                                                    ? root.bgPillActive
                                                    : (sessionButton.hovered ? root.bgCardHover : "transparent")
                                                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }

                                                Rectangle {
                                                    visible: !sessionButton.isRightEdge
                                                    anchors.top: parent.top
                                                    anchors.bottom: parent.bottom
                                                    anchors.right: parent.right
                                                    width: 1
                                                    color: root.borderHairline
                                                }
                                                Rectangle {
                                                    visible: !sessionButton.isBottomRow
                                                    anchors.left: parent.left
                                                    anchors.right: parent.right
                                                    anchors.bottom: parent.bottom
                                                    height: 1
                                                    color: root.borderHairline
                                                }
                                            }

                                            contentItem: RowLayout {
                                                spacing: 9
                                                Image {
                                                    Layout.leftMargin: 10
                                                    Layout.preferredWidth: 16
                                                    Layout.preferredHeight: 16
                                                    source: root.iconUrl(
                                                        sessionButton.modelData.icon,
                                                        sessionButton.hovered ? root.iconAccentHex : root.iconSecondaryHex)
                                                    sourceSize.width: 32
                                                    sourceSize.height: 32
                                                    smooth: true
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: sessionButton.modelData.title
                                                    color: sessionButton.hovered ? root.accent : root.textPrimary
                                                    font.pixelSize: 12
                                                    font.weight: Font.Medium
                                                    elide: Text.ElideRight
                                                    verticalAlignment: Text.AlignVCenter
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        HomeSessionDetailCard {
                            bgCard: root.bgCard
                            bgSubtle: root.bgSubtle
                            borderHairline: root.borderHairline
                            borderControl: root.borderControl
                            textPrimary: root.textPrimary
                            textSecondary: root.textSecondary
                            textMuted: root.textMuted
                            accent: root.accent
                            accentFill: root.accentFill
                            accentFillHover: root.accentFillHover
                            accentForeground: root.accentForeground
                            dangerText: root.dangerText
                            dangerBorder: root.dangerBorder
                            dangerBgHover: root.dangerBgHover

                            hasSelectedSession: root.hasSelectedSession
                            selectedSessionGroup: root.selectedSessionGroup
                            selectedSessionIndex: root.selectedSessionIndex
                            selectedSessionEntry: root.selectedSessionEntry

                            onOpenRequested: (group, sourceIndex) => root.openHomeSession(group, sourceIndex)
                            onEditRequested: (group, sourceIndex) => root.editHomeSession(group, sourceIndex)
                            onRenameRequested: (sourceIndex, newTitle) => root.renameHomeSession(sourceIndex, newTitle)
                            onLockRequested: (sourceIndex, locked) => root.lockHome(sourceIndex, locked)
                            onDeleteRequested: sourceIndex => root.removeHomeSession(sourceIndex)
                        }
                    }
                }
            }
        }
    }
}
