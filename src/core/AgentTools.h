#pragma once
#include "core/Job.h"
#include "core/Project.h"
#include "core/Settings.h"
#include "core/Style.h"

#include <QJsonArray>
#include <QJsonObject>

// Ciò che l'app dà all'agente (Claude Code locale): strumenti veri, non comandi da terminale né righe convenute.
// L'agente li chiama con il protocollo degli strumenti (MCP, JSON-RPC a righe); li esegue il programma, sul progetto
// aperto. L'agente non ha una shell: niente Python, pdflatex o git.
namespace tx::agent {

QJsonArray tools();                                    // nome, descrizione e forma degli argomenti di ogni strumento
// Esegue uno strumento. Restituisce il testo per l'agente; *error dice se non è andata.
QString call(const Project &project, const Style &style, const QString &name, const QJsonObject &arguments, JobControl *control, bool *error);
// Una riga del protocollo: la risposta da mandare indietro, o vuoto se la riga non ne vuole (una notifica).
// only: gli strumenti che chi chiama vede e può usare (vuoto: tutti).
QByteArray handle(const Project &project, const Style &style, const QByteArray &request, JobControl *control = nullptr, const QStringList &only = {});
// apri e avvia li esegue la finestra (app/Chat): qui si controllano gli argomenti. Restituisce il perché non va (vuoto se
// va); *title dice all'utente che cosa si fa, *costly se usa il modello (allora, salvo «Autonomo», si chiede conferma).
QString checkAction(const Project &project, const QString &name, const QJsonObject &arguments, QString *title = nullptr, bool *costly = nullptr);
// Il prompt di sistema dell'agente: che cosa può fare e come, le regole editoriali, lo stile.
QString systemPrompt(const Settings &settings, const Style &style);

// L'agente dentro un lavoro (un piano già approvato, senza chat): fa il compito fino in fondo, senza piani né domande; la sua
// ultima risposta è l'esito per l'utente. Ha i file e gli strumenti di WORKER_TOOLS.
QString workerPrompt(const Settings &settings, const Style &style);
inline const QStringList WORKER_TOOLS{"stato_progetto", "compila_lezione", "dubbi", "segnala_dubbio", "chiudi_lezione"};
// L'agente della chat non scrive niente: legge, spiega e porta l'utente ai flussi di Texfix (apre, avvia, mette in arrivo,
// consegna un piano che gli agenti di un lavoro eseguono, propone profilo e stile). Più la conferma.
inline const QStringList CHAT_TOOLS{"stato_progetto", "dubbi", "avvisi", "apri", "avvia", "aggiungi_materiale", "consegna_piano",
                                    "proponi_profilo", "proponi_stile", "conferma"};

// Una richiesta di permesso dell'agente (lo strumento e i suoi argomenti) tocca un file fuori dal progetto?
bool outside(const QString &root, const QJsonObject &input);
// Tocca il profilo o lo stile del progetto (salvataggi/profilo.md, un .sty, una descrizione, le proposte)? Quelli
// l'agente non li scrive mai: li propone (proponi_profilo, proponi_stile) e l'utente decide.
bool guarded(const QString &root, const QJsonObject &input);
// L'unica regola dei permessi dell'agente (la richiesta del CLI: lo strumento e i suoi argomenti). Fuori dal progetto no,
// per tutti; il profilo e lo stile si leggono e non si scrivono. L'agente di un lavoro (worker): i file del progetto e i suoi
// strumenti di Texfix, nient'altro. La chat: in «Autonomo» sì da sé, negli altri modi chiede all'utente.
struct Permission {
    enum Kind { Allow, Deny, Ask } kind = Deny;
    QString message;                       // per l'agente, quando è no
    QString note;                          // per l'utente, nella chat, quando è no
    QJsonObject reply(const QJsonObject &input) const;   // la risposta per il CLI (allow con l'input, o deny con il perché)
};
Permission permission(const QString &root, const QString &tool, const QJsonObject &input, bool worker, bool autonomous = false);

// Le procedure della chat su profilo e stile: «crea-profilo», «migliora-profilo», «crea-stile», «migliora-stile».
QString procedureMessage(const Project &project, const QString &kind);
// Le proposte che l'agente ha consegnato e che l'utente non ha ancora deciso (in salvataggi/proposte/).
constexpr const char *PROPOSALS = "salvataggi/proposte";
// Le proposte che aspettano l'utente (al più una di profilo e una di stile): com'è ora e come diventa.
struct Proposal {
    QString kind;                          // «profilo» | «stile»
    QString name, now, proposed;
    bool fresh = false;                    // nuovo: va anche nella libreria
};
QList<Proposal> proposals(const Project &project);
// Accetta una proposta: i file al loro posto nel progetto, se è nuova anche nella libreria (con un nome libero), la proposta
// tolta. `note`: che cosa dire all'utente (la libreria); per lo stile `name` è il suo nome. Vuoto se è andata.
QString acceptProfile(const Project &project, QString *note);
QString acceptStyle(const Project &project, QString *name, QString *note);
void discardProposal(const Project &project, const QString &kind);

// Gli strumenti senza la finestra: `Texfix --strumenti-progetto <cartella>` legge le richieste da stdin e risponde su
// stdout, sul progetto su disco. Li usa l'agente di un lavoro: solo WORKER_TOOLS, e alle richieste di permesso risponde
// da sé (sì dentro il progetto, no fuori).
int serve(const QString &root);

}
