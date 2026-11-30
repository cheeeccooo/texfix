#pragma once
#include "core/Project.h"

#include <QDate>
#include <QList>

// La struttura del corso: un file per argomento (il primo \section è il suo titolo). Dentro, i pezzi delle lezioni: un
// pezzo comincia con `\lezione{N}{data}` e va fino al \lezione dopo; una lezione senza data è `\lezione{}{}`. In fondo a
// un pezzo possono stare degli approfondimenti, `\approfondimento{titolo}`: ciò che lo approfondisce senza essere stato
// spiegato quel giorno. Dentro un argomento i pezzi con la data vanno in ordine di data; i numeri delle lezioni sono
// l'ordine delle date in tutto il corso (renumber), e nel PDF si legge solo la data.
namespace tx::course {

// Un pezzo di lezione dentro un argomento: le righe [first, last] del file (da 0), con il \lezione compreso.
struct Piece {
    int number = 0;                        // 0: senza numero (una lezione senza data)
    QString date;                          // GG/MM/AAAA; vuota: senza data
    int first = 0, last = 0;
    QStringList deepenings;                // i titoli dei suoi approfondimenti, in ordine
};
// I pezzi di un file, in ordine. Ciò che sta prima del primo \lezione non è un pezzo (il titolo, un'introduzione).
QList<Piece> pieces(const QString &text);
// La data di una lezione come dato, «05/10/2026»: letta (non valida se non è una data) e scritta. L'unico posto.
QDate dateOf(const QString &text);
QString dateText(const QDate &date);
// Il nome del pezzo in cui cade una riga (da 1) di un argomento, per chi guarda; vuoto se l'argomento ha una lezione sola.
QString pieceAt(const QList<Piece> &pieces, int line);
// Il nome di un pezzo per chi guarda: «Lezione 3 · 5 ottobre 2026», o «Senza data».
QString nameOf(const Piece &piece);

struct Section {
    QString id;                            // «src/src3.tex#2»: il file e il posto nel file
    int lesson = 0;
    QString date, title;
    QStringList lines;                     // dal \subsection (compreso) fino alla sezione dopo
};
// Le sezioni di tutto il corso, nell'ordine del documento, ognuna con la lezione del \lezione che la precede.
QList<Section> sections(const Project &project);

// Dove va una lezione appena scritta.
struct Where {
    QString topic;                         // il file di un argomento che c'è; vuoto: un argomento nuovo
    QString title;                         // il titolo dell'argomento nuovo (vuoto: quello della lezione)
    QString after;                         // l'argomento nuovo va subito dopo questo file; «^» in testa; vuoto in fondo
    QString deepening;                     // non vuoto: è un approfondimento con questo titolo, in fondo alla lezione della
                                           // stessa data (o, senza data, dello stesso numero) dell'argomento
};
// Una lezione appena scritta (un file nel documento, con il suo `\lezione{N}{data}`) va nel suo posto e il suo file si
// toglie. In un argomento che c'è: se ha già un pezzo della stessa data il contenuto va in fondo a quel pezzo (prima dei
// suoi approfondimenti), altrimenti diventa un pezzo nuovo prima del primo con una data più tardi o senza data (senza
// data, in fondo). Un approfondimento va in fondo al pezzo del suo giorno, con il suo titolo al posto del primo \subsection.
// Un argomento nuovo si ricorda con il suo titolo (newTopic): un'altra lezione per un argomento nuovo con lo stesso titolo
// va in quello. Vuoto se è andata; `placed`: il file in cui è andata.
QString place(const Project &project, const QString &lesson, const Where &where, QString *placed = nullptr);
// Il file di un argomento nuovo nato da place con quel titolo, se c'è ancora.
QString newTopic(const Project &project, const QString &title);
// Dove va un argomento nuovo che fa parte di un gruppo (gli argomenti nuovi di uno stesso piano, con lo stesso `after`,
// nell'ordine del piano: `group` i titoli, `rank` il suo posto): subito dopo il più vicino prima di lui già collocato,
// o subito prima del più vicino dopo, se no `after`. Così l'ordine è quello del piano qualunque sia l'ordine in cui le
// lezioni sono pronte.
QString anchor(const Project &project, const QStringList &group, int rank, const QString &after);
// Riordina gli argomenti del documento: quelli in `files` prendono quell'ordine, nei posti che avevano; gli altri restano
// dove sono. Sposta solo le righe \input di main.tex. Vero se ha cambiato.
bool reorder(const Project &project, const QStringList &files);
// I numeri delle lezioni: l'ordine delle date in tutto il corso (lo stesso giorno, lo stesso numero); senza data nessun
// numero. Riscrive solo le righe \lezione che cambiano. Quante ne ha cambiate.
int renumber(const Project &project);

}
