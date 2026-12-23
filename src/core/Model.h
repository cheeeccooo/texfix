#pragma once
#include <atomic>
#include "core/Job.h"

#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QProcess>

#include <functional>
#include <QList>
#include <QString>
#include <QStringList>

namespace tx {

// Le chiamate al modello: ognuna è un `claude -p` senza strumenti e senza impostazioni, con il solo contesto che le
// si dà (Claude Code locale, con l'abbonamento dell'utente). Al più `parallelCalls()` insieme, in tutto il programma.
class Model {
public:
    static constexpr int PARALLEL = 6;                 // il massimo, con la velocità «Veloce»

    // La velocità dei lavori: quante chiamate al modello insieme e quanti agenti di un lavoro insieme (core/Run). Più
    // piano non costa meno: consuma la finestra di utilizzo più lentamente. Si cambia anche mentre un lavoro gira:
    // vale per ciò che parte dopo. pace: «piano» (2 chiamate, 1 agente), «normale» (4, 1), «veloce» (6, 2).
    static void setPace(const QString &pace);
    static QString pace();
    static int parallelCalls();
    // la velocità a parole, dai suoi numeri: «2 chiamate e un agente alla volta», «6 chiamate e due agenti insieme»
    static QString paceWords(const QString &pace);
    static int parallelAgents();

    struct Call {                                      // una chiamata fatta: che cosa è costata
        QString stage, tag, model, effort;
        double seconds = 0, cost = 0;
        int input = 0, output = 0;
        bool ok = false;
    };

    // quality: veloce | bilanciata | massima (Settings::quality). directory: dove gira il processo.
    Model(const QString &quality, const QString &directory, JobControl *control);

    // Una chiamata. stage dice quale modello e quanto impegno (outline, transcribe, verify, figure, fix, decide…);
    // parts sono testi e percorsi di .png, nell'ordine in cui il modello li vede. Con un JobControl il limite di
    // utilizzo ferma il lavoro (JobControl::pause, LimitPause) e la chiamata si rifà alla ripresa; senza, LimitReached. Lancia anche Stopped
    // o std::runtime_error. Con un JobControl manda gli eventi della chiamata e, se c'è dove, ne lascia il registro.
    QString ask(const QString &stage, const QString &system, const QStringList &parts, const QString &tag = {});

    QList<Call> calls() const;
    double cost() const;

    static QString modelFor(const QString &quality, const QString &stage);
    static QString nameOf(const QString &model);           // per chi legge: «claude-opus-5-6» → «Opus 5.6»
    static QString effortFor(const QString &quality, const QString &stage);
    // le fasi per chi guarda un lavoro: il ruolo di una chiamata («Trascrizione», «Errori e righe») e su che cosa lavora
    // («blocco 3», «figura 2»), dalla fase e dall'etichetta. Le fasi sono queste: outline, transcribe, verify, figure, fix,
    // fix2, fix3, decide, integrate, concepts, map, program.
    static QString roleOf(const QString &stage, const QString &tag);
    static QString whatOf(const QString &stage, const QString &tag);
    // Il blocco ```lang di una risposta (vuoto se manca) e il suo JSON (lancia std::runtime_error se non si legge).
    static QString block(const QString &text, const QString &lang);
    static QJsonValue json(const QString &text);
    // Il CLI `claude`, comune alle chiamate, all'agente di un lavoro e alla chat: il programma (TEXFIX_CLAUDE nelle prove,
    // un finto modello), la riga di stream-json con il messaggio dell'utente (testo, o le parti con le immagini), e
    // l'attesa a piccoli passi: «Ferma» (control) o il tempo massimo fermano il processo e la sua famiglia; tick a ogni passo.
    static QString program();
    static QByteArray userLine(const QJsonValue &content);
    static void await(QProcess &process, JobControl *control, qint64 maxMs, const std::function<void()> &tick = {});
    // Le righe di stream-json che il CLI scrive, lette in un modo solo (chiamate, agente dei lavori, chat): ognuna aggiorna
    // l'utilizzo (usage::record), la conversazione e il risultato; feed restituisce le righe intere arrivate, per chi ne
    // vuole di più (il flusso dell'agente, il testo della chat).
    struct Lines {
        QString session;                   // la conversazione, appena il CLI la dice
        QString model;                     // il modello che risponde, con la versione (si chiede solo la famiglia)
        QJsonObject result;                // la riga del risultato, se è arrivata
        QByteArray pending;                // ciò che non è ancora una riga intera
        QList<QJsonObject> feed(const QByteArray &bytes);
        QString text() const;              // il testo del risultato
    };
    // Il limite di utilizzo detto dal CLI, nel risultato (se è breve) o negli errori: vero, con l'ora e la frase da dire.
    static bool limitIn(const QString &text, const QString &errors, QDateTime *until, QString *said);
    // Un messaggio di limite di utilizzo raggiunto (della chiamata o dell'agente) e l'ora in cui riprende.
    static bool limit(const QString &text, QDateTime *until = nullptr);
    // L'utilizzo di Claude adesso, con `/usage` del CLI: risponde senza modello e senza costo (usage::fromReport). Le
    // finestre sono di tutto l'account: ciò che si usa fuori da Texfix (un'altra chat, Claude Code) Texfix lo vede così.
    // Vero se il CLI l'ha detto. Se un CLI non lo conosce e lo manda al modello (costa), non lo si chiede più.
    static bool checkUsage();
    static bool reportUnknown() { return s_noReport; }
    // La connessione. offline: un messaggio di rete che manca («Connection error», «ENOTFOUND»…); online: api.anthropic.com
    // risponde (curl, al più 8 s; TEXFIX_RETE=assente|presente lo decide nelle prove). awaitOnline: aspetta che torni,
    // guardando ogni 15 s, al più maxMs; false se non torna, se il lavoro si ferma per un altro motivo o senza un lavoro.
    // Lancia Stopped. Una chiamata senza rete aspetta lì e si rifà; dopo OFFLINE_WAIT il lavoro si ferma come per il limite.
    static constexpr qint64 OFFLINE_WAIT = 10 * 60 * 1000;
    static bool offline(const QString &text);
    static bool online();
    static bool awaitOnline(JobControl *control, qint64 maxMs = OFFLINE_WAIT);

private:
    static inline std::atomic<bool> s_noReport{false};
    QString m_quality, m_directory;
    JobControl *m_control;
    mutable QMutex m_mutex;
    QList<Call> m_calls;
};

}
