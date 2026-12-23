import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Texfix

// Il Setup di macOS e Linux: le stesse pagine di quello di Windows (installer/Texfix.iss). Una pagina alla volta:
// inizio (o la scelta, se Texfix c'è già), dove, programmi, lavoro, fine; oppure disinstalla, lavoro, fine.
ApplicationWindow {
    id: window
    width: 600
    height: 460
    minimumWidth: 520
    minimumHeight: 420
    visible: true
    title: "Installazione di Texfix"
    color: Theme.window

    property string page: Setup.before !== "" ? "scelta" : "inizio"
    property bool removing: false                      // si sta disinstallando
    property bool withData: false
    property string notice

    readonly property var pages: ({
        "inizio": { title: "Installa Texfix " + Setup.version, next: "Avanti" },
        "scelta": { title: "Texfix è già installato", next: "Avanti" },
        "dove": { title: "Dove lo metto?", next: "Avanti" },
        "programmi": { title: "Programmi che Texfix usa", next: "Installa" },
        "disinstalla": { title: "Disinstalla Texfix", next: "Disinstalla" },
        "lavoro": { title: removing ? "Disinstallo Texfix" : "Installo Texfix", next: "" },
        "fine": { title: Setup.problem !== "" ? "Non riuscito" : removing ? "Texfix è disinstallato" : "Texfix è installato",
                  next: Setup.problem !== "" || removing ? "Chiudi" : "Apri Texfix" }
    })

    function start() {
        if (Setup.appOpen()) {
            notice = "Texfix è aperto: chiudilo, poi riprova."
            return
        }
        page = "lavoro"
        if (removing)
            Setup.uninstall(withData)
        else
            Setup.install()
    }
    function next() {
        notice = ""
        if (page === "inizio" || page === "scelta") {
            page = removing ? "disinstalla" : "dove"
        } else if (page === "dove") {
            notice = Setup.objection()
            if (notice === "")
                Setup.listPrograms()                   // poi `listed`
        } else if (page === "programmi" || page === "disinstalla") {
            start()
        } else if (page === "fine") {
            if (pages.fine.next === "Apri Texfix")
                Setup.openApp()
            window.close()
        }
    }
    function back() {
        notice = ""
        page = page === "programmi" ? "dove" : Setup.before !== "" ? "scelta" : "inizio"
    }

    Component.onCompleted: removing = Setup.before !== "" && Setup.proposal === ""
    onClosing: close => { close.accepted = !Setup.busy }

    Connections {
        target: Setup
        function onListed() { if (Setup.missing) window.page = "programmi"; else window.start() }
        function onDone() { window.page = "fine" }
    }
    Shortcut { sequences: ["Return", "Enter"]; enabled: next.visible && next.enabled; onActivated: window.next() }

    component Words: TxLabel {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    // Una scelta: quadrata se è sì o no, tonda se è una fra più
    component Pick: Item {
        id: pick
        property string text
        property bool checked
        property bool round: false
        signal toggled()
        Layout.fillWidth: true
        implicitHeight: Theme.rowHeight
        opacity: enabled ? 1 : 0.55
        Rectangle {
            id: mark
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            radius: pick.round ? 8 : 4
            color: pick.checked ? Theme.accent : Theme.surface
            border.width: pick.checked ? 0 : 1
            border.color: Theme.textFaint
            TxLabel {
                visible: pick.checked
                anchors.centerIn: parent
                width: 16
                horizontalAlignment: Text.AlignHCenter
                text: pick.round ? "●" : "✓"
                color: Theme.onAccent
                font.pixelSize: pick.round ? 7 : 11
            }
        }
        TxLabel {
            anchors { left: mark.right; leftMargin: Theme.gap; right: parent.right; verticalCenter: parent.verticalCenter }
            text: pick.text
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: pick.toggled() }
    }

    FolderDialog {
        id: folderDialog
        title: "Dove metto Texfix?"
        onAccepted: { window.notice = ""; Setup.chooseFolder(selectedFolder) }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 3 * Theme.gap
            Layout.bottomMargin: 2 * Theme.gap
            spacing: 2 * Theme.gap
            Image { source: "qrc:/icone/texfix.png"; sourceSize: Qt.size(112, 112); Layout.preferredWidth: 56; Layout.preferredHeight: 56 }
            TxLabel { Layout.fillWidth: true; text: window.pages[window.page].title; font.pixelSize: 22; font.weight: Font.DemiBold }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 3 * Theme.gap
            Layout.rightMargin: 3 * Theme.gap
            spacing: Theme.gap

            // inizio
            Words {
                visible: window.page === "inizio"
                text: "Dagli appunti di ogni tipo ad appunti LaTeX da studiare.\n\nScegli dove metterlo e quali installare dei programmi che mancano. Per aggiornarlo, ripararlo o disinstallarlo si riapre questo Setup."
            }
            // scelta
            Words { visible: window.page === "scelta"; text: "C'è la versione " + Setup.before + ". Che cosa vuoi fare? I tuoi progetti e le tue preferenze restano dove sono." }
            Pick { visible: window.page === "scelta" && Setup.proposal !== ""; round: true; text: Setup.proposal; checked: !window.removing; onToggled: window.removing = false }
            Pick { visible: window.page === "scelta"; round: true; text: "Disinstalla Texfix"; checked: window.removing; onToggled: window.removing = true }
            // dove
            RowLayout {
                visible: window.page === "dove"
                Layout.fillWidth: true
                spacing: Theme.gap
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: Theme.rowHeight
                    radius: Theme.radius
                    color: Theme.surface
                    border.width: 1
                    border.color: Theme.border
                    TxLabel { anchors.fill: parent; anchors.leftMargin: Theme.gap; anchors.rightMargin: Theme.gap; text: Setup.folder; elide: Text.ElideMiddle }
                }
                TxButton { text: "Cambia…"; enabled: !Setup.busy; onClicked: folderDialog.open() }
            }
            Pick { visible: window.page === "dove"; Layout.topMargin: Theme.gap; text: "Aggiungi un'icona sulla scrivania"; checked: Setup.desktop; onToggled: Setup.desktop = !Setup.desktop }
            Pick { visible: window.page === "dove" && Setup.hasMenu; text: "Aggiungi al menu delle applicazioni"; checked: Setup.menu; onToggled: Setup.menu = !Setup.menu }
            // programmi
            Words {
                visible: window.page === "programmi"
                text: "Alcuni mancano: quali installo? Senza TeX i documenti non si compilano; senza Claude Code l'agente non lavora. TeX può richiedere parecchi minuti."
            }
            Repeater {
                model: window.page === "programmi" ? Setup.programs : []
                Pick {
                    required property var modelData
                    enabled: !modelData.present
                    text: modelData.name + (modelData.present ? ": c'è già" : "")
                    checked: modelData.wanted
                    onToggled: Setup.want(modelData.key, !modelData.wanted)
                }
            }
            // disinstalla
            Words { visible: window.page === "disinstalla"; text: "Tolgo Texfix da " + Setup.folder + ". I tuoi progetti restano dove sono, e così i programmi che Texfix usa." }
            Pick {
                visible: window.page === "disinstalla"
                text: "Cancella anche le preferenze e la libreria di stili e profili (non si recuperano)"
                checked: window.withData
                onToggled: window.withData = !window.withData
            }
            // lavoro
            Words { visible: window.page === "lavoro"; text: Setup.what }
            Rectangle {
                visible: window.page === "lavoro"
                Layout.fillWidth: true
                implicitHeight: 8
                radius: 4
                color: Theme.selected
                Rectangle { width: Math.max(8, parent.width * Setup.percent / 100); height: 8; radius: 4; color: Theme.accent }
            }
            Words { visible: window.page === "lavoro"; color: Theme.textMuted; text: Setup.percent + "%" + (Setup.left !== "" ? ", " + Setup.left : "") }
            // fine
            Words {
                visible: window.page === "fine"
                text: Setup.problem !== "" ? Setup.problem
                    : window.removing ? "I tuoi progetti sono dov'erano."
                    : (Setup.failed.length > 0 ? "Questi programmi però non si sono installati:\n  · " + Array.from(Setup.failed).join("\n  · ") + "\nRiapri il Setup per riprovare, o installali a mano.\n\n" : "")
                      + "Se non l'hai mai fatto, apri un terminale e lancia «claude» una volta: serve per l'accesso dell'agente."
            }
            Words { visible: text !== ""; text: Setup.busy && window.page === "dove" ? "Controllo quali programmi ci sono già…" : window.notice; color: Setup.busy ? Theme.textMuted : Theme.bad }
        }
        Item { Layout.fillHeight: true }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 1.5 * Theme.gap
            spacing: Theme.gap
            Item { Layout.fillWidth: true; implicitHeight: Theme.rowHeight }
            TxButton { visible: ["dove", "programmi", "disinstalla"].includes(window.page); enabled: !Setup.busy; text: "Indietro"; onClicked: window.back() }
            TxButton { id: next; visible: text !== ""; enabled: !Setup.busy; primary: true; text: window.pages[window.page].next; onClicked: window.next() }
            TxButton { visible: window.page !== "fine" && window.page !== "lavoro" || window.pages.fine.next === "Apri Texfix" && window.page === "fine"; enabled: !Setup.busy; text: window.page === "fine" ? "Chiudi" : "Annulla"; onClicked: window.close() }
        }
    }
}
