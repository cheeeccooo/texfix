import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Texfix

// Rivedi dubbi e Rivedi correzioni (`ReviewDeck`): l'elenco delle lezioni, e in una lezione tutti i suoi elementi con
// le scelte (ciò che è deciso è oscurato, e si riapre). I tasti valgono per l'elemento evidenziato.
Rectangle {
    id: root
    required property string section                   // dubbi | correzioni
    property var items: []
    signal lineAsked(string file, int line)
    color: Theme.window

    // Si rilegge, ma una riga uguale a prima resta la stessa: la sua scheda non si rifà. Dopo una decisione una lezione
    // sola, una volta (più segnali vicini, una rilettura); dopo ⌘Z si porta in vista ciò che è cambiato.
    TxReloader {
        active: root.visible
        still: !deck.scrolling
        onReread: (scope, reveal) => {
            const next = scope !== "" ? deck.merged(root.items, Workspace.reviewItems(root.section, true, scope), scope, reveal) : null
            root.items = next !== null ? next : deck.merged(root.items, Workspace.reviewItems(root.section, true), "", reveal)
        }
    }

    // Dall'albero: la lezione, se ha qualcosa da mostrare.
    function showLesson(lesson) { deck.open(lesson) }
    function showShots() { if (deck.groups.length > 0) deck.open(deck.groups[0].row.lesson) }   // per le prove: la prima lezione

    readonly property bool doubts: section === "dubbi"
    // da decidere lo dice il motore; un errore o una riga fuori misura (senza «open») è sempre da sistemare
    function isOpen(row) { return row.open !== false }
    function badgeOf(row) {
        if (row.type === "doubt") {
            if (row.pending)
                return { text: "da confermare", color: Theme.warn }
            if (row.open)
                return { text: "da decidere", color: Theme.warn }
            return { text: ({ scelta: "scelta", confermata: "confermata", corretta: "corretta da te", modello: "deciso dal modello" })[row.how] || "decisa", color: Theme.good }
        }
        if (row.type === "declared")
            return ({ aperta: { text: "da decidere", color: Theme.warn }, tenuta: { text: "tenuta", color: Theme.good },
                      tolta: { text: "tolta", color: Theme.idle } })[row.state] || { text: row.state, color: Theme.idle }
        return row.kind === "error" ? { text: "errore", color: Theme.bad } : { text: row.kind === "wide" ? "riga troppo larga" : "riga troppo vuota", color: Theme.warn }
    }
    // il nome di un elemento, e in quale lezione dell'argomento sta
    function nameOf(row) { return kindName(row) + (row.piece ? " · " + row.piece : "") }
    function kindName(row) {
        if (row.type === "doubt")                     // la domanda si legge resa nella scheda: qui il suo numero
            return "Dubbio " + ((row.id || "").split("-d")[1] || "")
        if (row.type === "declared")
            return row.kind === "correction" ? "Correzione" : "Aggiunta"
        return (row.kind === "error" ? "Errore" : row.kind === "wide" ? "Riga troppo larga" : "Riga troppo vuota") + (row.line > 0 ? " · riga " + row.line : "")
    }

    ReviewDeck {
        id: deck
        anchors.fill: parent
        title: root.doubts ? "Rivedi dubbi" : "Rivedi correzioni"
        items: root.items
        emptyText: root.doubts ? "Nessun dubbio." : "Nessuna aggiunta o correzione, e niente da sistemare."
        isOpen: root.isOpen
        badgeOf: root.badgeOf
        nameOf: root.nameOf
        heldOf: row => Workspace.held(row.lesson)
        hintOf: row => row.type === "doubt" ? (row.source || "") + (row.page > 0 ? ", pagina " + row.page : "") : (row.text || "")
        onGoAsked: row => root.lineAsked(row.lesson, Math.max(1, row.line))
        stage: root.doubts ? doubtStage : correctionStage
        choices: root.doubts ? doubtChoices : correctionChoices
        lessonActions: lessonButtons
    }

    // ── i tasti
    function choose(index) {
        const c = deck.card
        if (!c || c.type !== "doubt" || c.pending || index >= (c.readings || []).length)
            return
        Workspace.chooseReading(c.lesson, c.id, index)
        deck.next(c, true)
    }
    Repeater {
        model: 9
        Item {
            required property int index
            Shortcut { sequence: "" + (index + 1); enabled: root.visible && root.doubts && deck.card !== null; onActivated: root.choose(index) }
        }
    }
    Shortcut {                                         // A: conferma un dubbio, tiene un'aggiunta (o la rimette)
        sequence: "A"
        enabled: root.visible && deck.card !== null
        onActivated: {
            const c = deck.card
            if (c.type === "doubt" && c.pending)
                Workspace.confirmDoubt(c.lesson, c.id)
            else if (c.type === "declared")
                c.state === "tolta" ? Workspace.restoreDeclared(c.lesson, c.hash) : Workspace.keepDeclared(c.lesson, c.hash, true)
            else
                return
            deck.next(c, true)
        }
    }
    Shortcut {                                         // L: toglie un'aggiunta
        sequence: "L"
        enabled: root.visible && deck.card !== null && deck.card.type === "declared" && deck.card.state !== "tolta"
        onActivated: { const c = deck.card; Workspace.dropDeclared(c.lesson, c.hash); deck.next(c, true) }
    }
    Shortcut {                                         // M: correggo io
        sequence: "M"
        enabled: root.visible && deck.card !== null && deck.card.type === "doubt" && deck.card.open && !deck.card.pending
        onActivated: { Workspace.correctDoubt(deck.card.lesson, deck.card.id); root.lineAsked(deck.card.lesson, Math.max(1, deck.card.line)) }
    }
    Shortcut {                                         // S: decide il modello; sistema errori e righe
        sequence: "S"
        enabled: root.visible && deck.card !== null && !Workspace.busy
        onActivated: {
            const c = deck.card
            if (c.type === "doubt" && c.open && !c.pending)
                Workspace.decideDoubts(c.lesson, [c.id])
            else if (c.type === "issue")
                Workspace.fixAll(c.lesson)
        }
    }
    Shortcut {                                         // R: riapre
        sequence: "R"
        enabled: root.visible && deck.card !== null && !root.isOpen(deck.card)
        onActivated: {
            const c = deck.card
            deck.hold(c)
            if (c.type === "doubt")
                Workspace.reopenDoubt(c.lesson, c.id, false)
            else if (c.type === "declared" && c.state === "tenuta")
                Workspace.keepDeclared(c.lesson, c.hash, false)
        }
    }

    // ── i pezzi
    Component {
        id: lessonButtons
        RowLayout {
            property var row: ({})
            property var group: ({ cards: [] })
            spacing: Theme.gap
            readonly property int openDeclared: group.cards.filter(c => c.type === "declared" && c.state === "aperta").length
            readonly property bool anyDecided: group.cards.some(c => c.type !== "issue" && !root.isOpen(c))
            TxButton {
                visible: anyDecided
                text: "Riapri tutta"
                flat: true
                hint: "Tutto ciò che era deciso in questa lezione torna da decidere"
                onClicked: Workspace.reopenLesson(row.lesson, root.section)
            }
            TxButton {
                visible: root.doubts && row.open > 0
                text: "Fai decidere al modello tutti i dubbi"
                enabled: !Workspace.busy
                onClicked: Workspace.decideDoubts(row.lesson, [])
            }
            TxButton {
                visible: !root.doubts && openDeclared > 0
                text: "Tieni tutto"
                onClicked: Workspace.keepAllDeclared(row.lesson)
            }
            TxButton {
                visible: !root.doubts && group.cards.some(c => c.type === "issue")
                text: "Sistema errori e righe"
                enabled: !Workspace.busy
                onClicked: Workspace.fixAll(row.lesson)
            }
        }
    }

    // un dubbio: la domanda, il passo com'è scritto, la pagina della fonte; da confermare il prima e il dopo
    Component {
        id: doubtStage
        ColumnLayout {
            id: stageBox
            property var row: ({})
            property bool showSource: false
            spacing: Theme.gap
            TxRendered { text: row.what || ""; weight: Font.Medium; zoom: 0.62 }
            // un passo dentro un disegno: la figura com'è (il codice sta sotto «Sorgente»); la sua resa, se manca, la fa un lavoro breve
            readonly property bool drawn: row.code === true && row.line > 0
            onRowChanged: if (row.code === true && row.line > 0 && (!row.figure || (row.figures || []).some(f => !f)))
                              Qt.callLater(Workspace.renderDrawing, row.lesson, row.line)
            TxLabel { Layout.fillWidth: true; text: stageBox.drawn ? "La figura com'è adesso" : "Com'è scritto adesso"; color: Theme.textFaint; font.pixelSize: Theme.smallSize }
            // il passo cambiato dopo il dubbio lo segue (review::passageNow); uno che non si trova più va corretto a mano
            TxLabel {
                Layout.fillWidth: true
                visible: row.open === true && (row.moved === true || row.line === 0)
                text: row.line === 0 ? "Non trovo più questo passo nella lezione: correggilo a mano."
                                     : "Il passo è cambiato dopo il dubbio: le letture valgono per com'è adesso."
                color: row.line === 0 ? Theme.warn : Theme.textMuted
                font.pixelSize: Theme.smallSize
            }
            TxRendered { visible: !stageBox.drawn; text: row.latex || ""; kind: "latex"; mono: row.code === true; zoom: 0.62 }
            Rectangle {
                property real ratio: 0
                visible: stageBox.drawn
                Layout.fillWidth: true
                Layout.maximumWidth: 900
                Layout.preferredHeight: ratio > 0 ? Math.min(width * ratio + 16, 420) : 80
                color: row.figure ? "white" : Theme.window
                radius: Theme.radius - 2
                border.width: row.figure ? 0 : 1
                border.color: Theme.border
                Image {
                    anchors.fill: parent
                    anchors.margins: 8
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    retainWhileLoading: true
                    mipmap: true
                    source: row.figure ? Workspace.fileUrl(row.figure, true) : ""
                    onStatusChanged: if (status === Image.Ready && sourceSize.width > 0) parent.ratio = sourceSize.height / sourceSize.width
                }
                TxLabel {
                    anchors.centerIn: parent
                    visible: !row.figure
                    text: "Preparo la figura…"
                    color: Theme.textFaint
                    font.pixelSize: Theme.smallSize
                }
            }
            // corretto a mano: il prima e il dopo (la risposta del modello sta a destra, sotto le scelte)
            ColumnLayout {
                Layout.fillWidth: true
                visible: row.pending === true && row.how !== "modello"
                spacing: 2
                TxLabel {
                    Layout.fillWidth: true
                    text: (row.before || []).length + (row.after || []).length === 0 ? "Correggi il passo nella lezione e salva: qui compare il prima e il dopo." : "Corretto da te:"
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                Repeater {
                    model: row.before || []
                    RowLayout {
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 6
                        TxLabel { text: "−"; color: Theme.bad; Layout.alignment: Qt.AlignTop }
                        TxRendered { text: parent.modelData; kind: "latex"; mono: true; textColor: Theme.bad }
                    }
                }
                Repeater {
                    model: row.after || []
                    RowLayout {
                        required property string modelData
                        Layout.fillWidth: true
                        spacing: 6
                        TxLabel { text: "+"; color: Theme.good; Layout.alignment: Qt.AlignTop }
                        TxRendered { text: parent.modelData; kind: "latex"; mono: true; textColor: Theme.good }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                TxLabel {
                    Layout.fillWidth: true
                    text: (row.source || "") + (row.page > 0 ? ", pagina " + row.page : row.near > 0 ? ", la pagina più vicina al passo: " + row.near : "")
                    color: Theme.textFaint
                    font.pixelSize: Theme.smallSize
                }
                TxButton { text: stageBox.showSource ? "Nascondi il sorgente" : "Sorgente"; flat: true; onClicked: stageBox.showSource = !stageBox.showSource }
            }
            TxLabel {
                Layout.fillWidth: true
                visible: stageBox.showSource
                text: row.latex || ""
                font.family: Theme.monoFamily
                color: Theme.textMuted
                wrapMode: Text.WrapAnywhere
                elide: Text.ElideNone
            }
            // la pagina della fonte, in un riquadro di altezza fissa: caricarla non sposta niente; un clic la mostra
            // intera (e un altro la rimpicciolisce)
            Rectangle {
                id: pageBox
                property bool big: false
                Layout.fillWidth: true
                Layout.maximumWidth: 900
                Layout.preferredHeight: big && page.status === Image.Ready ? width * page.sourceSize.height / Math.max(1, page.sourceSize.width) : 260
                visible: (row.sourcePath || "") !== ""
                color: "white"
                radius: Theme.radius - 2
                clip: true
                Image {
                    id: page
                    anchors.fill: parent
                    fillMode: pageBox.big ? Image.PreserveAspectFit : Image.PreserveAspectCrop
                    verticalAlignment: Image.AlignTop
                    asynchronous: true
                    retainWhileLoading: true
                    source: row.sourcePath ? "image://pdf/0/" + (Math.max(1, row.page > 0 ? row.page : row.near || 1) - 1) + "/1400/" + encodeURIComponent(row.sourcePath) : ""
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: pageBox.big = !pageBox.big }
                ToolTip.visible: pageHover.hovered
                ToolTip.delay: 700
                ToolTip.text: pageBox.big ? "Rimpicciolisci" : "Mostra la pagina intera"
                HoverHandler { id: pageHover }
            }
        }
    }

    Component {
        id: doubtChoices
        ColumnLayout {
            property var row: ({ readings: [] })
            spacing: Theme.gap
            // da confermare: corretto a mano o deciso dal modello
            TxChoice { visible: row.pending === true; text: "Conferma  (A)"; tone: Theme.good; onClicked: { const r = row; Workspace.confirmDoubt(r.lesson, r.id); deck.next(r) } }
            TxChoice { visible: row.pending === true && row.how === "corretta"; text: "Modifica ancora"; tone: Theme.warn; onClicked: root.lineAsked(row.lesson, Math.max(1, row.line)) }
            TxChoice { visible: row.pending === true; text: "Riapri"; tone: Theme.idle; onClicked: { deck.hold(row); Workspace.reopenDoubt(row.lesson, row.id, row.how === "modello") } }
            // la risposta del modello, nel suo riquadro, leggibile
            Rectangle {
                visible: row.pending === true && row.how === "modello" && (row.why || "") !== ""
                Layout.fillWidth: true
                implicitHeight: answer.implicitHeight + 2 * Theme.gap
                radius: Theme.radius
                color: Theme.surface
                border.width: 1
                border.color: Theme.border
                ColumnLayout {
                    id: answer
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.gap
                    spacing: 6
                    TxLabel { Layout.fillWidth: true; text: "Il modello"; color: Theme.textFaint; font.pixelSize: Theme.smallSize }
                    TxRendered { text: row.why || ""; zoom: 0.56 }
                }
            }
            // le letture, com'è nel PDF: la prima è com'è scritto
            TxLabel { visible: row.pending !== true; Layout.fillWidth: true; text: "Le letture"; color: Theme.textFaint; font.pixelSize: Theme.smallSize }
            Repeater {
                model: row.pending === true ? [] : (row.readings || [])
                TxChoice {
                    id: reading
                    required property var modelData
                    required property int index
                    tone: index === 0 ? Theme.idle : Theme.accent
                    chosen: !row.open && row.chosen === index
                    readonly property bool drawn: (row.figures || []).length > 0
                    onClicked: { const r = row; Workspace.chooseReading(r.lesson, r.id, index); deck.next(r) }
                    RowLayout {
                        width: parent.width
                        spacing: 6
                        TxLabel { text: (reading.chosen ? "✓ " : "") + (reading.index + 1); color: Theme.textMuted; font.weight: Font.DemiBold }
                        // in un disegno, solo ciò che cambia fra le letture («47 kΩ», «4,7 kΩ»), non il codice; se cambia il
                        // disegno (collegamenti, posizioni), la figura com'è con quella lettura
                        TxRendered {
                            readonly property var parts: row.parts || []
                            visible: !reading.drawn
                            Layout.fillWidth: true
                            text: parts.length > reading.index ? parts[reading.index] : (reading.modelData.latex || "")
                            kind: "latex"
                            mono: row.code === true && parts.length === 0
                        }
                        Rectangle {
                            readonly property string path: (row.figures || [])[reading.index] || ""
                            visible: reading.drawn
                            Layout.fillWidth: true
                            Layout.preferredHeight: 170
                            color: path ? "white" : Theme.window
                            radius: Theme.radius - 2
                            Image {
                                anchors.fill: parent
                                anchors.margins: 6
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                retainWhileLoading: true
                                mipmap: true
                                source: parent.path ? Workspace.fileUrl(parent.path, true) : ""
                            }
                            TxLabel {
                                anchors.centerIn: parent
                                visible: !parent.path
                                text: "Preparo la figura…"
                                color: Theme.textFaint
                                font.pixelSize: Theme.smallSize
                            }
                        }
                        TxLabel { visible: reading.index === 0; text: "com'è scritto"; color: Theme.textFaint; font.pixelSize: Theme.smallSize }
                    }
                }
            }
            TxChoice {
                visible: row.open === true && row.pending !== true
                text: "Correggo io, nell'editor  (M)"
                tone: Theme.warn
                onClicked: { Workspace.correctDoubt(row.lesson, row.id); root.lineAsked(row.lesson, Math.max(1, row.line)) }
            }
            TxChoice {
                visible: row.open === true && row.pending !== true
                enabled: !Workspace.busy
                text: "Decidi tu  (S)"
                tone: Theme.accent
                onClicked: Workspace.decideDoubts(row.lesson, [row.id])
            }
            TxChoice { visible: row.open === false; text: "Riapri  (R)"; tone: Theme.idle; onClicked: { deck.hold(row); Workspace.reopenDoubt(row.lesson, row.id, false) } }
            TxChoice { visible: row.open === false && row.how === "scelta"; text: "Annulla la modifica"; tone: Theme.bad; onClicked: { deck.hold(row); Workspace.reopenDoubt(row.lesson, row.id, true) } }
            // dopo una decisione diversa da ciò che era scritto: ricordarla come regola del progetto
            RowLayout {
                Layout.fillWidth: true
                visible: row.open === false && row.how !== "confermata"
                spacing: Theme.gap
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Theme.rowHeight
                    radius: Theme.radius
                    color: Theme.surface
                    border.width: 1
                    border.color: rule.activeFocus ? Theme.accent : Theme.border
                    TextInput {
                        id: rule
                        anchors.fill: parent
                        anchors.leftMargin: Theme.gap
                        anchors.rightMargin: Theme.gap
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.text
                        font.pixelSize: Theme.smallSize + 1
                        selectByMouse: true
                        clip: true
                        TxLabel { anchors.fill: parent; visible: parent.text === ""; text: "Ricorda come regola del progetto…"; color: Theme.textFaint; font.pixelSize: Theme.smallSize + 1 }
                    }
                }
                TxButton { text: "Ricorda"; enabled: rule.text.trim() !== ""; onClicked: { Workspace.addProjectRule(rule.text); rule.text = "" } }
            }
        }
    }

    // un'aggiunta o una correzione del modello, o un errore o una riga fuori misura
    Component {
        id: correctionStage
        ColumnLayout {
            id: stageBox
            property var row: ({})
            property bool showSource: false
            spacing: Theme.gap
            TxRendered {
                visible: row.type === "declared"
                text: row.text || ""
                kind: "latex"
                zoom: 0.62
                opacity: row.state === "tolta" ? 0.55 : 1
            }
            TxButton { visible: row.type === "declared"; text: stageBox.showSource ? "Nascondi il sorgente" : "Sorgente"; flat: true; onClicked: stageBox.showSource = !stageBox.showSource }
            TxLabel {
                Layout.fillWidth: true
                visible: stageBox.showSource || row.type === "issue"
                text: row.type === "issue" ? (row.text || row.detail || "") : (row.text || "")
                font.family: row.type === "issue" ? Qt.application.font.family : Theme.monoFamily
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
    }

    Component {
        id: correctionChoices
        ColumnLayout {
            property var row: ({})
            spacing: Theme.gap
            TxChoice {
                visible: row.type === "declared"
                text: row.state === "tolta" ? "Rimetti  (A)" : "Tieni  (A)"
                tone: Theme.good
                chosen: row.state === "tenuta"
                onClicked: {
                    const r = row
                    r.state === "tolta" ? Workspace.restoreDeclared(r.lesson, r.hash) : Workspace.keepDeclared(r.lesson, r.hash, true)
                    deck.next(r)
                }
            }
            TxChoice {
                visible: row.type === "declared"
                enabled: row.state !== "tolta"
                text: "Togli  (L)"
                tone: Theme.bad
                chosen: row.state === "tolta"
                onClicked: { const r = row; Workspace.dropDeclared(r.lesson, r.hash); deck.next(r) }
            }
            TxChoice { visible: row.type === "declared" && row.state === "tenuta"; text: "Riapri  (R)"; tone: Theme.idle; onClicked: { deck.hold(row); Workspace.keepDeclared(row.lesson, row.hash, false) } }
            TxChoice {
                visible: row.type === "issue"
                enabled: !Workspace.busy
                text: "Sistema errori e righe della lezione  (S)"
                tone: Theme.accent
                onClicked: Workspace.fixAll(row.lesson)
            }
        }
    }
}
