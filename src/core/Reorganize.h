#pragma once
#include "core/Project.h"

#include <QList>

// La struttura del corso: un file per argomento, con dentro i pezzi delle lezioni (`\lezione{N}{data}` davanti a
// ciascuno). Le sezioni (ciò che sta fra un \subsection e il successivo; i \paragraph restano dentro) con la lezione da
// cui vengono; dove va una lezione nuova; l'ordine degli argomenti.
namespace tx::reorganize {

struct Section {
    QString id;                            // «src/src3.tex#2»: il file e il posto nel file
    int lesson = 0;
    QString date, title;
    QStringList lines;                     // dal \subsection (compreso) fino alla sezione dopo
};
// Le sezioni di tutto il corso, nell'ordine del documento, ognuna con la lezione del \lezione che la precede.
QList<Section> sections(const Project &project);
// Una lezione appena scritta (un file nel documento): il suo contenuto va in fondo all'argomento `topic`, o diventa un
// argomento nuovo con il titolo `title` subito dopo `after` (vuoto: in fondo), con `\lezione{N}{data}` davanti.
// `after` «^»: prima di tutti. Vuoto se è andata.
QString place(const Project &project, const QString &lesson, const QString &topic, const QString &title, const QString &after = {});
// Dove va un argomento nuovo che fa parte di un gruppo (gli argomenti nuovi di uno stesso piano, con lo stesso `after`,
// nell'ordine del piano: `group` i titoli, `rank` il suo posto): subito dopo il più vicino prima di lui già collocato,
// o subito prima del più vicino dopo, se no `after`. Così l'ordine è quello del piano qualunque sia l'ordine in cui le
// lezioni sono pronte. Non contano come collocate le lezioni che aspettano ancora un posto (`src/srcN.tex`).
QString anchor(const Project &project, const QStringList &group, int rank, const QString &after);
// Riordina gli argomenti del documento: quelli il cui titolo (il primo \section) è in `titles` prendono quell'ordine,
// nei posti che avevano; gli altri restano dove sono. Sposta solo le righe \input di main.tex. Vero se ha cambiato.
bool reorder(const Project &project, const QStringList &titles);

}
