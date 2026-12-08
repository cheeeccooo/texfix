#pragma once
#include <functional>
#include <QSet>
#include <QWaitCondition>
#include <QMutex>
#include "core/Model.h"
#include "core/Project.h"
#include "core/Settings.h"
#include "core/Style.h"

#include <QJsonObject>
#include <QList>

// Le figure del progetto: un registro solo, salvataggi/figure.json. Il nome di una figura resta per sempre
// (<lezione>-NN) ed è scritto nella lezione accanto al suo posto: «\begin{…} % img src4-02». La lezione di una figura
// è il .tex che ha quel segno, non la fonte.
namespace tx::figures {

struct Figure {
    QString id;                            // «src4-02»
    QString source;                        // il nome della fonte
    int page = 0;                          // la pagina della fonte (da 1)
    QList<double> box;                     // dove sta nella pagina: x0, y0, x1, y1 fra 0 e 1
    QString description, width;            // «0.7\linewidth»
    QString state = "da_inserire";         // da_inserire | disegnata | ritagliata | scritta (com'era nella lezione)
    QString note;                          // perché non è stata inserita
    double cost = 0;
    QString decision;                      // vuoto: da rivedere; «accettata»
    QList<QList<double>> erase;            // il cancellino: zone della pagina da coprire di bianco nel ritaglio
    bool boxChosen = false;                // il riquadro l'ha scelto l'utente: si ritaglia esatto, senza margine
};

QList<Figure> all(const Project &project);
Figure find(const Project &project, const QString &id);
void save(const Project &project, const Figure &figure);          // aggiunge o aggiorna
// La lezione che ha il segno della figura (vuoto se nessuna) e quante figure di una lezione restano da inserire o da
// rivedere (non ancora accettate).
QString lessonOf(const Project &project, const QString &id);
int pending(const Project &project, const QString &lesson);

// Mette il contenuto al posto della figura nella sua lezione (fra il \begin con il segno e il suo \end).
QString place(const Project &project, const QString &id, const QString &content);

// Ridisegna la figura in TikZ dalla pagina della fonte: disegno, prova di compilazione, revisione sulla resa. La
// inserisce nella lezione se compila. Vuoto se è andata; altrimenti il perché (e resta il segnaposto).
// «instruction»: che cosa cambiare, detto dall'utente con «Rigenera» (il disegnatore vede anche il disegno com'è).
QString draw(const Project &project, const Settings &settings, const Style &style, Model &model, Figure figure, const QString &pageImage,
             const QString &instruction = {});
// Ritaglia la figura dalla pagina della fonte in imgs/<nome>.png, coprendo di bianco le zone del cancellino, e la
// inserisce. Il disegno che c'era resta in salvataggi/figure/<nome>.tex.
QString crop(const Project &project, Figure figure, const QString &pageImage);

// Le figure di un .tex di un altro autore, dopo che la lezione è scritta. «Tieni» (Settings::texFigures): il codice
// dell'autore resta, asciugato (via commenti e righe vuote) solo se la resa è identica, e un disegno più largo della
// colonna si restringe quanto basta. «Ridisegna»: il disegnatore la rifà
// nello stile del progetto guardando la resa del codice; entra nel registro come le altre.
struct Authored {
    int kept = 0, fitted = 0, redrawn = 0, failed = 0;
    int tidied = 0;                        // quelle asciugate (contate anche fra le tenute o le adattate)
};
Authored authored(const Project &project, const Settings &settings, const Style &style, Model &model, const QString &lesson, const QString &source);

// Dov'è la resa di una figura per mostrarla: il ritaglio, o l'ultima prova di disegno (vuoto se non c'è).
QString preview(const Project &project, const Figure &figure);

// Le immagini che una lezione include da fuori di imgs/ (quelle di un documento, in build/lavori/documenti/) si copiano
// in imgs/<lezione>-dNN.<ext> e la lezione le include da lì: build/ si rifà, imgs/ resta. Quante ne ha portate.
int bringImages(const Project &project, const QString &lesson);

// Rivedi figure. Tutte le figure delle lezioni sono nel registro: quelle scritte fuori da Converti (a mano, dall'agente,
// portate da fuori) ci entrano con `adopt`, che dà loro il segno sulla riga del \begin (quante).
int adopt(const Project &project, const Style &style);
// Le figure delle lezioni ancora senza segno.
int unadopted(const Project &project, const Style &style);
// La didascalia della figura nella lezione (il comando dello stile, o \caption), com'è scritta; vuota se non ce l'ha.
QString caption(const Project &project, const Style &style, const QString &id, const QString &lesson = {});
// Il codice della figura nella lezione (fra il \begin con il segno e il suo \end).
QString code(const Project &project, const QString &id, const QString &lesson = {});
// Vero se il disegno della figura è quello dell'autore, com'era: il suo codice (senza commenti né spazi) sta tale e quale
// nel .tex che il marcatore del suo blocco nomina. Così Rivedi figure lo sa anche per le figure tenute con «Tieni il
// codice» o copiate dall'agente, che il registro conosce solo come «scritta».
bool fromAuthor(const Project &project, const QString &id, const QString &lesson = {});
// Da dove viene: «fonte» (una pagina di una fonte, con il riquadro), «autore» (il codice di un .tex di un altro autore,
// ridisegnato), vuoto (scritta così).
QString origin(const Project &project, const Figure &figure);
// La resa della figura com'è nella lezione, compilata da sola: il PNG se c'è già per questo codice (vuoto se no).
// `render` la fa (falso se non compila). Con `lesson` (la lezione in cui sta, se chi chiama la sa già) non la si cerca
// fra tutte: Rivedi figure le rilegge tutte a ogni decisione.
QString rendered(const Project &project, const QString &id, const QString &lesson = {});
bool render(const Project &project, const QString &id);
// Il disegno (TikZ, circuito…) che contiene la riga `line` di una lezione, anche se non è nel registro: il suo codice, e
// la sua resa composta da sola (con `make` la fa se manca; vuota se non c'è o non compila). Per Rivedi dubbi.
QString drawingCode(const Project &project, const QString &lesson, int line);
// Il disegno più esterno che tocca le righe first..last (da 1; anche la riga che lo apre e quella che lo chiude): gli
// indici (da 0) di queste due righe, {-1, -1} se nessuna riga sta in un disegno. L'unica regola: drawingCode, e «Sistemo
// errori e righe» per un disegno più largo della colonna.
std::pair<int, int> drawingAround(const QStringList &lines, int first, int last);
// `from` e `to`: il disegno con il passo `from` scritto `to` (una lettura di un dubbio), senza toccare la lezione.
QString drawingAt(const Project &project, const QString &lesson, int line, bool make, const QString &from = {}, const QString &to = {});
// L'originale da mettere accanto: il pezzo della pagina della fonte nel riquadro, o la resa del codice dell'autore.
// `original` lo fa (dalla pagina della fonte, se la figura viene da lì); `originalPath` dice dov'è (vuoto se non c'è).
QString originalPath(const Project &project, const Figure &figure);
bool original(const Project &project, const Figure &figure, const QString &pageImage);
// L'ultimo disegno della figura (salvataggi/figure/<nome>.tex): resta anche quando si passa al ritaglio.
QString drawing(const Project &project, const QString &id);
// Rimette nella lezione l'ultimo disegno (dopo un ritaglio). Vuoto se è andata.
QString useDrawing(const Project &project, const QString &id);
// Accetta la figura com'è (o la riapre).
void decide(const Project &project, const QString &id, bool accepted);
// Il prompt del disegnatore, in tre parti.
QString prompt(const Settings &settings, const Style &style);

// Le figure delle lezioni come le mostra Rivedi figure: nell'ordine dei loro segni, con la lezione, la riga (da 1), il
// numero dentro la lezione e la lezione dell'argomento in cui cadono. Solo quelle del registro; only: una lezione sola.
struct Placed {
    Figure figure;
    QString lesson, piece;
    int line = 0, number = 0;
};
QList<Placed> placed(const Project &project, const QString &only = {});
// Le righe del disegno dentro una figura (`inner`: le righe fra \begin e \end, indici da 0): un tikzpicture o un
// circuitikz con i \resizebox e \scalebox che lo avvolgono, o un'immagine (\includegraphics, \imgslot) fino alla fine
// delle sue graffe. L'unica regola: la usano il ridisegno e la misura di una figura nell'impaginazione.
bool drawingSpan(const QStringList &inner, int *from, int *to);
// Un disegno più largo della colonna si restringe alla sua larghezza, le proporzioni restano: `code` (il disegno com'è
// scritto) dentro un \resizebox, con `indent` per le righe che lo avvolgono. L'unica regola: la usano le rese delle figure
// e «Sistemo errori e righe».
QString fitToColumn(const QString &code, const QString &indent = {});


// La pagina intera della fonte da cui viene una figura (vuota se non viene da una pagina); make: la fa se non c'è (le
// pagine di una fonte si fanno una volta, anche con più figure insieme).
QString pageImage(const Project &project, const Figure &figure, bool make);

// «Ridisegno le figure»: la coda che il lavoro svuota, al più tante figure insieme quante chiamate permette la velocità
// dei lavori; ci si aggiunge anche mentre gira, e ogni figura pronta si dice subito (each). Il limite di utilizzo ferma il
// lavoro: ciò che non è finito resta in coda per la ripresa (run rilancia LimitPause); «Ferma» la svuota.
class Queue {
public:
    struct Item {
        QString id, how, instruction;      // how: «ridisegna» o «ritaglia»
    };
    struct Outcome {
        int done = 0, failed = 0;
        double cost = 0;
        bool stopped = false, more = false; // more: aggiunte mentre il lavoro chiudeva
    };
    void start(const Item &first);         // un lavoro nuovo: la coda è lei sola, i conti da capo
    bool add(const Item &item);            // falso se c'è già
    bool drawing(const QString &id) const; // in coda o a metà
    QSet<QString> drawing() const;
    // Svuota la coda; each(id, perché non è riuscita) dal thread che finisce la figura.
    Outcome run(const Project &project, const Settings &settings, const Style &style, JobControl *control,
                const std::function<void(const QString &, const QString &)> &each);

private:
    mutable QMutex m_lock;
    QWaitCondition m_wake;
    QList<Item> m_queue;
    QSet<QString> m_drawing;
    int m_done = 0, m_failed = 0;
    double m_cost = 0;
};

}
