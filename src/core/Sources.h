#pragma once
#include "core/Project.h"

#include <QHash>
#include <QList>
#include <QStringList>

// Le fonti originali e le fonti figlie. Smistando per concetti (core/Sort) un file portato dall'utente si divide in
// pezzi, uno per ogni posto in cui vanno i suoi concetti, e un pezzo può mettere insieme più file: l'originale va in
// `fonti/usate/smistate/`, i pezzi in arrivo e poi fra le fonti usate della loro lezione. Chi è figlio di chi lo
// ricorda il registro `salvataggi/fonti.json`, scritto quando il pezzo nasce: i genitori, le loro pagine, i concetti, a
// che cosa serve. I pezzi nati prima del registro si riconoscono dal nome («A · Derivate.tex», figlio di A) e, per
// quelli di più file («insieme · Serie.tex»), dalle righe `% da A` che hanno dentro.
namespace tx::sources {

constexpr const char *REGISTRY = "salvataggi/fonti.json";

struct Parent {
    QString name;                          // il nome del file originale, com'era quando il pezzo è nato
    QString file;                          // dov'è ora, relativo alla radice; vuoto se non si trova più
    QString pages;                         // le pagine prese («3-5, 8»); vuoto per un testo
    QStringList concepts;                  // i concetti presi da lui
};

struct Child {
    QString file, name;                    // dov'è ora
    bool arriving = false;                 // ancora in arrivo (fonti/coda): non è ancora diventato una lezione
    QList<Parent> parents;
    QString purpose;                       // il posto a cui serve: il titolo della lezione nuova o del concetto
    QString created;                       // AAAA-MM-GG; vuoto per un pezzo nato prima del registro
    QStringList lessons;                   // le lezioni che lo usano
};

struct Original {
    QString file, name;
    QString folder;                        // «smistate», «lezione 3», «più lezioni»…
    QStringList lessons;                   // le lezioni che lo usano, da sé o attraverso le figlie, nell'ordine del corso
    QList<int> children;                   // gli indici in Map::children
    QStringList previous;                  // le versioni sostituite (…/precedenti/AAAA-MM-GG nome), dalla più recente
};

struct Map {
    QList<Original> originals;             // per nome
    QList<Child> children;                 // per nome
};

// Le fonti usate e le figlie (anche quelle ancora in arrivo), con le lezioni che le usano. `texts`: i testi delle
// lezioni già letti (chi li ha li passa, gli altri si leggono qui). Una fonte usata è di una lezione se i marcatori dei
// blocchi la nominano o, per data, se sta nella cartella «lezione N».
Map map(const Project &project, bool byTopic, const QHash<QString, QString> &texts = {});

// Il pezzo appena fatto (relativo alla radice) e i suoi genitori, nel registro.
void remember(const Project &project, const QString &child, const QList<Parent> &parents, const QString &purpose);
// Toglie dal registro i pezzi che non ci sono più (per nome).
void forget(const Project &project, const QStringList &children);
// Un nome per un pezzo nuovo in `fonti/coda/` che nessuna fonte ha, in arrivo o usata: due pezzi con lo stesso nome in
// due lezioni sarebbero lo stesso pezzo per il registro (un nome rimasto solo nel registro si riusa: la voce si
// riscrive). Relativo alla radice.
QString freshName(const Project &project, const QString &name);
// Le pagine come si dicono: {3, 4, 5, 8} → «3-5, 8».
QString pageRanges(QList<int> pages);

}
