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
    QString name;                          // il nome del file originale, com'era quando il pezzo è nato (o la versione che l'ha sostituito)
    QString file;                          // dov'è ora, relativo alla radice; vuoto se non si trova più
    QString pages;                         // le pagine prese («3-5, 8»); vuoto per un testo
    QStringList concepts;                  // i concetti presi da lui
    QString before;                        // il nome della versione di prima, se una versione nuova l'ha sostituita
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
// Vero se il file è un pezzo del registro (una figlia fatta da Texfix per una lezione), non un originale.
bool isPiece(const Project &project, const QString &file);
// Toglie dal registro i pezzi che non ci sono più (per nome).
void forget(const Project &project, const QStringList &children);
// Le fonti (per nome, pezzi o originali) da cui è stata scritta una lezione: lo ricorda il registro, perché l'agente non
// sempre scrive la fonte nei marcatori. Per map valgono come i marcatori.
void usedBy(const Project &project, const QStringList &names, const QString &lesson);
// Le fonti (per nome) da cui il registro dice che è stata scritta una lezione.
QStringList usedIn(const Project &project, const QString &lesson);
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
// Le versioni nuove che l'utente ha caricato con «Carica una versione nuova…» (file in arrivo → l'originale usato che
// sostituisce), in salvataggi/in-arrivo-versioni.json, finché sono in arrivo: valgono anche con un altro nome o un'altra
// estensione.
constexpr const char *CHOSEN_VERSIONS = "salvataggi/in-arrivo-versioni.json";
QHash<QString, QString> chosenVersions(const Project &project);
void chooseVersion(const Project &project, const QString &file, const QString &used);
// Di quale fonte usata un file in arrivo (relativo alla radice) è la versione nuova, e se è identica: la scelta
// dell'utente, se c'è; se no l'originale usato con lo stesso nome (files::bare: senza maiuscole, spazi e punteggiatura) e la stessa
// estensione. L'unica regola: la usano lo smistamento e la preparazione. Una versione nuova prende il posto della vecchia,
// che si toglie con le figlie che venivano solo da lei; quelle che venivano anche da altre restano e passano alla nuova.
struct Version {
    QString used;                          // relativo alla radice; vuoto: non è la versione di niente
    bool identical = false;
};
Version versionOf(const Project &project, const QString &file);   // relativo alla radice, o un percorso intero
// Una versione nuova prende il posto di `used`: le figlie che venivano solo dalla vecchia si tolgono (i loro nomi), quelle
// con altri genitori restano e il loro genitore diventa la versione nuova, con il nome della vecchia ricordato; le lezioni
// che il registro diceva scritte dalla vecchia (o dalle figlie tolte) passano alla nuova. I nomi delle figlie tolte.
QStringList replace(const Project &project, const QString &used, const QString &fresh);

// Le pagine come si dicono: {3, 4, 5, 8} → «3-5, 8».
QString pageRanges(QList<int> pages);

}
