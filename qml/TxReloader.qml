import QtQuick
import Texfix

// La rilettura delle revisioni (dubbi e correzioni, figure, impaginazione): quando i file cambiano, l'albero si rifà, una
// lezione è toccata, la cronologia fa un passo o un lavoro finisce. Più segnali vicini fanno una rilettura sola: di una lezione, se tutti
// dicono quella; di tutto, altrimenti. Mentre la vista non si vede niente; quando torna in vista, tutto.
// reread(scope, reveal): scope «» tutto o il file di una lezione; reveal dopo ⌘Z (portare in vista ciò che è cambiato).
Item {
    id: reloader
    visible: false
    property bool active: true
    signal reread(string scope, bool reveal)

    property string pending: "-"                       // «-» niente; «» tutto; un file: quella lezione
    property bool revealChange: false
    function later(scope, reveal) {
        pending = pending === "-" ? scope : pending === scope ? scope : ""
        if (reveal)
            revealChange = true
        Qt.callLater(flush)
    }
    function flush() {
        if (pending === "-" || !active)
            return
        const scope = pending, reveal = revealChange
        pending = "-"
        revealChange = false
        reread(scope, reveal)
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
