import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Texfix

// Gestisci fonti (la scheda «fonti:», da Progetto › Gestisci fonti… o da «Gestisci» sul gruppo Fonti dell'albero).
// Ogni fonte originale con le figlie che lo smistamento ne ha fatto: i pezzi con le pagine o i concetti presi, a che
// cosa servono, la lezione che li usa; ogni figlia dice tutti i suoi genitori. In cima si sceglie quali originali
// vedere: uno, alcuni o tutti; con più di uno, le figlie di uno qualsiasi o solo quelle nate da tutti insieme.
Rectangle {
    id: root
    color: Theme.window
    signal closeAsked()
    signal reviewAsked(string what)                    // apre un file o una lezione in una scheda

    property int revision: 0
    Connections { target: Workspace; function onTreeChanged() { root.revision++ } }
    readonly property var map: revision >= 0 ? Workspace.sourceMap() : ({})
    readonly property var originals: map.originals ? Array.from(map.originals) : []
    readonly property var pieces: map.children ? Array.from(map.children) : []
    property var chosen: []                            // i file degli originali scelti; vuoto: tutti
    property string mode: "una"                        // con più scelti: «una» (di uno qualsiasi) o «tutte» (di tutti insieme)
    readonly property var shown: chosen.length === 0 ? originals : originals.filter(o => chosen.includes(o.file))
    readonly property bool together: chosen.length > 1 && mode === "tutte"
    readonly property var shared: pieces.filter(c => chosen.every(f => Array.from(c.parents).some(p => p.file === f)))
    // le figlie di cui non si trova più nessun genitore
    readonly property var orphans: pieces.filter(c => !Array.from(c.parents).some(p => p.file !== ""))

    function toggle(file) {
        const now = chosen.includes(file) ? chosen.filter(f => f !== file) : chosen.concat([file])
        chosen = originals.filter(o => now.includes(o.file)).map(o => o.file)   // nell'ordine dell'elenco
    }
    function plural(n, one, many) { return n === 1 ? "1 " + one : n + " " + many }

    FileDialog {
        id: versionDialog
        property string used
        title: "La versione nuova della fonte"
        fileMode: FileDialog.OpenFile
        onAccepted: Workspace.newVersion(used, Workspace.localPaths([selectedFile])[0])
    }

    // una fonte originale nel filtro: accesa se scelta
    component Chip: Rectangle {
        id: chip
        property string label
        property bool lit
        signal clicked()
        width: Math.min(chipText.implicitWidth + 2 * Theme.gap, column.width)
        height: Theme.rowHeight
        radius: height / 2
        color: lit ? Theme.accent : chipArea.containsMouse ? Theme.hover : Theme.surface
        border.width: lit ? 0 : 1
        border.color: Theme.border
        TxLabel {
            id: chipText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, chip.width - Theme.gap)
            text: chip.label
            color: chip.lit ? Theme.onAccent : Theme.text
        }
        MouseArea { id: chipArea; anchors.fill: parent; hoverEnabled: true; onClicked: chip.clicked() }
    }

    // Una figlia: il nome (un clic la apre), dove sta, che cosa prende da ogni genitore
    component PieceCard: Rectangle {
        id: card
        property var piece
        property string from                           // il genitore sotto cui si mostra: gli altri si dicono «anche da»
        Layout.fillWidth: true
        implicitHeight: body.implicitHeight + 2 * Theme.gap
        radius: Theme.radius
        color: Theme.surface
        border.width: 1
        border.color: Theme.border
        ColumnLayout {
            id: body
            x: Theme.gap
            y: Theme.gap
            width: card.width - 2 * Theme.gap
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap
                TxLabel {
                    Layout.fillWidth: true
                    text: card.piece.name
                    font.weight: Font.Medium
                    color: nameArea.containsMouse ? Theme.accent : Theme.text
                    MouseArea { id: nameArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.reviewAsked(card.piece.file) }
                }
                TxLabel {
                    text: card.piece.arriving ? "in arrivo" : card.piece.lessons.length === 0 ? "senza lezione" : ""
                    color: card.piece.arriving ? Theme.warn : Theme.textFaint
                    font.pixelSize: Theme.smallSize
                }
                Repeater {
                    model: card.piece.lessons
                    TxLabel {
                        required property var modelData
                        text: modelData.label
                        Layout.maximumWidth: card.width * 0.4
                        color: lessonArea.containsMouse ? Theme.text : Theme.accent
                        font.pixelSize: Theme.smallSize
                        MouseArea { id: lessonArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.reviewAsked(modelData.file) }
                    }
                }
            }
            TxLabel {
                Layout.fillWidth: true
                visible: card.piece.purpose !== ""
                text: "Per «" + card.piece.purpose + "»" + (card.piece.created !== "" ? ", preparata il " + card.piece.created.split("-").reverse().join("/") : "")
                color: Theme.textMuted
                font.pixelSize: Theme.smallSize
            }
            // i concetti uniti di cui fa parte: quelli che vengono anche da altre fonti lo dicono
            TxLabel {
                Layout.fillWidth: true
                visible: (card.piece.units || []).length > 0
                text: "Concetti: " + Array.from(card.piece.units || []).map(u => "«" + u.name + "»"
                          + (u.also.length > 0 ? " (unito con " + Array.from(u.also).join(", ") + ")" : "")).join("; ")
                color: Theme.textMuted
                font.pixelSize: Theme.smallSize
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            // i genitori: tutti, con le pagine o i concetti presi da ognuno
            Repeater {
                model: card.piece.parents
                TxLabel {
                    required property var modelData
                    Layout.fillWidth: true
                    readonly property bool here: modelData.file !== "" && modelData.file === card.from
                    text: (here ? "Da questa" : card.from !== "" ? "Anche da " + modelData.name : "Da " + modelData.name)
                          + (modelData.before ? " (al posto di " + modelData.before + ", la versione di prima)" : "")
                          + (modelData.file === "" ? " (non c'è più fra le fonti usate)" : "")
                          + (modelData.pages !== "" ? ", pagine " + modelData.pages : "")
                          + (modelData.concepts.length > 0 && (card.piece.units || []).length === 0 ? ": " + Array.from(modelData.concepts).join("; ") : "")
                    color: here ? Theme.text : Theme.textMuted
                    font.pixelSize: Theme.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }
        }
    }

    TxScroll {
        anchors.fill: parent
        contentHeight: column.implicitHeight + 4 * Theme.gap
        ColumnLayout {
            id: column
            x: 3 * Theme.gap
            y: 2 * Theme.gap
            width: Math.min(parent.width - 6 * Theme.gap, 1000)
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.gap
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    TxLabel { Layout.fillWidth: true; text: "Progetto"; color: Theme.textMuted; font.pixelSize: Theme.smallSize }
                    TxLabel { Layout.fillWidth: true; text: "Fonti"; font.pixelSize: Theme.textSize + 6; font.weight: Font.DemiBold }
                }
                TxButton { text: "Chiudi"; flat: true; onClicked: root.closeAsked() }
            }
            TxLabel {
                Layout.fillWidth: true
                text: "I file che hai portato e le fonti figlie che Texfix ne ha preparato smistando per concetti: i pezzi che sono "
                      + "diventati una lezione, o una parte di una lezione. Ogni figlia dice da quali originali viene e che cosa ne prende."
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            TxLabel {
                Layout.fillWidth: true
                visible: root.originals.length === 0
                text: "Ancora nessuna fonte usata: il materiale diventa una fonte quando un lavoro lo porta in una lezione."
                color: Theme.textFaint
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            // il filtro: tutte, o gli originali scelti
            Flow {
                Layout.fillWidth: true
                visible: root.originals.length > 1
                spacing: 6
                Chip { label: "Tutte"; lit: root.chosen.length === 0; onClicked: root.chosen = [] }
                Repeater {
                    model: root.originals
                    Chip {
                        required property var modelData
                        label: modelData.name
                        lit: root.chosen.includes(modelData.file)
                        onClicked: root.toggle(modelData.file)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: root.chosen.length > 1
                spacing: Theme.gap
                TxSegmented {
                    choices: [{ value: "una", label: "Figlie di una qualsiasi" }, { value: "tutte", label: "Solo figlie di tutte insieme" }]
                    value: root.mode
                    onChosen: value => root.mode = value
                }
                Item { Layout.fillWidth: true }
            }

            // con più originali e «tutte insieme»: un elenco solo, le figlie che li mettono insieme
            TxLabel {
                Layout.fillWidth: true
                Layout.topMargin: Theme.gap
                visible: root.together
                text: root.shared.length === 0 ? "Nessuna fonte figlia mette insieme tutti gli originali scelti."
                                               : root.plural(root.shared.length, "fonte figlia mette insieme gli originali scelti:", "fonti figlie mettono insieme gli originali scelti:")
                color: Theme.textMuted
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Repeater {
                model: root.together ? root.shared : []
                PieceCard { required property var modelData; piece: modelData; from: "" }
            }

            // un originale per volta, con le sue figlie
            Repeater {
                model: root.together ? [] : root.shown
                ColumnLayout {
                    id: original
                    required property var modelData
                    readonly property var kids: Array.from(modelData.children).map(i => root.pieces[i]).filter(c => c !== undefined)
                    Layout.fillWidth: true
                    Layout.topMargin: 2 * Theme.gap
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.gap
                        TxLabel {
                            Layout.fillWidth: true
                            text: original.modelData.name
                            font.pixelSize: Theme.textSize + 2
                            font.weight: Font.DemiBold
                            color: titleArea.containsMouse ? Theme.accent : Theme.text
                            MouseArea { id: titleArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.reviewAsked(original.modelData.file) }
                        }
                        TxButton { text: "Mostra nella cartella"; flat: true; onClicked: Workspace.revealFile(original.modelData.file) }
                        TxButton {
                            text: "Carica una versione nuova…"
                            hint: "La mette in arrivo con il nome di questa fonte: «Smista» la riconosce come sua versione nuova"
                            onClicked: { versionDialog.used = original.modelData.file; versionDialog.open() }
                        }
                    }
                    TxLabel {
                        Layout.fillWidth: true
                        text: (original.kids.length === 0 ? "Usata intera, senza pezzi" : root.plural(original.kids.length, "fonte figlia", "fonti figlie"))
                              + " · " + (original.modelData.lessons.length === 0 ? "nessun argomento la usa"
                                         : "la usa " + Array.from(original.modelData.lessons).map(l => l.label).join(", "))
                        color: Theme.textMuted
                        font.pixelSize: Theme.smallSize
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                    Repeater {
                        model: original.kids
                        PieceCard { required property var modelData; piece: modelData; from: original.modelData.file }
                    }
                }
            }

            // le figlie senza un originale fra le fonti usate (cancellato, o spostato a mano)
            TxLabel {
                Layout.fillWidth: true
                Layout.topMargin: 2 * Theme.gap
                visible: !root.together && root.chosen.length === 0 && root.orphans.length > 0
                text: "Figlie senza l'originale"
                font.pixelSize: Theme.textSize + 2
                font.weight: Font.DemiBold
            }
            Repeater {
                model: !root.together && root.chosen.length === 0 ? root.orphans : []
                PieceCard { required property var modelData; piece: modelData; from: "" }
            }
        }
    }
}
