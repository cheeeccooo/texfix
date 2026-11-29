import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Texfix

// Rivedi impaginazione. La panoramica: lezione per lezione, una scheda piccola per mossa, in ordine di documento.
// Un clic apre la scheda: a sinistra le pagine com'erano e come sono venute, a destra che cosa è successo e le scelte
// (Accetta, all'agente, a mano, com'era), con i tasti A, S, M, L, le frecce e Esc.
Rectangle {
    id: root
    color: Theme.window
    signal lineAsked(string file, int line)
    signal manualAsked(string lesson, string block, int line, string what)
    signal paginateAsked(string lesson)                // «Impagina di nuovo»: lo fa ProjectView, salvate le schede
    signal repaginateAsked(string lesson)              // «Rifai l'impaginazione»: tutte le mosse della lezione da capo

    property var items: []
    // la scheda aperta, per chiave (lezione e blocco): resta lei anche quando le mosse si rifanno; vuota: la panoramica
    property string currentKey: ""
    function keyOf(row) { return row.type === "move" ? row.lesson + "|" + row.block : row.type + "|" + row.lesson }
    readonly property var moves: items.filter(i => i.type === "move")
    readonly property var rowOf: {
        const out = {}
        for (const m of moves)
            out[keyOf(m)] = m
        return out
    }
    readonly property var card: currentKey !== "" ? rowOf[currentKey] || null : null
    readonly property int current: currentKey !== "" ? moves.findIndex(m => keyOf(m) === currentKey) : -1
    readonly property bool held: card !== null && Workspace.jobRunning && Workspace.held(card.lesson)
    // le lezioni con le loro mosse: lesson, title, todo, fresh, cards (le righe)
    readonly property var groups: {
        const out = []
        for (const item of items) {
            if (item.type === "lesson")
                out.push({ lesson: item.lesson, title: item.title, done: item.done === true, todo: false, fresh: false, cards: [] })
            else if (item.type === "todo") {
                out[out.length - 1].todo = true
                out[out.length - 1].fresh = item.fresh
            } else if (out.length > 0)
                out[out.length - 1].cards.push(item)
        }
        return out
    }
    readonly property var groupOf: {
        const out = {}
        for (const g of groups)
            out[g.lesson] = g
        return out
    }
    // le lezioni della panoramica, per chiave: una che c'era resta la stessa (le sue schede e le sue immagini non si rifanno)
    ListModel { id: groupModel }
    onGroupsChanged: sync(groupModel, groups.map(g => g.lesson))
    function sync(model, keys) {
        const wanted = {}
        for (const k of keys)
            wanted[k] = true
        for (let i = model.count - 1; i >= 0; --i)
            if (!wanted[model.get(i).key])
                model.remove(i)
        for (let i = 0; i < keys.length; ++i) {
            if (i < model.count && model.get(i).key === keys[i])
                continue
            let at = -1
            for (let j = i + 1; j < model.count; ++j)
                if (model.get(j).key === keys[i]) {
                    at = j
                    break
                }
            if (at >= 0)
                model.move(at, i, 1)
            else
                model.insert(i, { key: keys[i] })
        }
    }

    // Si rilegge, ma una riga uguale a prima resta la stessa. Una lezione sola dopo una decisione; tutto altrimenti.
    // Dopo ⌘Z (stepped) si apre la mossa tornata indietro.
    function merged(fresh) {
        const before = {}
        for (const r of items)
            before[keyOf(r)] = r
        return fresh.map(r => { const o = before[keyOf(r)]; return o && JSON.stringify(o) === JSON.stringify(r) ? o : r })
    }
    property string pending: "-"                       // «-» niente; «» tutto; un file: quella lezione
    property bool revealChange: false
    function later(scope) {
        pending = pending === "-" ? scope : pending === scope ? scope : ""
        Qt.callLater(flush)
    }
    function flush() {
        if (pending === "-" || !root.visible)
            return
        const scope = pending
        pending = "-"
        let fresh = null
        if (scope !== "") {
            const start = items.findIndex(i => i.type === "lesson" && i.lesson === scope)
            if (start >= 0) {
                let end = start + 1
                while (end < items.length && items[end].type !== "lesson")
                    ++end
                fresh = items.slice(0, start).concat(Workspace.layoutItems(scope), items.slice(end))
            }
        }
        if (fresh === null)
            fresh = Workspace.layoutItems()
        const next = merged(fresh)
        if (revealChange) {                            // la prima mossa che è cambiata
            revealChange = false
            const before = {}
            for (const r of items)
                before[keyOf(r)] = r
            const changed = next.find(r => r.type === "move" && before[keyOf(r)] !== r)
            if (changed && currentKey !== "")
                currentKey = keyOf(changed)
        }
        items = next
        if (currentKey !== "" && !rowOf[currentKey]) { // la mossa non c'è più (rifatta): la prima da decidere della sua lezione
            const lesson = currentKey.split("|")[0]
            const g = groupOf[lesson]
            const open = g ? g.cards.find(c => isOpen(c)) || g.cards[0] : null
            currentKey = open ? keyOf(open) : ""
        }
        // pagine in piccolo fatte da un'altra lezione: si rifanno subito (la lezione non si tocca)
        if (items.some(i => i.oldShots) && !Workspace.busy)
            Qt.callLater(Workspace.refreshShots)
    }
    function reload() { later("") }
    Component.onCompleted: reload()
    onVisibleChanged: if (visible) reload()
    Connections { target: Workspace; function onFilesChanged() { root.later("") } }
    Connections { target: Workspace; function onTreeChanged() { root.later("") } }
    Connections { target: Workspace; function onLessonTouched(file) { root.later(file) } }
    Connections { target: Workspace; function onStepped() { root.revealChange = true; root.later("") } }
    Connections { target: Workspace; function onBusyChanged() { if (!Workspace.busy) root.later("") } }

    function showLesson(lesson) { currentKey = "" }    // dall'albero: la panoramica
    function showShots() { if (moves.length > 0) currentKey = keyOf(moves[0]) }   // per le prove: la prima scheda

    readonly property var openStates: ["fatta", "proposta", "segnalata", "a_mano", "agente"]
    function isOpen(row) { return row.role !== "rifare" && openStates.includes(row.state) }
    // il programma ha fatto o proposto una mossa (c'è qualcosa da lasciare com'era); altrimenti ha solo segnalato
    function hasMove(row) { return row.origin === "fatta" || row.origin === "proposta" }
    // la pagina su cui sta il blocco (la prima può essere quella prima, se il blocco comincia in cima)
    function mainPage(shots) { return shots.find(s => (s.rects || []).length > 0) || shots[0] }
    function plain(shot) { return { path: shot.path, rects: [], page: shot.page } }
    // Il nome del blocco: lo dà il programma (R11)
    function nameOf(row) { return row.name || (row.what || "").split(".")[0] }
    function badgeOf(row) {
        if (row.role === "rifare")
            return { text: "cambiata", color: Theme.idle }
        if (row.role === "attesa")
            return { text: "aspetta le mosse prima", color: Theme.idle }
        return ({ fatta: { text: "da rivedere", color: Theme.warn }, proposta: { text: "da rivedere", color: Theme.warn },
                  segnalata: { text: "da rivedere", color: Theme.warn }, a_mano: { text: "a mano", color: Theme.accent },
                  agente: { text: "all'agente", color: Theme.accent }, accettata: { text: "accettata", color: Theme.good },
                  risolta: { text: "risolta a mano", color: Theme.good } })[row.state] || { text: "lasciata com'era", color: Theme.idle }
    }
    function act(state) {
        if (!card || card.locked || Workspace.held(card.lesson) && Workspace.jobRunning)
            return
        const at = current
        let next = ""                                  // la prossima scheda ancora da decidere, se c'è: per chiave
        for (let i = at + 1; i < moves.length; ++i)
            if (isOpen(moves[i])) {
                next = keyOf(moves[i])
                break
            }
        Workspace.decideMove(card.lesson, card.block, state)
        if (next !== "")
            currentKey = next
    }
    // R: riapre la scelta su questa mossa, se è l'ultima decisa della sua lezione (le altre si riaprono a ritroso)
    function reopen() {
        if (card && card.undo === card.block)
            Workspace.reopenMove(card.lesson, card.block)
    }
    function manual() {
        if (card && !card.locked)
            root.manualAsked(card.lesson, card.block, card.line, card.what)
    }
    function step(by) { if (card) currentKey = keyOf(moves[Math.max(0, Math.min(moves.length - 1, current + by))]) }
    // la lezione prima o dopo: la sua prima mossa da decidere (o la prima)
    function stepLesson(by) {
        if (!card)
            return
        const at = groups.findIndex(g => g.lesson === card.lesson)
        for (let i = at + by; i >= 0 && i < groups.length; i += by)
            if (groups[i].cards.length > 0) {
                const open = groups[i].cards.find(c => isOpen(c)) || groups[i].cards[0]
                return currentKey = keyOf(open)
            }
    }

    // gli stessi tasti delle altre revisioni: ↑ ↓ la mossa, ← → la lezione, Esc la panoramica
    Shortcut { sequence: "Escape"; enabled: root.visible && root.card !== null; onActivated: root.currentKey = "" }
    Shortcut { sequence: "Up"; enabled: root.visible && root.card !== null; onActivated: root.step(-1) }
    Shortcut { sequence: "Down"; enabled: root.visible && root.card !== null; onActivated: root.step(1) }
    Shortcut { sequence: "Left"; enabled: root.visible && root.card !== null; onActivated: root.stepLesson(-1) }
    Shortcut { sequence: "Right"; enabled: root.visible && root.card !== null; onActivated: root.stepLesson(1) }
    Shortcut { sequence: "R"; enabled: root.visible && root.card !== null; onActivated: root.reopen() }
    Shortcut { sequence: "A"; enabled: root.visible && root.card !== null; onActivated: root.act("accettata") }
    Shortcut { sequence: "S"; enabled: root.visible && root.card !== null; onActivated: if (root.isOpen(root.card)) root.act("agente") }
    Shortcut { sequence: "M"; enabled: root.visible && root.card !== null; onActivated: root.manual() }
    Shortcut { sequence: "L"; enabled: root.visible && root.card !== null; onActivated: if (root.hasMove(root.card)) root.act("lasciata") }

    // una pagina in piccolo, con il contorno del blocco
    component Page: Rectangle {
        property var shot: ({ path: "", rects: [] })
        property color tone: Theme.good
        color: "white"
        border.width: 1
        border.color: Theme.border
        Image {
            anchors.fill: parent
            anchors.margins: 1
            source: parent.shot.path ? Workspace.fileUrl(parent.shot.path, true) : ""
            asynchronous: true                         // l'indirizzo ha l'impronta del file: la cache vale finché non cambia
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
        }
        Repeater {
            model: parent.shot.rects || []
            Rectangle {
                required property var modelData
                x: modelData.x * parent.width
                y: modelData.y * parent.height
                width: modelData.w * parent.width
                height: modelData.h * parent.height
                color: Qt.rgba(parent.tone.r, parent.tone.g, parent.tone.b, 0.10)
                border.width: 2
                border.color: parent.tone
            }
        }
    }
    // un tasto con il suo colore
    component Choice: Rectangle {
        id: choice
        property string text
        property color tone: Theme.surface
        property bool chosen: false
        signal clicked()
        Layout.fillWidth: true
        implicitHeight: Theme.rowHeight + 8
        radius: Theme.radius
        opacity: enabled ? 1 : 0.35
        color: Qt.rgba(tone.r, tone.g, tone.b, choiceArea.pressed ? 0.45 : choiceArea.containsMouse ? 0.34 : chosen ? 0.4 : 0.22)
        border.width: chosen ? 2 : 1
        border.color: tone
        TxLabel { anchors.centerIn: parent; width: parent.width - 2 * Theme.gap; horizontalAlignment: Text.AlignHCenter; text: (choice.chosen ? "✓ " : "") + choice.text }
        MouseArea { id: choiceArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: choice.clicked() }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        // in alto: dove si è, e ciò che vale per tutto
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.gap + 4
            Layout.leftMargin: 2 * Theme.gap + 4
            spacing: Theme.gap
            TxButton { visible: root.card !== null; text: "←  Panoramica"; hint: "Tutte le schede (Esc)"; onClicked: root.currentKey = "" }
            TxLabel {
                Layout.fillWidth: true
                text: root.card ? "Scheda " + (root.current + 1) + " di " + root.moves.length : "Rivedi impaginazione"
                font.pixelSize: Theme.textSize + 3
                font.weight: Font.DemiBold
            }
            TxButton {
                id: wipe
                visible: root.card === null
                property bool armed: false             // chiede conferma: un secondo clic
                text: armed ? "Sì, elimina tutte le impaginazioni" : "Elimina le impaginazioni"
                primary: armed
                hint: "Toglie tutte le mosse dalle lezioni non fatte, per farle rifare. ⌘Z lo annulla."
                enabled: !Workspace.busy
                onClicked: {
                    if (!armed)
                        return armed = true
                    armed = false
                    Workspace.resetLayout()
                }
                Timer { interval: 5000; running: wipe.armed; onTriggered: wipe.armed = false }
            }
            TxButton { visible: root.card === null; text: "Impagina ciò che è nuovo"; enabled: !Workspace.busy; onClicked: Workspace.paginate() }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }

        // la panoramica
        TxScroll {
            id: overview
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.card === null
            contentHeight: grid.implicitHeight + 3 * Theme.gap
            Column {
                id: grid
                x: 2 * Theme.gap + 4
                y: Theme.gap
                width: overview.width - 4 * Theme.gap - 8
                spacing: 2 * Theme.gap
                Repeater {
                    model: groupModel
                    Column {
                        id: lessonGroup
                        required property string key
                        readonly property var modelData: root.groupOf[key] || ({ lesson: key, title: "", cards: [], todo: false, fresh: false, done: false })
                        readonly property int pending: modelData.cards.filter(c => root.isOpen(c)).length
                        readonly property bool canRest: modelData.cards.some(c => c.state === "fatta" && c.role !== "rifare")
                        ListModel { id: tileModel }
                        onModelDataChanged: root.sync(tileModel, modelData.cards.map(c => root.keyOf(c)))
                        Component.onCompleted: root.sync(tileModel, modelData.cards.map(c => root.keyOf(c)))
                        width: grid.width
                        spacing: Theme.gap
                        RowLayout {
                            width: parent.width
                            spacing: Theme.gap
                            TxLabel { text: lessonGroup.modelData.title; font.weight: Font.DemiBold; font.pixelSize: Theme.textSize + 1 }
                            TxLabel {
                                Layout.fillWidth: true
                                text: lessonGroup.modelData.cards.length === 0 ? ""
                                      : lessonGroup.modelData.cards.length + (lessonGroup.modelData.cards.length === 1 ? " mossa" : " mosse") + (lessonGroup.pending > 0 ? " · " + lessonGroup.pending + " da rivedere" : " · tutte decise")
                                color: lessonGroup.pending > 0 ? Theme.warn : Theme.textFaint
                                font.pixelSize: Theme.smallSize
                            }
                            // una porta sola per rimpaginare: dal punto cambiato (se la lezione è cambiata) o tutta da capo
                            TxButton {
                                id: againButton
                                visible: !lessonGroup.modelData.fresh && !lessonGroup.modelData.done
                                text: "Impagina di nuovo…"
                                hint: "Rimpagina questa lezione: dal punto cambiato in giù, o tutta da capo"
                                enabled: !Workspace.busy
                                onClicked: again.popup(againButton, againButton.width - again.implicitWidth, againButton.height + 4)   // sotto il tasto
                                Menu {
                                    id: again
                                    MenuItem {
                                        text: "Dal punto cambiato in giù (le mosse sopra restano decise)"
                                        visible: lessonGroup.modelData.todo
                                        height: visible ? implicitHeight : 0
                                        onTriggered: root.paginateAsked(lessonGroup.modelData.lesson)
                                    }
                                    MenuItem {
                                        text: "Tutta da capo, anche le mosse decise (⌘Z le rimette)"
                                        onTriggered: root.repaginateAsked(lessonGroup.modelData.lesson)
                                    }
                                }
                            }
                            TxButton {
                                visible: lessonGroup.canRest
                                text: "Accetta le restanti"
                                hint: "Accetta tutte le mosse fatte da sole in questa lezione"
                                onClicked: Workspace.acceptRest(lessonGroup.modelData.lesson)
                            }
                        }
                        Rectangle { width: parent.width; height: 1; color: Theme.border }
                        TxLabel {
                            visible: lessonGroup.modelData.todo
                            width: parent.width
                            text: lessonGroup.modelData.fresh ? "Non ancora impaginata: «Impagina ciò che è nuovo»." : "Cambiata dall'ultima impaginazione."
                            color: Theme.warn
                        }
                        Flow {
                            width: parent.width
                            spacing: Theme.gap + 2
                            Repeater {
                                model: tileModel
                                Rectangle {
                                    id: tile
                                    required property string key
                                    readonly property var row: root.rowOf[key] || ({ what: "", state: "", role: "", undo: "" })
                                    readonly property var badge: root.badgeOf(row)
                                    readonly property bool now: row.role === "attuale"
                                    readonly property var shot: (row.after || []).length > 0 ? root.mainPage(row.after) : (row.before || []).length > 0 ? (root.hasMove(row) ? root.mainPage(row.before) : root.plain(root.mainPage(row.before))) : null
                                    width: 232
                                    height: 268
                                    radius: Theme.radius
                                    color: tileArea.containsMouse ? Theme.hover : Theme.surface
                                    border.width: now ? 2 : 1
                                    border.color: now ? badge.color : Theme.border
                                    opacity: now ? 1 : 0.5              // quelle già decise e quelle che aspettano sono oscurate
                                    Column {
                                        anchors.fill: parent
                                        anchors.margins: Theme.gap
                                        spacing: 6
                                        Row {
                                            spacing: 4
                                            Rectangle {
                                                width: tag.implicitWidth + 12
                                                height: tag.implicitHeight + 4
                                                radius: 3
                                                color: Qt.rgba(tile.badge.color.r, tile.badge.color.g, tile.badge.color.b, 0.25)
                                                Text { id: tag; anchors.centerIn: parent; text: tile.badge.text; color: Theme.text; font.pixelSize: Theme.smallSize - 1; font.weight: Font.DemiBold }
                                            }
                                            Rectangle {
                                                visible: tile.row.same === true
                                                width: sameMark.implicitWidth + 12
                                                height: sameMark.implicitHeight + 4
                                                radius: 3
                                                color: "transparent"
                                                border.width: 1
                                                border.color: Theme.border
                                                Text { id: sameMark; anchors.centerIn: parent; text: "invariata"; color: Theme.textMuted; font.pixelSize: Theme.smallSize - 1; font.weight: Font.DemiBold }
                                            }
                                        }
                                        TxLabel {
                                            width: parent.width
                                            height: 2 * (Theme.textSize + 5)
                                            text: root.nameOf(tile.row)
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            font.weight: Font.Medium
                                        }
                                        Page {
                                            visible: tile.shot !== null
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            height: 168
                                            width: height / 1.414
                                            shot: tile.shot || ({ path: "", rects: [] })
                                            tone: (tile.row.after || []).length > 0 ? Theme.good : Theme.bad
                                        }
                                    }
                                    MouseArea { id: tileArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.currentKey = tile.key }
                                    // annulla la scelta di prima e torna lì (a ritroso, una alla volta)
                                    Rectangle {
                                        visible: tile.row.undo !== "" && (tileArea.containsMouse || undoArea.containsMouse) && !Workspace.busy
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 6
                                        width: 22; height: 22; radius: 11
                                        color: undoArea.containsMouse ? Theme.bad : Theme.border
                                        Text { anchors.centerIn: parent; text: "×"; color: Theme.text; font.pixelSize: 15 }
                                        MouseArea {
                                            id: undoArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: Workspace.reopenMove(tile.row.lesson, tile.row.undo)
                                        }
                                        ToolTip.visible: undoArea.containsMouse
                                        ToolTip.delay: 400
                                        ToolTip.text: tile.row.byHand ? "Annulla la modifica a mano: la lezione torna com'era prima, e la mossa da rivedere" : "Annulla questa scelta: la mossa torna da rivedere"
                                    }
                                    ToolTip.visible: tileArea.containsMouse
                                    ToolTip.delay: 700
                                    ToolTip.text: tile.row.what
                                }
                            }
                        }
                    }
                }
            }
        }
        TxLabel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.card === null && root.items.length === 0
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: "Niente da impaginare e nessuna mossa da rivedere."
            color: Theme.textFaint
        }

        // una scheda: prima e dopo, e le scelte
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.gap + 4
            Layout.leftMargin: 2 * Theme.gap + 4
            visible: root.card !== null
            spacing: 2 * Theme.gap
            Item {
                id: stage
                Layout.fillWidth: true
                Layout.fillHeight: true
                readonly property var before: root.card ? (root.hasMove(root.card) ? (root.card.before || []) : (root.card.before || []).map(root.plain)) : []
                readonly property var after: root.card ? (root.card.after || []) : []
                // prima e dopo affiancati, le pagine di ognuno una sotto l'altra: una pagina è alta quanto la vista (e non
                // più larga della sua metà), le altre si scorrono, tutte e due le colonne insieme
                readonly property int sides: (before.length > 0 ? 1 : 0) + (after.length > 0 ? 1 : 0)
                // le pagine di tutti e due, per numero: una pagina che un lato non ha lascia il suo posto vuoto, così la
                // stessa pagina sta sempre alla stessa altezza
                readonly property var numbers: Array.from(new Set(before.concat(after).map(s => s.page || 0))).sort((a, b) => a - b)
                function aligned(pages) { return numbers.map(n => pages.find(s => (s.page || 0) === n) || null) }
                readonly property real pageWidth: Math.max(60, Math.min((width - 24 * Math.max(0, sides - 1) - 16) / Math.max(1, sides), (height - 40) / 1.414))
                TxScroll {
                    id: pagesScroll
                    anchors.fill: parent
                    contentHeight: sidesRow.height + 8
                    Connections {
                        target: root
                        function onCurrentChanged() { pagesScroll.contentY = 0 }
                    }
                    Row {
                        id: sidesRow
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 24
                        Repeater {
                            model: [{ title: "Com'era", pages: stage.before, tone: Theme.bad }, { title: "Com'è venuta", pages: stage.after, tone: Theme.good }].filter(g => g.pages.length > 0)
                            Column {
                                id: side
                                required property var modelData
                                spacing: 6
                                TxLabel { width: stage.pageWidth; text: side.modelData.title; color: side.modelData.tone; font.weight: Font.DemiBold; font.pixelSize: Theme.smallSize; font.capitalization: Font.AllUppercase }
                                Column {
                                    spacing: 10
                                    Repeater {
                                        model: stage.aligned(side.modelData.pages)
                                        Item {
                                            required property var modelData
                                            width: stage.pageWidth
                                            height: width * 1.414
                                            Page {
                                                anchors.fill: parent
                                                visible: parent.modelData !== null
                                                shot: parent.modelData || ({ path: "", rects: [] })
                                                tone: side.modelData.tone
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                TxLabel {
                    anchors.centerIn: parent
                    visible: stage.before.length + stage.after.length === 0
                    text: "Di questa mossa non ci sono le pagine: si rifanno alla prossima impaginazione della lezione."
                    color: Theme.textFaint
                }
            }
            // le scelte
            ColumnLayout {
                Layout.preferredWidth: 320
                Layout.maximumWidth: 320
                Layout.fillHeight: true
                spacing: Theme.gap
                Row {
                    spacing: 6
                    Rectangle {
                        readonly property var badge: root.card ? root.badgeOf(root.card) : ({ text: "", color: Theme.idle })
                        width: state.implicitWidth + 14
                        height: state.implicitHeight + 6
                        radius: 3
                        color: Qt.rgba(badge.color.r, badge.color.g, badge.color.b, 0.28)
                        Text { id: state; anchors.centerIn: parent; text: parent.badge.text; color: Theme.text; font.pixelSize: Theme.smallSize; font.weight: Font.DemiBold }
                    }
                    Rectangle {                        // la mossa non ha cambiato ciò che si vede
                        visible: root.card !== null && root.card.same === true
                        width: sameTag.implicitWidth + 14
                        height: sameTag.implicitHeight + 6
                        radius: 3
                        color: "transparent"
                        border.width: 1
                        border.color: Theme.border
                        Text { id: sameTag; anchors.centerIn: parent; text: "pagina invariata"; color: Theme.textMuted; font.pixelSize: Theme.smallSize; font.weight: Font.DemiBold }
                    }
                }
                TxLabel { Layout.fillWidth: true; text: root.card ? root.nameOf(root.card) : ""; font.weight: Font.DemiBold; font.pixelSize: Theme.textSize + 2; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                TxLabel {
                    Layout.fillWidth: true
                    text: root.card ? (root.groupOf[root.card.lesson] || { title: "" }).title : ""
                    color: Theme.textFaint
                    font.pixelSize: Theme.smallSize
                }
                TxLabel { Layout.fillWidth: true; text: root.card ? root.card.what : ""; color: Theme.textMuted; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                TxLabel {
                    Layout.fillWidth: true
                    visible: root.card !== null && root.card.locked === true
                    text: root.card && root.card.role === "chiusa"
                          ? "Già decisa. Per cambiarla, dalla panoramica annulla le scelte a ritroso (la × sulla scheda attuale): l'ordine conta."
                          : "Prima rivedi le mosse che vengono prima in questa lezione: l'ordine conta, cambiandone una cambia tutto ciò che segue."
                    color: Theme.warn
                    font.pixelSize: Theme.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                Item { implicitHeight: Theme.gap }
                TxLabel {                              // un lavoro sta scrivendo questa lezione: si decide quando ha finito
                    Layout.fillWidth: true
                    visible: root.held
                    text: "Il lavoro in corso sta scrivendo questo argomento: le scelte tornano quando ha finito."
                    color: Theme.warn
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.gap
                    enabled: root.card !== null && root.card.locked !== true && !root.held
                    Choice {
                        visible: root.card !== null && root.card.state !== "a_mano" && root.card.state !== "agente"
                        text: root.card && root.card.state === "proposta" ? "Accetta: a pagina nuova  (A)" : "Accetta  (A)"
                        tone: Theme.good
                        chosen: root.card !== null && root.card.state === "accettata"
                        onClicked: root.act("accettata")
                    }
                    Choice {
                        visible: root.card !== null && (root.card.state === "a_mano" || root.card.state === "agente")
                        text: "Risolta"
                        tone: Theme.good
                        onClicked: root.act("risolta")
                    }
                    Choice {
                        visible: root.card !== null && root.isOpen(root.card)
                        text: "Manda all'agente  (S)"
                        tone: Theme.accent
                        chosen: root.card !== null && root.card.state === "agente"
                        onClicked: root.act("agente")
                    }
                    Choice {
                        text: "Risolvo a mano, nell'editor  (M)"
                        tone: Theme.warn
                        chosen: root.card !== null && root.card.state === "a_mano"
                        onClicked: root.manual()
                    }
                    Choice {
                        visible: root.card !== null && root.hasMove(root.card)      // se il programma non ha fatto niente non c'è niente da lasciare
                        text: "Lascia com'era  (L)"
                        tone: Theme.idle
                        chosen: root.card !== null && root.card.state === "lasciata"
                        onClicked: root.act("lasciata")
                    }
                }
                TxLabel {
                    Layout.fillWidth: true
                    text: "Cambiare una mossa fa ricalcolare quelle non ancora decise che seguono."
                    color: Theme.textFaint
                    font.pixelSize: Theme.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                RowLayout {
                    Layout.fillWidth: true
                    TxButton { text: "↑"; hint: "La scheda prima (↑)"; enabled: root.current > 0; onClicked: root.step(-1) }
                    Item { Layout.fillWidth: true }
                    TxButton { visible: root.card !== null && root.card.line > 0; text: "Apri alla riga"; flat: true; onClicked: root.lineAsked(root.card.lesson, root.card.line) }
                    Item { Layout.fillWidth: true }
                    TxButton { text: "↓"; hint: "La scheda dopo (↓)"; enabled: root.current < root.moves.length - 1; onClicked: root.step(1) }
                }
                Item { Layout.fillHeight: true }
            }
        }
    }
}
