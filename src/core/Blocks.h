#pragma once
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

// I blocchi di una lezione: ogni unità del .tex (un riquadro, una figura, un tratto di testo fra gli uni e gli altri)
// ha un marcatore su una riga a sé, subito prima:
//
//     % @L6.3 · appunti.pdf p.2
//
// L6.3 è il terzo blocco nato nella lezione 6 e resta suo anche se il blocco cambia file; dopo il «·» da dove viene
// (fonte e pagina, o righe di un .tex), vuoto se non si sa. È un commento: TeX non lo vede. Regola strutturale.
namespace tx::blocks {

struct Block {
    QString id, source;                    // «L6.3»; «appunti.pdf p.2»
    QString kind, title;                   // il nome dell'ambiente, «figura» o «testo»; il titolo del riquadro
    int line = 0, endLine = 0;             // le righe del blocco (da 1), marcatore escluso
    int marker = 0;                        // la riga del marcatore; 0 se non ce l'ha
    QList<int> pages() const;              // le pagine dette nella fonte (p.2, pp.2-3)
};

// Quali ambienti sono unità: i riquadri dello stile, gli ambienti delle figure, e quelli che sono una figura solo se
// dentro c'è un disegno (`center`: un testo centrato non è una figura). L'unica regola: la usano anche figures:: e
// l'impaginazione (Style::units()).
struct Units {
    QStringList boxes;
    QStringList figures{"figure"};
    QStringList drawn{"center"};
};
// Il disegno che c'è in un pezzo di LaTeX, fuori dai commenti: «tikzpicture», «circuitikz», «axis», «includegraphics» o
// «imgslot» (il primo che si trova); vuoto se nessuno. Chi cerca solo codice da ridisegnare guarda quale.
QString drawingIn(const QString &tex);
// Una riga che apre ciò che segue e va con lui: un titolo (\section, \subsection, \subsubsection), \lezione,
// \approfondimento, un \label su una riga sua. Non è un blocco a sé, e un a capo prima del blocco va prima di lei.
bool opens(QStringView line);
// Una riga che chiude un paragrafo di testo: vuota, un commento (anche un marcatore), ciò che apre un blocco, l'inizio o
// la fine di un ambiente, una formula in display, una voce d'elenco, \paragraph, una didascalia, un'immagine.
bool endsParagraph(QStringView line);

QList<Block> parse(const QString &tex, const Units &units);
// L'unico modo di leggere un marcatore: quello di una riga (anche senza numero, «% @L · fonte»), o niente.
struct Marker {
    QString id;                            // «L6.3»; vuoto se non ha ancora il numero
    QString source;                        // «appunti.pdf p.2»; vuoto se non lo dice
};
std::optional<Marker> markerOf(const QString &line);
// Il nome della fonte di un marcatore, senza pagine o righe: «appunti.pdf p.2» → «appunti.pdf».
QString sourceName(const QString &source);
// I nomi delle fonti che i marcatori di un testo nominano, una volta ciascuna, in ordine.
QStringList sourcesNamed(const QString &tex);
// Ha almeno un marcatore (una ricerca veloce, poi la riga).
bool hasMarkers(const QString &tex);

// I segni delle figure di Texfix: «% img <nome>» in fondo alla riga del \begin di una figura (il nome è della lezione e un
// numero, «src4-02»). L'unica lettura: il segno da scrivere, il nome del segno di una riga (vuoto se non ne ha), i nomi
// di un testo in ordine, una riga senza il segno, un nome cambiato in un altro.
QString figureSign(const QString &id);
QString figureOf(const QString &line);
QStringList figuresIn(const QString &tex);
QString withoutFigureSign(const QString &line);
QString renameFigure(const QString &tex, const QString &from, const QString &to);
// Un testo con un marcatore dei blocchi o un segno di figura: chi sostituisce dei pezzi di una lezione (core/Fix) non lo
// tocca, altrimenti il blocco o la figura perdono il loro posto.
bool carriesMarks(const QString &text);
QString markerLine(const QString &id, const QString &source);
// Un marcatore a ogni blocco che non ce l'ha, con il numero dopo l'ultimo della lezione; un marcatore senza numero
// («% @L · fonte p.2», come lo scrive l'agente) prende il suo e tiene la fonte. `source` dice da dove viene
// il blocco; *next è il prossimo numero (entra ed esce), per marcare più pezzi di fila.
QString mark(const QString &tex, int lesson, const Units &units, const std::function<QString(const Block &)> &source = {},
             int *next = nullptr);

}
