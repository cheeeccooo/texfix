// La finestra del lavoro di «Avvia»: avviarlo, riprenderlo, annullarlo, e ciò che chi guarda vede (cantieri, chiamate,
// passi), da runEvent; si legge di nuovo alla riapertura (loadRun, vista.json).
#include "Workspace.h"
#include <QJsonObject>

#include "core/Concepts.h"
#include "core/Figures.h"
#include "core/Files.h"
#include "core/Fix.h"
#include "core/Git.h"
#include "core/Layout.h"
#include "core/Model.h"
#include "core/NewLesson.h"
#include "core/Pages.h"
#include "core/Plans.h"
#include "core/AgentTools.h"
#include "core/Profiles.h"
#include "core/Provenance.h"
#include "core/Blocks.h"
#include "core/Course.h"
#include "core/Review.h"
#include "core/Run.h"
#include "core/Rules.h"
#include "core/Sort.h"
#include "core/Sources.h"
#include "core/TexSource.h"
#include "core/StyleSwitch.h"
#include "core/SyncTex.h"
#include "core/Usage.h"
#include "core/Worker.h"
#include "core/Words.h"

#include <QCoreApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QProcess>
#include <QThreadPool>

#include <QDir>
#include <cmath>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonDocument>
#include <QDate>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTime>
#include <QUrl>

using namespace tx;

namespace {
using words::plural;
}
// la finestra del lavoro vuota: cantieri, chiamate, passi, flussi, esito

void Workspace::startSortPlan(const QString &id)
{
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (const QString state = plans::load(m_project, id).value("stato").toString(); state != "piano")
        return say(state == "esito" ? QStringLiteral("Questo lavoro è già stato fatto.") : QStringLiteral("Questo piano non si può avviare."));
    if (limited(runTitle(id), [this, id] { startSortPlan(id); }))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    // un lavoro nuovo: la finestra comincia vuota; quello di prima, se c'era e non era archiviato, va fra gli esiti
    if (!m_run.id.isEmpty() && m_run.id != id && m_run.state == "finito")
        archivePlan(m_run.id);
    m_run.id = id;
    m_run.clear();
    m_run.worked = 0;
    QJsonObject plan = plans::load(m_project, id);
    if (plan.value("formato").toString() != "concetti") {     // un piano dell'agente: la stima dei suoi compiti
        const sort::Estimate guess = sort::estimate(m_project, plan, m_settings.quality);
        plan["stima"] = guess.total();
        plan["stima_parti"] = QJsonObject{{"lezioni", 0}, {"agente", guess.agent}};
        plans::save(m_project, id, plan);
    }
    m_run.estimate = plan.value("stima").toDouble();
    startRun(id);
}

void Workspace::startRun(const QString &id)
{
    m_run.started = QDateTime::currentMSecsSinceEpoch();   // da qui il tempo lavorato cresce
    m_run.state = QStringLiteral("in_corso");
    m_run.until = {};
    m_run.connection = false;
    m_run.outcome.clear();
    emit runChanged();
    emit runOpened(id);
    startJob(runTitle(id), [this, id, project = m_project, settings = m_settings, style = m_style, last = m_run.lastId()](JobControl *control) {
        control->callsAfter(last);                    // ripreso: le chiamate e i passi nuovi non prendono il posto dei vecchi
        const run::Result result = run::execute(project, settings, style, id, control);
        return std::function<void()>([this, result] { runFinished(result); });
    }, true);
    refreshTree();                                     // le righe in arrivo dicono che sono in lavorazione
}

void Workspace::runFinished(const run::Result &result)
{
    checkpoint(runTitle(m_run.id));                     // tutto il lavoro è un passo solo
    loadSettings();                                    // i pacchetti chiesti dalle figure
    const QJsonObject state = run::load(m_project, m_run.id);
    if (m_run.started > 0)
        m_run.worked += QDateTime::currentMSecsSinceEpoch() - m_run.started;
    m_run.started = 0;
    if (state.isEmpty()) {                             // non è partito: il progetto è com'era
        m_run.state.clear();
        m_run.id.clear();
        say(result.failure);
    } else if (result.stopped) {
        m_run.state = m_closing ? QStringLiteral("interrotto") : QStringLiteral("fermato");
        if (!m_closing && !result.failure.isEmpty())   // fermato da sé (una fonte che non si apre): il perché, in barra e in Attività
            say(result.failure);
        if (m_closing) {                               // chiuso il programma: alla riapertura si riprende con un clic
            QJsonObject s = state;
            s["stato"] = "interrotto";
            run::save(m_project, m_run.id, s);
        }
    } else {
        m_run.state = QStringLiteral("finito");
    }
    if (m_run.state == "fermato" || m_run.state == "interrotto")
        m_run.still();                                    // come alla riapertura: la percentuale non cambia
    m_run.until = QDateTime::fromString(state.value("pausa").toString(), Qt::ISODate);
    m_run.connection = state.value("pausa_per").toString() == "connessione";
    m_run.cap = state.value("pausa_per").toString() == "tetto";
    if (!m_run.state.isEmpty()) {
        QStringList lines;
        for (const QJsonValue &v : state.value("fatto").toArray())
            lines << v.toString().left(1).toUpper() + v.toString().mid(1) + '.';
        for (const Convert::Lesson &lesson : result.converted.lessons) {
            if (lesson.file.isEmpty()) {
                if (!lesson.failure.isEmpty())
                    lines << QStringLiteral("%1: non convertita (%2).").arg(lesson.source, lesson.failure);
                continue;
            }
            QStringList open;
            if (lesson.doubts)
                open << plural(lesson.doubts, "dubbio", "dubbi");
            if (lesson.corrections)
                open << plural(lesson.corrections, "aggiunta o correzione", "fra aggiunte e correzioni");
            if (lesson.figures)
                open << plural(lesson.figures, "figura da inserire", "figure da inserire");
            if (lesson.layoutOpen)
                open << plural(lesson.layoutOpen, "mossa di impaginazione da rivedere", "mosse di impaginazione da rivedere");
            if (lesson.errors)
                open << plural(lesson.errors, "errore", "errori");
            if (lesson.rows)
                open << plural(lesson.rows, "riga fuori misura", "righe fuori misura");
            lines << QStringLiteral("%1: %2.").arg(lesson.title, open.isEmpty() ? QStringLiteral("niente da rivedere") : open.join(", "));   // il numero era provvisorio
        }
        for (const QJsonValue &v : state.value("compiti").toArray()) {
            const QJsonObject t = v.toObject();
            if (t.value("stato").toString() == "fatta")
                lines << QStringLiteral("%1: fatte.").arg(t.value("titolo").toString());
        }
        lines += result.lines;
        if (result.stopped && !m_closing)
            lines << QStringLiteral("In pausa: ciò che è fatto resta, anche a metà, e si riprende da lì con «Riprendi».");
        if (!result.failure.isEmpty())
            lines << result.failure;
        m_run.outcome = QVariantMap{{"lines", lines}, {"cost", words::dollars(state.value("costo").toDouble())},
                                   {"minutes", words::number(result.minutes, 1)}};
        if (!m_closing)
            say(result.stopped ? QStringLiteral("%1: in pausa. «Riprendi» continua da lì.").arg(runTitle(m_run.id))
                : plans::load(m_project, m_run.id).value("formato").toString() != "concetti"
                    ? QStringLiteral("%1: %2.").arg(runTitle(m_run.id), plural(result.tasksDone, "parte fatta", "parti fatte"))
                    : QStringLiteral("Aggiungi materiale: %1, %2.").arg(plural(result.converted.written(), "lezione scritta", "lezioni scritte"),
                                                                       plural(result.tasksDone, "lezione completata dall'agente", "lezioni completate dall'agente")));
    }
    saveRunView();
    emit runChanged();
    refreshTree();
    emit filesChanged();
    if (!m_closing && (result.converted.written() > 0 || result.tasksDone > 0))
        m_compiler.compileDocument();                  // dà lo stato alle lezioni nuove e cambiate
}

// Il nome del lavoro di «Avvia»: Aggiungi materiale per il piano dei concetti, il titolo per un piano dell'agente.
QString Workspace::runTitle(const QString &id) const
{
    const QJsonObject plan = plans::load(m_project, id);
    return plan.isEmpty() || plan.value("formato").toString() == "concetti" ? QStringLiteral("Aggiungi materiale") : plan.value("titolo").toString();
}

void Workspace::resumeRun()
{
    if (m_run.id.isEmpty() || (m_run.state != "fermato" && m_run.state != "interrotto"))
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (limited(runTitle(m_run.id), [this] { resumeRun(); }))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    startRun(m_run.id);
}

void Workspace::undoRun()
{
    if (m_run.id.isEmpty() || busy())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    QString error;
    const QString id = m_run.id;
    const QStringList changed = run::undo(m_project, id, &error);
    if (!error.isEmpty())
        return say(error);
    checkpoint(runTitle(id) + QStringLiteral(" annullato"));
    m_run.id.clear();
    m_run.state.clear();
    emit runChanged();
    refreshTree();
    emit filesChanged();
    m_compiler.compileDocument();
    say(QStringLiteral("Il progetto è tornato com'era prima di «Avvia» (%1). Il piano è di nuovo da avviare.").arg(plural(changed.size(), "file", "file")));
    emit planReady(id);                                // il piano, di nuovo da leggere e avviare
}

void Workspace::closeRun()
{
    if (!m_run.id.isEmpty() && m_run.state == "finito")
        archivePlan(m_run.id);
}

bool Workspace::resumable() const
{
    if (!hasProject() || jobRunning())
        return false;
    return !m_run.id.isEmpty() && (m_run.state == "fermato" || m_run.state == "interrotto");
}

void Workspace::loadRun()
{
    const QStringList ids = run::started(m_project);
    if (ids.isEmpty())
        return;
    m_run.id = ids.first();
    const QJsonObject state = run::load(m_project, m_run.id);
    const QString saved = state.value("stato").toString();
    m_run.state = saved == "finito" ? QStringLiteral("finito") : saved == "fermato" ? QStringLiteral("fermato") : QStringLiteral("interrotto");
    m_run.until = QDateTime::fromString(state.value("pausa").toString(), Qt::ISODate);
    m_run.connection = state.value("pausa_per").toString() == "connessione";
    m_run.cap = state.value("pausa_per").toString() == "tetto";
    m_run.estimate = state.value("stima").toDouble();
    // fermo per il limite o per il tetto (non per una pausa dell'utente né per la rete): riparte da sé quando la finestra si
    // azzera, anche se nel frattempo il programma è stato chiuso
    if (m_run.state == "fermato" && m_run.until.isValid() && !m_run.connection)
        QTimer::singleShot(0, this, [this, until = m_run.until, cap = m_run.cap] {
            later(runTitle(m_run.id), [this] { resumeRun(); }, until, QStringLiteral("lavoro:") + m_run.id, cap);
        });
    m_run.loadView(m_project);
    emit runChanged();
}



void Workspace::saveRunView() const
{
    if (hasProject())
        m_run.save(m_project);
}


void Workspace::runEvent(const QJsonObject &e)
{
    m_run.event(e);
    if (!m_runTimer.isActive())
        m_runTimer.start();
}

QVariantMap Workspace::run() const
{
    return m_run.view(m_project, runTitle(m_run.id), m_pausedUntil, m_pauseConnection, m_pauseCap, m_offline);
}

QVariantMap Workspace::runCall(int id) const { return m_run.call(m_project, id); }
