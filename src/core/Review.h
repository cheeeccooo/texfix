#pragma once
#include "core/Course.h"
#include "core/Project.h"
#include "core/Model.h"
#include "core/Settings.h"

#include <QList>
#include <QString>
#include <QStringList>

// Ciò che resta da decidere in una lezione dopo una conversione: i dubbi (una lettura incerta, con le letture fra cui
// scegliere) e le aggiunte e correzioni dichiarate dal modello (da tenere o togliere). Ogni decisione è salvata subito:
// i dubbi in salvataggi/dubbi/<lezione>.json, le aggiunte in salvataggi/correzioni.json.
namespace tx::review {

struct Reading {
    QString text, latex;
};
struct Doubt {
    QString id, lesson;                    // «src4-d2», «src/src4.tex»
    QString what, latex, source;           // la domanda; il passo com'è scritto ora; il nome della fonte
    int page = 0;
    int near = 0;                          // senza pagina (un dubbio su tutta la fonte): la pagina più vicina al passo, se
                                           // il modello l'ha cercata
    QList<Reading> readings;               // la prima è quella scritta dal modello
    bool open = true;                      // ancora da decidere (anche se aspetta solo la conferma)
    bool pending = false;                  // corretto a mano o dal modello: aspetta la conferma
    int chosen = -1;                       // la lettura scelta
    QString how;                           // scelta | confermata | corretta | modello
    QString why;                           // perché il modello ha deciso così
    int line = 0;                          // la riga del passo nella lezione; 0 se non si trova una volta sola
    bool moved = false;                    // il passo è cambiato dopo il dubbio (una riga riscritta, un disegno ridotto):
                                           // latex è com'è adesso, e le letture sono portate su di lui (review::carry)
    bool code = false;                     // il passo sta dentro un disegno: si mostra la figura, non il codice
    QStringList parts;                     // in un disegno, di ogni lettura solo ciò che cambia (snippets::differing),
                                           // se è un valore; se cambia il disegno, vuoto: si mostra la figura di ogni lettura
};
QList<Doubt> doubts(const Project &project, const QString &lesson);
// Il passo di un dubbio com'è adesso nel testo: quello ricordato, se c'è una volta sola; se è cambiato dopo, il pezzo che
// ne ha ancora la maggior parte delle righe distintive, nello stesso ordine. Vuoto se non si trova.
QString passageNow(const QString &text, const QString &passage);
// Il cambiamento da `from` a `to` portato su `current`, il passo com'è adesso: `to` se il passo non è cambiato, o se il
// cambiamento è quasi tutto il passo (toglierlo, riscriverlo); altrimenti solo la parte diversa, se la parte di prima
// c'è una volta sola. Vuoto se non si può.
QString carry(const QString &current, const QString &from, const QString &to);
// Sceglie una lettura. Quella già scritta chiude e basta; un'altra riscrive il passo, se si trova una volta sola.
// Vuoto se è andata; altrimenti il perché.
QString choose(const Project &project, const QString &lesson, const QString &id, int reading);
// Rimette il dubbio da decidere; con revert rimette anche il passo com'era.
QString reopen(const Project &project, const QString &lesson, const QString &id, bool revert);

// «Correggo io»: ricorda com'è la lezione adesso; dopo la modifica a mano `change` dice che cosa è cambiato, e
// `confirm` chiude il dubbio. Finché non è confermato resta da decidere.
QString startCorrection(const Project &project, const QString &lesson, const QString &id);
struct Change {
    QStringList before, after;             // le righe tolte e quelle aggiunte
    bool none() const { return before.isEmpty() && after.isEmpty(); }
};
Change change(const Project &project, const QString &lesson, const QString &id);
QString confirm(const Project &project, const QString &lesson, const QString &id);
// «Decidi tu»: una chiamata al modello per il dubbio, con la pagina o il testo della fonte. Scrive la sua lettura nel
// passo, ma il dubbio aspetta la conferma. Se il passo resta com'è lo dice, con il perché. Lancia Stopped e LimitReached.
QString decide(const Project &project, const Settings &settings, Model &model, const QString &lesson, const QString &id);

// Un dubbio nuovo nella lezione, aperto da Texfix o dall'agente di un lavoro (non dalla conversione): `passage` è il passo
// com'è scritto ora, la prima lettura; le altre, con il loro nome, lo sostituiscono se l'utente le sceglie. Il passo deve
// comparire una volta sola nella lezione. Vuoto se è andata; altrimenti il perché.
QString flag(const Project &project, const QString &lesson, const QString &what, const QString &source, const QString &passage,
             const QString &kept, const QList<Reading> &others);

struct Declared {                          // un'aggiunta o una correzione del modello
    QString lesson, kind;                  // addedtext | correction
    QString text, hash;                    // il contenuto, e la sua impronta
    int line = 0;                          // la riga del \begin; 0 se è stata tolta
    QString state;                         // aperta | tenuta | tolta
};
QList<Declared> declared(const Project &project, const QString &lesson);
int declaredIn(const QString &text);        // quante aggiunte e correzioni dichiara un testo
void keep(const Project &project, const QString &lesson, const QString &hash, bool on = true);
void keepAll(const Project &project, const QString &lesson);
QString drop(const Project &project, const QString &lesson, const QString &hash);      // toglie l'ambiente dal file
QString restore(const Project &project, const QString &lesson, const QString &hash);   // lo rimette dov'era

struct Counts {
    int doubts = 0, declared = 0;          // quanti ne restano da decidere
};
Counts counts(const Project &project, const QString &lesson);

// Ciò che Rivedi dubbi o Rivedi correzioni mostra di una lezione: ciò che è già deciso solo nel riepilogo; quanti ne restano aperti, e i pezzi dell'argomento per dire in quale lezione cade ognuno.
struct Shown {
    Lesson lesson;
    int open = 0;
    QList<Doubt> doubts;
    QList<Declared> declared;
    QList<course::Piece> pieces;
};
// section: «dubbi» o «correzioni»; only: una lezione sola (dopo una decisione). Le lezioni senza niente da mostrare no.
QList<Shown> shown(const Project &project, const Settings &settings, const QString &section, bool summary, const QString &only = {});

// Una lezione per chi guarda l'albero: quanto c'è e quanto resta di dubbi, aggiunte e correzioni, figure e mosse di
// impaginazione, se è da impaginare, e lo stato a parole. `compiled` com'è andata l'ultima compilazione (good, warn, bad,
// idle) e `said` il suo riassunto; `text` il testo della lezione.
struct Summary {
    int doubts = 0, doubtsOpen = 0, declared = 0, declaredOpen = 0, figures = 0, figuresOpen = 0, moves = 0, movesOpen = 0;
    bool paginate = false;                 // compila pulita e non è impaginata
    QString status;
    int toReview() const { return doubtsOpen + declaredOpen + figuresOpen; }
};
Summary summarize(const Project &project, const Settings &settings, const QString &lesson, const QString &text, const QString &compiled,
                  const QString &said);

}
