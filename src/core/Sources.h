#pragma once
#include "core/Project.h"

#include <QHash>
#include <QList>
#include <QStringList>

// Le fonti originali e le fonti figlie. Smistando per concetti (core/Sort) un file portato dall'utente si divide in
// pezzi, uno per ogni posto in cui vanno i suoi concetti, e un pezzo può mettere insieme più file. Usati, gli originali
// stanno in `fonti/usate/`, i pezzi in `fonti/usate/pezzi/` (prima sono in arrivo). Chi è figlio di chi lo ricorda il
// registro `salvataggi/fonti.json`, scritto quando il pezzo nasce: i genitori, le loro pagine, i concetti, a che cosa
// serve. Di quale lezione è una fonte lo dicono i marcatori dei blocchi che la nominano e, per le lezioni chiuse
// dall'agente, il registro (usedBy).
namespace tx::sources {

constexpr const char *REGISTRY = "salvataggi/fonti.json";

struct Parent {
    QString name;                          // il nome del file originale, com'era quando il pezzo è nato
    QString file;                          // dov'è ora, relativo alla radice; vuoto se non si trova più
    QString pages;                         // le pagine prese («3-5, 8»); vuoto per un testo
    QStringList concepts;                  // i concetti presi da lui
};

struct UnitRef {                           // un concetto unito di cui fa parte un pezzo (smistando in due passi)
    QString name;
    QStringList also;                      // le altre fonti originali da cui viene lo stesso concetto (per nome)
};

struct Child {
    QString file, name;                    // dov'è ora
    bool arriving = false;                 // ancora in arrivo (fonti/coda): non è ancora diventato una lezione
    QList<Parent> parents;
    QString purpose;                       // il posto a cui serve: il titolo della lezione nuova o del concetto
    QString created;                       // AAAA-MM-GG
    QStringList lessons;                   // le lezioni che lo usano
    QList<UnitRef> units;                  // i concetti uniti di cui fa parte, in ordine
};

struct Original {
    QString file, name;
    QStringList lessons;                   // le lezioni che lo usano, da sé o attraverso le figlie, nell'ordine del corso
    QList<int> children;                   // gli indici in Map::children
};

struct Map {
    QList<Original> originals;             // per nome
    QList<Child> children;                 // per nome
};

// Le fonti usate e le figlie (anche quelle ancora in arrivo), con le lezioni che le usano. `texts`: i testi delle
// lezioni già letti (chi li ha li passa, gli altri si leggono qui). Una fonte usata è di una lezione se i marcatori dei
// blocchi la nominano o se il registro lo dice (usedBy).
Map map(const Project &project, const QHash<QString, QString> &texts = {});

// Il pezzo appena fatto (relativo alla radice) e i suoi genitori, nel registro.
void remember(const Project &project, const QString &child, const QList<Parent> &parents, const QString &purpose,
              const QList<UnitRef> &units = {});
// Toglie dal registro i pezzi che non ci sono più (per nome).
void forget(const Project &project, const QStringList &children);
// Le fonti (per nome, pezzi o originali) da cui è stata scritta una lezione: lo ricorda il registro, perché l'agente non
// sempre scrive la fonte nei marcatori. Per map valgono come i marcatori.
void usedBy(const Project &project, const QStringList &names, const QString &lesson);
// Un nome per un pezzo nuovo in `fonti/coda/` che nessuna fonte ha, in arrivo o usata: due pezzi con lo stesso nome in
// due lezioni sarebbero lo stesso pezzo per il registro (un nome rimasto solo nel registro si riusa: la voce si
// riscrive). Relativo alla radice.
QString freshName(const Project &project, const QString &name);
// Porta fra le fonti usate un file in arrivo (relativo alla radice): un pezzo del registro in `fonti/usate/pezzi/`, il
// resto in `fonti/usate/`. Se il nome c'è già: un file uguale non si tiene due volte (resta quello che c'era); uno
// diverso prende un nome libero, e il registro lo segue (le sue figlie: quelle ancora in arrivo). Dove sta adesso, relativo alla radice; vuoto se non c'è riuscito.
QString archive(const Project &project, const QString &file);
// Dove sta una fonte dato il suo nome (come lo dicono i marcatori, i dubbi, le figure): fra le usate, i pezzi o in
// arrivo. Relativo alla radice; vuoto se non c'è.
QString find(const Project &project, const QString &name);
// Le pagine come si dicono: {3, 4, 5, 8} → «3-5, 8».
QString pageRanges(QList<int> pages);

}
