import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Texfix

// Il pannello Progetto: le lezioni, con lo stato a colpo d'occhio, e gli altri file del documento.
Rectangle {
    id: root
    property string currentFile
    signal fileChosen(string file)
    signal lineChosen(string file, int line)          // una lezione dentro un argomento: il file a quella riga
    color: Theme.panel

    component GroupTitle: TxLabel {
        width: parent ? parent.width - 2 * Theme.gap : 0
        x: Theme.gap + 4
        height: Theme.rowHeight + 4
        verticalAlignment: Text.AlignBottom
        bottomPadding: 4
        color: Theme.textMuted
        font.pixelSize: Theme.smallSize
        font.capitalization: Font.AllUppercase
    }

    // Una riga: il nome a sinistra, a destra piccolo il dettaglio; il nome intero nel suggerimento.
    component TreeRow: Rectangle {
        id: row
        property string file
        property string name
        property string detail
        property color dot: "transparent"
        property string number
        property bool done: false
        property bool lesson: false
        property int indent: 0                         // le righe dentro una lezione stanno più a destra
        property string arrow                          // «▸» o «▾» se la riga ha qualcosa dentro; un clic lì apre solo il ramo
        property string panel                          // la riga apre un pannello Rivedi su questa lezione
        property string why                            // perché non si è riconosciuta (in arrivo)
        property string status                         // lo stato a parole (una lezione), nel suggerimento
        property int line: 0                           // una lezione dentro un argomento: si apre il file a questa riga
        property var reviews: []                       // ciò che si rivede di una lezione: nel menu, «Rivedi»
        signal arrowClicked()
        width: parent ? parent.width : 0
        height: Theme.rowHeight
        color: root.currentFile === file && line === 0 ? Theme.selected : area.containsMouse ? Theme.hover : "transparent"
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.gap + 4 + row.indent
            anchors.rightMargin: Theme.gap + 4
            spacing: 6
            Text { visible: row.arrow !== ""; text: row.arrow; color: Theme.textMuted; font.pixelSize: 20; Layout.preferredWidth: 16; horizontalAlignment: Text.AlignHCenter }
            Rectangle {
                visible: row.dot.a > 0
                implicitWidth: row.done ? 12 : 8
                implicitHeight: implicitWidth
                radius: implicitWidth / 2
                color: row.dot
                Text { anchors.centerIn: parent; visible: row.done; text: "✓"; color: Theme.onAccent; font.pixelSize: 9; font.weight: Font.Bold }
            }
            TxLabel { visible: row.number !== ""; text: row.number; color: Theme.textMuted; font.features: { "tnum": 1 } }
            TxLabel { Layout.fillWidth: true; text: row.name }
            TxLabel { text: row.detail; color: Theme.textFaint; font.pixelSize: Theme.smallSize; Layout.maximumWidth: row.width * 0.4 }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => {
                if (mouse.button === Qt.LeftButton && row.arrow !== "" && mouse.x < Theme.gap + 28 + row.indent)
                    return row.arrowClicked()
                if (mouse.button === Qt.LeftButton)
                    return row.panel !== "" ? root.panelAsked(row.panel, row.file) : row.line > 0 ? root.lineChosen(row.file, row.line) : root.fileChosen(row.file)
                if (row.file.includes(":") || row.panel !== "")
                    return                             // un lavoro, non un file
                fileMenu.file = row.file
                fileMenu.lesson = row.lesson
                fileMenu.done = row.done
                fileMenu.reviews = row.reviews
                fileMenu.prepare()
                fileMenu.popup()
            }
            // il doppio clic apre anche ciò che prende un'altra app
            onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton && row.panel === "" && !row.file.includes(":") && !/\.(tex|sty|md|txt|json)$/i.test(row.file)) Workspace.openExternally(row.file) }
        }
        ToolTip.visible: area.containsMouse
        ToolTip.delay: 800
        ToolTip.text: row.status !== "" ? (row.number !== "" ? row.number + " · " : "") + row.name + "\n" + row.status
                      : (row.number !== "" ? row.number + " · " : "") + row.name + (row.detail !== "" ? " · " + row.detail : "") + (row.why !== "" ? ": " + row.why : "")
    }

    // Un gruppo di file con il suo titolo: un clic sul titolo lo apre o lo chiude, e resta così.
    component FileGroup: Column {
        id: group
        property string title
        property var files: []
        property bool open: true
        property string action                         // un'azione sul gruppo, a destra del titolo
        signal actionAsked()
        width: parent ? parent.width : 0
        GroupTitle {
            text: (group.open ? "▾ " : "▸ ") + group.title + (group.open ? "" : "  " + group.files.length)
            MouseArea { anchors.fill: parent; onClicked: group.open = !group.open }
            TxLabel {
                visible: group.action !== ""
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                text: group.action
                color: actionArea.containsMouse ? Theme.text : Theme.accent
                font.pixelSize: Theme.smallSize
                font.capitalization: Font.MixedCase
                MouseArea { id: actionArea; anchors.fill: parent; anchors.margins: -4; hoverEnabled: true; onClicked: group.actionAsked() }
            }
        }
        Repeater {
            model: group.open ? group.files : []
            TreeRow {
                required property var modelData
                file: modelData.file
                name: modelData.name
                indent: modelData.indent || 0
                detail: modelData.detail || ""
                why: modelData.why || ""
                dot: modelData.state === "errore" ? Theme.bad : modelData.state === "piano" ? Theme.warn : "transparent"
            }
        }
    }

    // le lezioni che l'utente ha aperto: restano così fra un aggiornamento e l'altro
    property var openLessons: ({})
    signal panelAsked(string panel, string lesson)

    // il menu di una lezione
    signal compileAsked(string file)
    signal renameAsked(string file)
    signal repaginateAsked(string file)
    Menu {
        id: fileMenu
        property string file
        property bool lesson
        property bool done
        property var reviews: []
        readonly property bool text: file.endsWith(".tex") || file.endsWith(".sty")
        // «Rivedi» c'è solo per una lezione: il sottomenu si mette e si toglie prima di aprire
        property bool reviewIn: false
        function prepare() {
            if (lesson && !reviewIn)
                insertMenu(2, reviewMenu)
            else if (!lesson && reviewIn)
                removeMenu(reviewMenu)
            reviewIn = lesson
        }
        MenuItem { text: "Apri"; onTriggered: root.fileChosen(fileMenu.file) }
        MenuItem { text: "Apri e compila"; visible: fileMenu.text; height: visible ? implicitHeight : 0; onTriggered: root.compileAsked(fileMenu.file) }
        MenuItem { text: "Apri con l'app predefinita"; onTriggered: Workspace.openExternally(fileMenu.file) }
        MenuItem { text: Qt.platform.os === "osx" ? "Mostra nel Finder" : Qt.platform.os === "windows" ? "Mostra in Esplora file" : "Mostra nella cartella"; onTriggered: Workspace.revealFile(fileMenu.file) }
        MenuSeparator {}
        MenuItem { text: "Copia il percorso"; onTriggered: Workspace.copyText(Workspace.root + "/" + fileMenu.file) }
        MenuItem { text: "Copia il nome"; onTriggered: Workspace.copyText(fileMenu.file.substring(fileMenu.file.lastIndexOf("/") + 1)) }
        MenuSeparator {}
        MenuItem { text: "Rinomina…"; onTriggered: root.renameAsked(fileMenu.file) }
        MenuItem { text: "Duplica"; onTriggered: Workspace.duplicateFile(fileMenu.file) }
        MenuItem { text: "Sposta nel Cestino"; onTriggered: Workspace.trashFile(fileMenu.file) }
        MenuSeparator { visible: fileMenu.lesson; height: visible ? implicitHeight : 0 }
        // di un originale; su una figlia, del suo originale (la versione nuova di un pezzo non esiste)
        MenuItem {
            readonly property string target: fileMenu.file !== "" ? Workspace.versionTarget(fileMenu.file) : ""
            text: target === fileMenu.file ? "Carica una versione nuova…" : "Carica una versione nuova di " + target.substring(target.lastIndexOf("/") + 1) + "…"
            visible: target !== ""
            height: visible ? implicitHeight : 0
            onTriggered: root.newVersionAsked(target)
        }
        MenuItem { text: "Aggiungi materiale a questo argomento…"; visible: fileMenu.lesson; height: visible ? implicitHeight : 0; onTriggered: root.sourcesAsked(fileMenu.file) }
        MenuItem { text: "Riconosci di nuovo"; visible: fileMenu.file.startsWith("fonti/coda/"); height: visible ? implicitHeight : 0; onTriggered: Workspace.sortMaterial([fileMenu.file]) }
        MenuItem { text: "Impagina di nuovo, tutta da capo"; visible: fileMenu.lesson && !fileMenu.done; height: visible ? implicitHeight : 0; enabled: !Workspace.busy; onTriggered: root.repaginateAsked(fileMenu.file) }
        MenuItem { text: "Fai decidere al modello tutti i dubbi"; visible: fileMenu.lesson; height: visible ? implicitHeight : 0; onTriggered: Workspace.decideDoubts(fileMenu.file, []) }
        MenuItem { text: fileMenu.done ? "Non è più fatto" : "Segna come fatto"; visible: fileMenu.lesson; height: visible ? implicitHeight : 0; onTriggered: Workspace.setDone(fileMenu.file, !fileMenu.done) }
    }

    // Rivedi, di una lezione: dubbi, correzioni, impaginazione, figure, con quanto resta (✓: tutto deciso)
    component ReviewItem: MenuItem {
        property string name
        property string panel
        readonly property var found: Array.from(fileMenu.reviews || []).find(r => r.panel === panel)
        text: name + (found ? "   " + found.detail : "")
        enabled: found !== undefined
        onTriggered: root.panelAsked(panel, fileMenu.file)
    }
    Menu {
        id: reviewMenu
        title: "Rivedi"
        ReviewItem { name: "Dubbi"; panel: "rivedi:dubbi" }
        ReviewItem { name: "Correzioni"; panel: "rivedi:correzioni" }
        ReviewItem { name: "Impaginazione"; panel: "rivedi:impaginazione" }
        ReviewItem { name: "Figure"; panel: "rivedi:figure" }
    }

    function dotColor(state) {
        return state === "good" ? Theme.good : state === "warn" ? Theme.warn : state === "bad" ? Theme.bad : Theme.idle
    }

    signal materialAsked()
    signal sourcesAsked(string lesson)
    signal newVersionAsked(string used)

    // la porta del materiale, sopra l'albero
    Row {
        id: entries
        x: Theme.gap
        y: Theme.gap
        spacing: 6
        // ciò che è in arrivo e non è ancora in un piano: lo riconosce «Smista», quando l'utente vuole
        readonly property var toSort: Workspace.queue.filter(q => q.state === "smistare" || q.state === "errore")
        readonly property real room: root.width - 2 * Theme.gap
        TxButton {
            text: "＋ Aggiungi materiale"
            width: entries.toSort.length > 0 ? Math.round((entries.room - entries.spacing) * 0.6) : entries.room
            hint: "Porta dei file fra quelli in arrivo, senza far partire niente: poi «Smista» (⇧⌘K). Una cartella intera, con le sottocartelle: trascinala qui, o File › Aggiungi una cartella di materiale…"
            onClicked: root.materialAsked()
        }
        TxButton {
            visible: entries.toSort.length > 0
            width: entries.room - entries.spacing - Math.round((entries.room - entries.spacing) * 0.6)
            text: "Smista " + entries.toSort.length
            primary: true
            hint: "Riconosce ciò che è in arrivo e propone un piano: lezioni nuove, da completare, già nel corso"
            onClicked: Workspace.sortMaterial(entries.toSort.map(q => q.file))
        }
    }
    // i file trascinati sull'albero vanno in arrivo, come con «Aggiungi materiale»
    DropArea {
        anchors.fill: parent
        onDropped: drop => { if (drop.hasUrls) Workspace.addMaterial(Workspace.localPaths(drop.urls)) }
    }

    TxScroll {
        anchors.fill: parent
        anchors.topMargin: entries.height + 2 * Theme.gap
        contentHeight: column.implicitHeight + Theme.gap
        Column {
            id: column
            width: root.width

            // i lavori aperti: un piano da approvare, in corso, o con l'esito da leggere
            GroupTitle { text: "Lavori"; visible: Workspace.jobs.length > 0 }
            Repeater {
                model: Workspace.jobs
                TreeRow {
                    required property var modelData
                    file: (modelData.run ? "lavoro:" : "piano:") + modelData.id     // avviato: la finestra del lavoro
                    name: modelData.title
                    detail: modelData.state === "piano" ? "da approvare" : modelData.state === "esito" ? "esito"
                          : !modelData.run || Workspace.run.id !== modelData.id ? "in corso"
                          : ({ in_corso: "in corso", in_pausa: "si ferma", fermato: "fermato", interrotto: "interrotto", finito: "esito" })[Workspace.run.state] || "in corso"
                    dot: modelData.state === "piano" ? Theme.warn : modelData.state === "esito" ? Theme.good : Theme.accent
                }
            }
            GroupTitle { text: "Argomenti" }
            TxLabel {
                visible: Workspace.lessons.length === 0
                x: Theme.gap + 4
                width: parent.width - 2 * Theme.gap - 8
                height: implicitHeight + Theme.gap
                text: "Ancora nessun argomento."
                color: Theme.textFaint
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Repeater {
                model: Workspace.lessons
                Column {
                    id: lessonBlock
                    required property var modelData
                    readonly property bool hasInside: modelData.sources.length > 0 || modelData.pieces.length > 0
                    readonly property bool open: root.openLessons[modelData.file] === true
                    width: column.width
                    TreeRow {
                        readonly property var modelData: lessonBlock.modelData
                    file: modelData.file
                    name: modelData.title
                    number: ""
                    detail: modelData.detail
                    dot: modelData.done ? Theme.good : root.dotColor(modelData.state)
                    done: modelData.done
                    status: modelData.status || ""
                    reviews: modelData.rows
                        lesson: true
                        arrow: !lessonBlock.hasInside ? " " : lessonBlock.open ? "▾" : "▸"
                        onArrowClicked: {
                            const all = Object.assign({}, root.openLessons)
                            all[modelData.file] = !lessonBlock.open
                            root.openLessons = all
                        }
                    }
                    // dentro: le sue lezioni, con la data e gli approfondimenti, poi le sue fonti (ciò che si rivede sta nel
                    // menu, «Rivedi»)
                    Repeater {
                        model: lessonBlock.open ? lessonBlock.modelData.pieces : []
                        TreeRow {
                            required property var modelData
                            indent: 22
                            file: lessonBlock.modelData.file
                            line: modelData.line
                            name: modelData.name
                            detail: modelData.detail
                            status: modelData.deepenings.length > 0 ? "Approfondimenti: " + Array.from(modelData.deepenings).join(", ") : ""
                        }
                    }
                    Repeater {
                        model: lessonBlock.open ? lessonBlock.modelData.sources : []
                        TreeRow {
                            required property var modelData
                            indent: 22
                            file: modelData.file
                            name: modelData.name
                            detail: "fonte"
                        }
                    }
                }
            }
            FileGroup {
                // ogni file ha uno stato: nel piano, in lavorazione, da riconoscere, non riconosciuto
                // (il perché nel suggerimento), da smistare. «Smista» sta sopra, accanto ad Aggiungi materiale
                title: "In arrivo"
                files: Workspace.queue
                visible: files.length > 0
                action: files.some(q => q.state === "errore") ? "Riprova" : ""
                onActionAsked: Workspace.sortMaterial(files.filter(q => q.state === "errore").map(q => q.file))
            }
            FileGroup { title: "Documento"; files: Workspace.documentFiles }
            // le fonti originali usate, con le lezioni che le usano; «Gestisci» mostra le figlie di ognuna
            FileGroup {
                title: "Fonti"
                files: Workspace.originals
                visible: files.length > 0
                action: "Gestisci"
                onActionAsked: root.fileChosen("fonti:")
            }
            // ci si trascinano file: restano del progetto, e nessuno li cambia
            Item {
                width: column.width
                height: docs.height
                FileGroup {
                    id: docs
                    title: docsDrop.containsDrag ? "Da consultare: lascia qui" : "Da consultare"
                    files: Workspace.documents
                }
                DropArea {
                    id: docsDrop
                    anchors.fill: parent
                    onDropped: drop => { if (drop.hasUrls) Workspace.addDocuments(Workspace.localPaths(drop.urls)) }
                }
            }
            // gli esiti dei piani eseguiti: il titolo a sinistra, quando a destra; si aprono impaginati
            GroupTitle { text: "Esiti"; visible: Workspace.outcomes.length > 0 }
            Repeater {
                model: Workspace.outcomes
                TreeRow {
                    required property var modelData
                    file: modelData.file
                    name: modelData.name
                    detail: modelData.detail
                }
            }
            FileGroup { title: "Immagini"; files: Workspace.images; open: false; visible: files.length > 0 }
        }
    }
}
