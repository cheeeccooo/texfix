import QtQuick
import Texfix

// La rilettura delle revisioni (dubbi e correzioni, figure, impaginazione): quando i file cambiano, l'albero si rifà, una
// lezione è toccata, la cronologia fa un passo o un lavoro finisce. Più segnali vicini fanno una rilettura sola: di una lezione, se tutti
// dicono quella; di tutto, altrimenti. Mentre la vista non si vede niente; quando torna in vista, tutto.
// reread(scope, reveal): scope «» tutto o il file di una lezione; reveal dopo ⌘Z (portare in vista ciò che è cambiato).
// Mentre si scorre (still falso) niente si rilegge: dopo. Durante un lavoro, che scrive di continuo, rileggere tutto al
// più ogni due secondi; una lezione sola (una decisione) subito.
Item {
    id: reloader
    visible: false
    property bool active: true
    property bool still: true
    signal reread(string scope, bool reveal)
    property real lastFull: 0
    onStillChanged: if (still) Qt.callLater(flush)
    Timer { id: spaced; interval: 2000; onTriggered: reloader.flush() }

    property string pending: "-"                       // «-» niente; «» tutto; un file: quella lezione
    property bool revealChange: false
    function later(scope, reveal) {
        pending = pending === "-" ? scope : pending === scope ? scope : ""
        if (reveal)
            revealChange = true
        Qt.callLater(flush)
    }
    function flush() {
        if (pending === "-" || !active || !still)
            return
        if (pending === "" && Workspace.busy && Date.now() - lastFull < spaced.interval) {
            if (!spaced.running)
                spaced.start()
            return
        }
        const scope = pending, reveal = revealChange
        pending = "-"
        revealChange = false
        reread(scope, reveal)
        if (scope === "")
            lastFull = Date.now()
    }
    function reload() { later("") }
    Component.onCompleted: reload()
    onActiveChanged: if (active) reload()

    Connections { target: Workspace; function onFilesChanged() { reloader.later("") } }
    Connections { target: Workspace; function onTreeChanged() { reloader.later("") } }
    Connections { target: Workspace; function onLessonTouched(file) { reloader.later(file) } }
    Connections { target: Workspace; function onStepped() { reloader.later("", true) } }
    // un lavoro finito: ciò che scrive in build/ (rese delle figure, pagine in piccolo) il guardiano dei file non lo vede
    Connections { target: Workspace; function onBusyChanged() { if (!Workspace.busy) reloader.later("") } }
}
