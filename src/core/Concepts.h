#pragma once
#include "core/Job.h"
#include "core/Model.h"
#include "core/Pages.h"
#include "core/Project.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

// I concetti del materiale (SPEC §3.4): l'unità con cui si smista non è la lezione né il file, ma il concetto (una
// definizione, una derivazione, un circuito e la sua analisi, un esempio, un esercizio). Il modello li ricava leggendo
// tutto, una chiamata per lezione del corso o per fonte nuova, tenuta in build/lavori/concetti/ finché il testo non
// cambia; poi una chiamata fa la mappa: che cosa il materiale nuovo ha in comune con il corso e fra sé, che cosa resta di
// chi si interseca, che cosa è tutto nuovo. Lo stile e l'impaginazione della fonte non contano: solo il contenuto.
namespace tx::concepts {

struct Concept {
    QString id;                            // «L3.2» per una lezione del corso, «A.4» per una fonte nuova: lo dà Texfix
    QString title;                         // poche parole
    QString what;                          // una frase: che cosa dice o fa, con le cose precise
    QString where;                         // dove sta: la sezione, o le pagine
    int from = 0, to = 0;                  // le righe del testo (da 1), o le pagine
    QString date;                          // GG/MM/AAAA: quando il corso l'ha spiegato, se il materiale lo dice
};

// Un concetto unito (il primo passo, le fonti fra loro): ciò che uno studente studia come una cosa sola, con le sue
// versioni nelle fonti nuove. Con più fonti lo decide il modello (unite); con una fonte sola ogni concetto è un'unità.
struct Unit {
    QString id;                            // «U4»: lo dà Texfix
    QString name;                          // poche parole
    QStringList items;                     // gli id dei concetti delle fonti («A.3», «B.1»)
    QString date;                          // GG/MM/AAAA, o vuota
    QString note;                          // se le fonti lo spiegano in modi diversi: che cosa le distingue
    QString proposal;                      // con versioni di fonti diverse: one (una versione sola) | both | skip; vuota altrimenti
    QString dateFrom;                      // la data è dedotta (inferDates): il nome della fonte che non la diceva
    QJsonObject toJson() const;            // com'è scritto nella lettura tenuta e nel piano
};
// Una lezione del corso o una fonte nuova, con i suoi concetti.
struct Holder {
    QString key;                           // «L3», «A»
    QString name;                          // come lo dice il piano: «Argomento 3 · Filtri…», «labss1 · 20 ottobre»
    QString source;                        // la lezione (src/…) o la fonte (fonti/coda/…, anche «file.tex@data»)
    bool course = false;
    QList<Concept> concepts;
    QString failure;                       // perché non si sono letti i concetti
};

// Una fonte che non dice le sue date, ma i cui concetti uniti a quelli di altre fonti sono quasi tutti di un giorno solo,
// è di quel giorno: i suoi concetti soli prendono quella data, con `dateFrom` (decisione dell'utente del 30/11/2026: nel
// piano si vede e si toglie). Quasi tutti: almeno metà dei suoi concetti è unita ad altri, e almeno l'80% di quelli ha la
// stessa data.
void inferDates(QList<Unit> &units, const QList<Holder> &fresh);

// Il testo di una fonte come lo legge il modello (le righe dei concetti si contano lì): di una lezione di un .tex il suo
// testo con le macro dell'autore in testa, di un .tex non diviso il corpo, di un documento il testo; vuoto per le pagine.
QString textOf(const Project &project, const QString &source);
// Le righe di alcuni concetti (from-to, da 1), in ordine, allargate ai paragrafi che toccano (fino alle righe vuote): i
// numeri del modello possono sbagliare di una riga. Solo se il testo ha paragrafi, cioè almeno due blocchi separati da
// righe vuote e nessuno più lungo di PARAGRAPH_LINES righe: il testo di un .docx ha una riga per paragrafo e spesso
// nessuna riga vuota, e allargando un concetto si porterebbe dietro tutto il file.
constexpr int PARAGRAPH_LINES = 15;
QString extract(const QString &text, const QList<std::pair<int, int>> &ranges);

// I concetti di un testo, letto per intero (le righe numerate, per sapere dove sta ogni concetto). Con `dates` anche la
// data in cui è stato spiegato ognuno (`date`: quella che si sa già, per esempio di una lezione di un .tex). Lancia ciò che
// lancia Model se il modello non risponde.
Holder fromText(const Project &project, Model &model, const QString &key, const QString &name, const QString &source,
                const QString &text, bool course, bool dates = false, const QString &date = {});
// I concetti di una fonte a pagine (scansioni, PDF): le pagine intere.
Holder fromPages(const Project &project, Model &model, const QString &key, const QString &name, const QString &source,
                 const Pages &pages, bool dates = false);

// Il primo passo: i concetti delle fonti nuove fra loro, in concetti uniti. Con una fonte sola niente modello (un'unità per
// concetto); con più fonti una chiamata con il modello più forte, tenuta finché le fonti e `previous` (le decisioni
// dell'utente su questo passo) sono gli stessi. Ogni concetto in un'unità sola; vuoto con `failure` se non torna.
QList<Unit> unite(const Project &project, Model &model, const QList<Holder> &fresh, QString *failure, const QString &previous = {});

// La mappa, come la restituisce il modello e la controlla Texfix:
// shared [{name, items [id…], note, proposal: one|both|skip, keep: id}], place [{concepts [id…], into: «L3» | «new»,
// title, date, after, why}], skip [{concepts [id…], why}], order [«L2», «new:titolo», …] (per argomento, solo se un
// altro ordine è più logico). Ogni concetto nuovo sta in place o in skip; quelli in comune anche in shared. previous: la mappa di prima con le decisioni e le istruzioni dell'utente
// («Rivedi piano»), come la legge il modello. program: i temi del programma del corso, in ordine (program()).
// Le versioni nuove (SPEC §3.4): versionOf dice quali fonti nuove sono la versione nuova di una fonte usata (chiave della
// fonte → il suo nome), oldOf quali concetti del corso vengono dalla versione vecchia (id → il nome). Allora il modello
// salta ciò che è uguale, propone «update» (la versione nuova vince) per ciò che è cambiato, e dice in gone [{concepts
// [id del corso…], why}] ciò che la versione nuova non ha più.
// Il secondo passo: i concetti uniti contro il corso. In «place» anche «deepen» [{unit, of: GG/MM/AAAA}]: le unità che sono
// un approfondimento della lezione di quel giorno nell'argomento di arrivo.
QJsonObject map(Model &model, const QList<Holder> &course, const QList<Holder> &fresh, const QList<Unit> &units, QString *failure,
                const QString &previous = {}, const QStringList &program = {}, const QHash<QString, QString> &oldOf = {},
                const QHash<QString, QString> &versionOf = {});

// I temi del programma del corso (Settings::program), in ordine, una riga ciascuno («1. Titolo: che cosa tratta»). Il
// modello lo legge una volta: la risposta resta in build/lavori/concetti/. Vuoto se il corso non ne ha uno.
QStringList program(const Project &project, Model &model);

// Tutto il giro per del materiale in arrivo: i concetti del corso e delle fonti (in parallelo), ciò che è già nel corso
// tale e quale (senza modello: le lezioni di un .tex che il corso contiene), la mappa. Il risultato va anche in
// build/lavori/concetti/ultima-mappa.json.
struct Survey {
    QList<Holder> course, fresh;
    QList<Unit> units;                     // il primo passo
    QStringList known;                     // «labss1 · 29 settembre: già nel corso, nella lezione 1 · …»
    QJsonObject map;
    QString failure;                       // ciò che ferma la mappa (il limite, la rete, una lezione del corso)
    QHash<QString, QString> unread;        // i file nuovi di cui non si legge niente, con il perché: restano fuori, gli altri vanno avanti
    double cost = 0;
    QJsonObject toJson() const;
};
// versions: le fonti nuove che sono la versione nuova di una fonte usata (file in arrivo → l'originale usato).
// previousUnits e previous: le decisioni e le istruzioni dell'utente sul primo e sul secondo passo («Rivedi piano»): il
// primo si rifà solo se ce ne sono per lui. dates: «Riconosci le date delle lezioni».
Survey survey(const Project &project, const QString &quality, const QStringList &files, JobControl *control, const QString &previous = {},
              const QHash<QString, QString> &versions = {}, const QString &previousUnits = {}, bool dates = true);

}
