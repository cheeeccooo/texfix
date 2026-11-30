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
QString plural(int n, const char *one, const char *many)
{
    return QStringLiteral("%1 %2").arg(n).arg(QString::fromUtf8(n == 1 ? one : many));
}
}
void Workspace::startSortPlan(const QString &id)
{
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (limited(runTitle(id), [this, id] { startSortPlan(id); }))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    // un lavoro nuovo: la finestra comincia vuota; quello di prima, se c'era e non era archiviato, va fra gli esiti
    if (!m_runId.isEmpty() && m_runId != id && m_runState == "finito")
        archivePlan(m_runId);
    m_runId = id;
    m_runSites.clear();
    m_runCalls.clear();
    m_runSiteAt.clear();
    m_runCallAt.clear();
    m_runLessonSite.clear();
    m_runStreams.clear();
    m_runSteps.clear();
    m_runStepAt.clear();
    m_runOutcome.clear();
    m_runWorked = 0;
    QJsonObject plan = plans::load(m_project, id);
    if (plan.value("formato").toString() != "concetti") {     // un piano dell'agente: la stima dei suoi compiti
        const sort::Estimate guess = sort::estimate(m_project, plan, m_settings.quality);
        plan["stima"] = guess.total();
        plan["stima_parti"] = QJsonObject{{"lezioni", 0}, {"agente", guess.agent}};
        plans::save(m_project, id, plan);
    }
    m_runEstimate = plan.value("stima").toDouble();
    startRun(id);
}

void Workspace::startRun(const QString &id)
{
    m_runStarted = QDateTime::currentMSecsSinceEpoch();   // da qui il tempo lavorato cresce
    m_runState = QStringLiteral("in_corso");
    m_runUntil = {};
    m_runConnection = false;
    m_runOutcome.clear();
    emit runChanged();
    emit runOpened(id);
    startJob(runTitle(id), [this, id, project = m_project, settings = m_settings, style = m_style, last = lastRunId()](JobControl *control) {
        control->callsAfter(last);                    // ripreso: le chiamate e i passi nuovi non prendono il posto dei vecchi
        const run::Result result = run::execute(project, settings, style, id, control);
        return std::function<void()>([this, result] { runFinished(result); });
    }, true);
    refreshTree();                                     // le righe in arrivo dicono che sono in lavorazione
}

void Workspace::runFinished(const run::Result &result)
{
    checkpoint(runTitle(m_runId));                     // tutto il lavoro è un passo solo
    loadSettings();                                    // i pacchetti chiesti dalle figure
    const QJsonObject state = run::load(m_project, m_runId);
    if (m_runStarted > 0)
        m_runWorked += QDateTime::currentMSecsSinceEpoch() - m_runStarted;
    m_runStarted = 0;
    if (state.isEmpty()) {                             // non è partito: il progetto è com'era
        m_runState.clear();
        m_runId.clear();
        say(result.failure);
    } else if (result.stopped) {
        m_runState = m_closing ? QStringLiteral("interrotto") : QStringLiteral("fermato");
        if (!m_closing && !result.failure.isEmpty())   // fermato da sé (una fonte che non si apre): il perché, in barra e in Attività
            say(result.failure);
        if (m_closing) {                               // chiuso il programma: alla riapertura si riprende con un clic
            QJsonObject s = state;
            s["stato"] = "interrotto";
            run::save(m_project, m_runId, s);
        }
    } else {
        m_runState = QStringLiteral("finito");
    }
    if (m_runState == "fermato" || m_runState == "interrotto")
        stillRun();                                    // come alla riapertura: la percentuale non cambia
    m_runUntil = QDateTime::fromString(state.value("pausa").toString(), Qt::ISODate);
    m_runConnection = state.value("pausa_per").toString() == "connessione";
    m_runCap = state.value("pausa_per").toString() == "tetto";
    if (!m_runState.isEmpty()) {
        const QLocale italian(QLocale::Italian);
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
        m_runOutcome = QVariantMap{{"lines", lines}, {"cost", italian.toString(state.value("costo").toDouble(), 'f', 2)},
                                   {"minutes", italian.toString(result.minutes, 'f', 1)}};
        if (!m_closing)
            say(result.stopped ? QStringLiteral("%1: in pausa. «Riprendi» continua da lì.").arg(runTitle(m_runId))
                : plans::load(m_project, m_runId).value("formato").toString() != "concetti"
                    ? QStringLiteral("%1: %2.").arg(runTitle(m_runId), plural(result.tasksDone, "parte fatta", "parti fatte"))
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
    if (m_runId.isEmpty() || (m_runState != "fermato" && m_runState != "interrotto"))
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (limited(runTitle(m_runId), [this] { resumeRun(); }))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    startRun(m_runId);
}

void Workspace::undoRun()
{
    if (m_runId.isEmpty() || busy())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    QString error;
    const QString id = m_runId;
    const QStringList changed = run::undo(m_project, id, &error);
    if (!error.isEmpty())
        return say(error);
    checkpoint(runTitle(id) + QStringLiteral(" annullato"));
    m_runId.clear();
    m_runState.clear();
    emit runChanged();
    refreshTree();
    emit filesChanged();
    m_compiler.compileDocument();
    say(QStringLiteral("Il progetto è tornato com'era prima di «Avvia» (%1). Il piano è di nuovo da avviare.").arg(plural(changed.size(), "file", "file")));
    emit planReady(id);                                // il piano, di nuovo da leggere e avviare
}

void Workspace::closeRun()
{
    if (!m_runId.isEmpty() && m_runState == "finito")
        archivePlan(m_runId);
}

bool Workspace::resumable() const
{
    if (!hasProject() || jobRunning())
        return false;
    return !m_runId.isEmpty() && (m_runState == "fermato" || m_runState == "interrotto");
}

void Workspace::loadRun()
{
    const QStringList ids = run::started(m_project);
    if (ids.isEmpty())
        return;
    m_runId = ids.first();
    const QJsonObject state = run::load(m_project, m_runId);
    const QString saved = state.value("stato").toString();
    m_runState = saved == "finito" ? QStringLiteral("finito") : saved == "fermato" ? QStringLiteral("fermato") : QStringLiteral("interrotto");
    m_runUntil = QDateTime::fromString(state.value("pausa").toString(), Qt::ISODate);
    m_runConnection = state.value("pausa_per").toString() == "connessione";
    m_runCap = state.value("pausa_per").toString() == "tetto";
    m_runEstimate = state.value("stima").toDouble();
    // fermo per il limite o per il tetto (non per una pausa dell'utente né per la rete): riparte da sé quando la finestra si
    // azzera, anche se nel frattempo il programma è stato chiuso
    if (m_runState == "fermato" && m_runUntil.isValid() && !m_runConnection)
        QTimer::singleShot(0, this, [this, until = m_runUntil, cap = m_runCap] {
            later(runTitle(m_runId), [this] { resumeRun(); }, until, QStringLiteral("lavoro:") + m_runId, cap);
        });
    const QJsonObject view = files::readObject(run::folder(m_project, m_runId) + "/vista.json");
    m_runStarted = 0;
    m_runWorked = qint64(view.value("lavorato").toDouble());
    for (const QJsonValue &v : view.value("cantieri").toArray()) {
        QVariantMap site = v.toObject().toVariantMap();
        m_runSiteAt.insert(site.value("key").toString(), int(m_runSites.size()));
        if (!site.value("file").toString().isEmpty())
            m_runLessonSite.insert(QFileInfo(site.value("file").toString()).completeBaseName(), site.value("key").toString());
        m_runSites << site;
    }
    for (const QJsonValue &v : view.value("chiamate").toArray()) {
        QVariantMap call = v.toObject().toVariantMap();
        if (call.value("state") == "in_corso" || call.value("state") == "riprova")
            call["state"] = "interrotta";
        m_runCallAt.insert(call.value("id").toInt(), int(m_runCalls.size()));
        m_runCalls << call;
    }
    for (const QJsonValue &v : view.value("passi").toArray()) {
        m_runStepAt.insert(v.toObject().value("id").toInt(), int(m_runSteps.size()));
        m_runSteps << v.toObject().toVariantMap();
    }
    stillRun();
    m_runOutcome = view.value("esito").toObject().toVariantMap();
    if (m_runState == "interrotto" && m_runOutcome.isEmpty())
        m_runOutcome = QVariantMap{{"lines", QStringList{QStringLiteral("Il lavoro si è interrotto con la chiusura del programma: ciò che è fatto resta, "
                                                                         "e si riprende da lì con «Riprendi».")}}};
    emit runChanged();
}

void Workspace::stillRun()
{
    // il lavoro non gira: ciò che era a metà aspetta la ripresa (quanto è fatto resta, e conta)
    for (QVariantMap &site : m_runSites) {
        if (site.value("state") != "in_corso")
            continue;
        site["state"] = "da_fare";
        QVariantList phases = site.value("phases").toList();
        for (QVariant &p : phases) {
            QVariantMap m = p.toMap();
            if (m.value("state") == "in_corso")
                m["state"] = "da_fare";
            p = m;
        }
        site["phases"] = phases;
    }
    for (QVariantMap &call : m_runCalls)
        if (call.value("state") == "in_corso" || call.value("state") == "riprova")
            call["state"] = "interrotta";
    for (QVariantMap &step : m_runSteps)
        if (step.value("state") == "in_corso")
            step["state"] = "interrotto";
}

int Workspace::lastRunId() const
{
    int last = 0;
    for (const QVariantMap &call : m_runCalls)
        last = qMax(last, call.value("id").toInt());
    for (const QVariantMap &step : m_runSteps)
        last = qMax(last, step.value("id").toInt());
    return last;
}

void Workspace::saveRunView() const
{
    if (m_runId.isEmpty() || !hasProject() || run::load(m_project, m_runId).isEmpty())
        return;
    QJsonArray sites, calls, steps;
    for (const QVariantMap &site : m_runSites)
        sites.append(QJsonObject::fromVariantMap(site));
    for (const QVariantMap &call : m_runCalls)
        calls.append(QJsonObject::fromVariantMap(call));
    for (const QVariantMap &step : m_runSteps)
        steps.append(QJsonObject::fromVariantMap(step));
    QDir().mkpath(run::folder(m_project, m_runId));
    files::write(run::folder(m_project, m_runId) + "/vista.json",
                 QString::fromUtf8(QJsonDocument(QJsonObject{{"lavorato", double(m_runWorked + (m_runStarted > 0 ? QDateTime::currentMSecsSinceEpoch() - m_runStarted : 0))}, {"cantieri", sites},
                                                             {"chiamate", calls}, {"passi", steps}, {"esito", QJsonObject::fromVariantMap(m_runOutcome)}})
                                       .toJson(QJsonDocument::Compact)));
}

namespace {
const QStringList CONVERT_PHASES{"Scaletta", "Blocchi", "Lezione", "Figure", "Errori e righe", "Impaginazione"};
}

void Workspace::runEvent(const QJsonObject &e)
{
    const QString type = e.value("tipo").toString();
    if (type == "cantiere") {
        QString key = e.value("chiave").toString();
        if (!m_runSiteAt.contains(key) && m_runSiteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;      // una lezione di un .tex: il cantiere è il file
        if (!m_runSiteAt.contains(key)) {
            const QString kind = e.value("genere").toString("converti");
            QVariantList phases;
            for (const QString &name : kind == "converti" ? CONVERT_PHASES : QStringList{"Agente"})
                phases << QVariantMap{{"name", name}, {"state", "da_fare"}, {"done", 0}, {"total", 0}};
            m_runSiteAt.insert(key, int(m_runSites.size()));
            m_runSites << QVariantMap{{"key", key}, {"kind", kind}, {"title", e.value("titolo").toString()}, {"state", "da_fare"}, {"phases", phases}};
        }
        QVariantMap &site = m_runSites[m_runSiteAt.value(key)];
        if (e.contains("file") && !e.value("file").toString().isEmpty()) {
            site["file"] = e.value("file").toString();
            m_runLessonSite.insert(QFileInfo(e.value("file").toString()).completeBaseName(), key);
        }
        if (e.contains("numero"))
            site["number"] = e.value("numero").toInt();
        if (!e.value("titolo").toString().isEmpty())
            site["title"] = e.value("titolo").toString();
        const QString phase = e.value("fase").toString(), state = e.value("stato").toString();
        if (phase == "Fine" || phase.isEmpty()) {
            site["state"] = state;
            if (phase == "Fine" && state == "fatta") {  // finito: ciò che non è stato fatto da sé era da saltare
                QVariantList phases = site.value("phases").toList();
                for (QVariant &p : phases) {
                    QVariantMap m = p.toMap();
                    if (m.value("state") == "da_fare" || m.value("state") == "in_corso")
                        m["state"] = m.value("state") == "in_corso" ? "fatta" : "saltata";
                    p = m;
                }
                site["phases"] = phases;
            }
        } else {
            QVariantList phases = site.value("phases").toList();
            for (QVariant &p : phases) {
                QVariantMap m = p.toMap();
                if (m.value("name") != phase)
                    continue;
                m["state"] = state;
                if (e.contains("totale"))
                    m["total"] = e.value("totale").toInt();
                if (e.contains("fatti"))
                    m["done"] = e.value("fatti").toInt();
                if (e.contains("piu"))
                    m["done"] = m.value("done").toInt() + e.value("piu").toInt();
                if (e.contains("nota"))
                    m["note"] = e.value("nota").toString();
                if (m.value("total").toInt() > 0 && m.value("done").toInt() >= m.value("total").toInt() && m.value("state") == "in_corso")
                    m["state"] = "fatta";                   // tutti i blocchi scritti
                p = m;
            }
            site["phases"] = phases;
            if (site.value("state") == "da_fare" || site.value("state") == "fatta")
                site["state"] = "in_corso";
        }
        if (e.contains("motivo") && !e.value("motivo").toString().isEmpty())
            site["failure"] = e.value("motivo").toString();
        if (e.contains("esito"))
            site["outcome"] = e.value("esito").toString();
    } else if (type == "chiamata") {
        const int id = e.value("id").toInt();
        QString key = e.value("cantiere").toString();
        if (!key.isEmpty() && !m_runSiteAt.contains(key) && m_runSiteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;
        if (key.isEmpty()) {                           // una chiamata partita da un thread senza cantiere: dalla lezione nell'etichetta
            static const QRegularExpression lesson(R"(^((?:src|arg)\d+))");
            key = m_runLessonSite.value(lesson.match(e.value("etichetta").toString()).captured(1));
        }
        if (!m_runCallAt.contains(id)) {
            m_runCallAt.insert(id, int(m_runCalls.size()));
            m_runCalls << QVariantMap{{"id", id}};
        }
        QVariantMap &call = m_runCalls[m_runCallAt.value(id)];
        const QString stage = e.value("fase").toString(), tag = e.value("etichetta").toString();
        call["site"] = key;
        call["role"] = Model::roleOf(stage, tag);
        call["what"] = Model::whatOf(stage, tag);
        call["tag"] = tag;
        call["model"] = e.value("modello").toString().contains("opus") ? QStringLiteral("Opus") : QStringLiteral("Sonnet");
        const QString effort = e.value("impegno").toString();
        call["effort"] = effort == "low" ? QStringLiteral("basso") : effort == "medium" ? QStringLiteral("medio") : effort == "high" ? QStringLiteral("alto") : effort;
        call["state"] = e.value("stato").toString();
        call["started"] = e.value("inizio").toDouble();
        if (e.contains("secondi"))
            call["seconds"] = e.value("secondi").toDouble();
        if (e.contains("costo"))
            call["cost"] = e.value("costo").toDouble();
        call["error"] = e.value("motivo").toString();
        call["connection"] = e.value("connessione").toBool();
        if (e.value("stato").toString() != "in_corso" && e.value("stato").toString() != "riprova" && e.value("stato").toString() != "connessione")
            m_runStreams.remove(id);                   // finita: il flusso intero sta nel suo registro
    } else if (type == "passo") {
        const int id = e.value("id").toInt();
        QString key = e.value("cantiere").toString();
        if (!key.isEmpty() && !m_runSiteAt.contains(key) && m_runSiteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;
        if (!m_runStepAt.contains(id)) {
            const int STEPS_KEPT = 600;                // i più vecchi, finiti, se ne vanno: la vista resta leggera
            if (m_runSteps.size() >= STEPS_KEPT) {
                qsizetype i = 0;
                while (i < m_runSteps.size() && m_runSteps.size() >= STEPS_KEPT) {
                    if (m_runSteps[i].value("state") == "in_corso")
                        ++i;
                    else
                        m_runSteps.removeAt(i);
                }
                m_runStepAt.clear();
                for (qsizetype i = 0; i < m_runSteps.size(); ++i)
                    m_runStepAt.insert(m_runSteps[i].value("id").toInt(), int(i));
            }
            m_runStepAt.insert(id, int(m_runSteps.size()));
            m_runSteps << QVariantMap{{"id", id}};
        }
        QVariantMap &step = m_runSteps[m_runStepAt.value(id)];
        step["site"] = key;
        step["text"] = e.value("testo").toString();
        step["state"] = e.value("stato").toString();
        step["started"] = e.value("inizio").toDouble();
        step["seconds"] = e.value("secondi").toDouble();
        step["outcome"] = e.value("esito").toString();
    } else if (type == "flusso") {
        const int id = e.value("id").toInt();
        QVariantList &stream = m_runStreams[id];
        stream << e.value("riga").toObject().toVariantMap();
        if (stream.size() > 600)
            stream.removeFirst();
        if (m_runCallAt.contains(id))
            m_runCalls[m_runCallAt.value(id)]["last"] = e.value("riga").toObject().value("testo").toString().simplified().left(160);
    }
    if (!m_runTimer.isActive())
        m_runTimer.start();
}

QVariantMap Workspace::run() const
{
    if (m_runId.isEmpty())
        return {};
    QVariantList sites, calls;
    double progress = 0, cost = 0;
    int active = 0;
    // che cosa fa ora ogni cantiere: i passi e le chiamate in corso, nell'ordine in cui sono partiti
    QList<QVariantMap> running;
    for (const QVariantMap &step : m_runSteps)
        if (step.value("state") == "in_corso")
            running << QVariantMap{{"site", step.value("site")}, {"started", step.value("started")}, {"text", step.value("text")}};
    for (const QVariantMap &call : m_runCalls) {
        if (call.value("state") != "in_corso" && call.value("state") != "riprova" && call.value("state") != "connessione")
            continue;
        const QString what = call.value("role").toString() + (call.value("what").toString().isEmpty() ? QString() : " · " + call.value("what").toString());
        const QString text = call.value("state") == "connessione" ? what + QStringLiteral(": aspetta che torni la connessione")
                           : call.value("role") == "Agente" ? (call.value("last").toString().isEmpty() ? QStringLiteral("L'agente lavora") : "Agente: " + call.value("last").toString())
                                                          : QStringLiteral("%1, al modello (%2)").arg(what, call.value("model").toString());
        running << QVariantMap{{"site", call.value("site")}, {"started", call.value("started")}, {"text", text}};
    }
    std::stable_sort(running.begin(), running.end(), [](const QVariantMap &a, const QVariantMap &b) { return a.value("started").toDouble() < b.value("started").toDouble(); });
    QHash<QString, QStringList> doing;
    for (const QVariantMap &r : std::as_const(running))
        doing[r.value("site").toString()] << r.value("text").toString();
    for (const QVariantMap &site : m_runSites) {
        QVariantMap s = site;
        double part = 0;
        const QString state = site.value("state").toString();
        if (state == "fatta" || state == "fallita") {
            part = 1;
        } else if (site.value("kind") == "converti") {
            static const QHash<QString, double> weight{{"Scaletta", 0.1}, {"Blocchi", 0.55}, {"Lezione", 0.05}, {"Figure", 0.1}, {"Errori e righe", 0.12}, {"Impaginazione", 0.08}};
            for (const QVariant &p : site.value("phases").toList()) {
                const QVariantMap m = p.toMap();
                const double w = weight.value(m.value("name").toString());
                if (m.value("state") == "fatta" || m.value("state") == "saltata")
                    part += w;
                else if (m.value("total").toInt() > 0)            // a metà (anche fermato): quanto è fatto
                    part += w * qMin(1.0, m.value("done").toDouble() / m.value("total").toDouble());
            }
        } else if (state == "in_corso") {
            part = 0.4;
        }
        progress += part;
        s["title"] = site.value("title").toString();   // senza il numero: è provvisorio, si rifà alla fine in ordine di data
        s["now"] = doing.value(site.value("key").toString());
        sites << s;
    }
    QHash<QString, QString> titles;
    for (const QVariant &s : std::as_const(sites))
        titles.insert(s.toMap().value("key").toString(), s.toMap().value("title").toString());
    // le chiamate: quelle in corso in cima, poi le altre dalla più recente
    QList<QVariantMap> ordered = m_runCalls;
    std::stable_sort(ordered.begin(), ordered.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const bool ra = a.value("state") == "in_corso" || a.value("state") == "riprova" || a.value("state") == "connessione",
                   rb = b.value("state") == "in_corso" || b.value("state") == "riprova" || b.value("state") == "connessione";
        if (ra != rb)
            return ra;
        return a.value("id").toInt() > b.value("id").toInt();
    });
    for (QVariantMap call : std::as_const(ordered)) {
        cost += call.value("cost").toDouble();
        active += call.value("state") == "in_corso" || call.value("state") == "riprova" || call.value("state") == "connessione";
        call["siteTitle"] = titles.value(call.value("site").toString());
        calls << call;
    }
    // l'attività: chiamate e passi insieme, quelli in corso in cima, poi dal più recente
    QList<QVariantMap> together;
    for (QVariant c : std::as_const(calls)) {
        QVariantMap m = c.toMap();
        m["kind"] = "chiamata";
        together << m;
    }
    for (QVariantMap step : m_runSteps) {
        step["kind"] = "passo";
        step["siteTitle"] = titles.value(step.value("site").toString());
        together << step;
    }
    std::stable_sort(together.begin(), together.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const bool ra = a.value("state") == "in_corso" || a.value("state") == "riprova" || a.value("state") == "connessione",
                   rb = b.value("state") == "in_corso" || b.value("state") == "riprova" || b.value("state") == "connessione";
        if (ra != rb)
            return ra;
        return a.value("started").toDouble() > b.value("started").toDouble();
    });
    QVariantList activity;
    for (const QVariantMap &m : std::as_const(together))
        activity << m;
    // in alto: che cosa si fa adesso, cantiere per cantiere (i passi senza cantiere sono del lavoro)
    QVariantList now;
    for (const QVariant &s : std::as_const(sites))
        if (!s.toMap().value("now").toStringList().isEmpty())
            now << QVariantMap{{"title", s.toMap().value("title")}, {"key", s.toMap().value("key")}, {"text", s.toMap().value("now").toStringList().join(QStringLiteral(" — "))}};
    if (!doing.value(QString()).isEmpty())
        now.prepend(QVariantMap{{"title", QStringLiteral("Lavoro")}, {"key", QString()}, {"text", doing.value(QString()).join(QStringLiteral(" — "))}});
    QString state = m_runState;
    if (state == "in_corso" && m_pausedUntil.isValid())
        state = QStringLiteral("in_pausa");
    const QDateTime until = state == "in_pausa" ? m_pausedUntil : m_runUntil;
    return QVariantMap{{"id", m_runId}, {"title", runTitle(m_runId)}, {"state", state},
                       {"until", until.isValid() ? Model::when(until) : QString()},
                       {"untilPassed", until.isValid() && until <= QDateTime::currentDateTime()},
                       {"connection", state == "in_pausa" ? m_pauseConnection : m_runConnection}, {"offline", m_offline && state == "in_corso"},
                       {"cap", state == "in_pausa" ? m_pauseCap : m_runCap},
                       {"sessionStart", double(m_runStarted)}, {"worked", double(m_runWorked)}, {"cost", cost}, {"estimate", m_runEstimate},
                       {"progress", m_runSites.isEmpty() ? 0.0 : progress / m_runSites.size()}, {"active", active}, {"sites", sites}, {"calls", calls}, {"activity", activity}, {"now", now}, {"steps", int(m_runSteps.size())},
                       {"outcome", m_runOutcome}, {"canUndo", QFileInfo::exists(run::folder(m_project, m_runId) + "/prima/stato.json")}};
}

QVariantMap Workspace::runCall(int id) const
{
    if (m_runId.isEmpty())
        return {};
    const QJsonObject record = files::readObject(QStringLiteral("%1/%2.json").arg(run::recordsDir(m_project, m_runId)).arg(id));
    QVariantList parts;
    for (const QJsonValue &v : record.value("parti").toArray()) {
        const QJsonObject p = v.toObject();
        parts << (p.contains("immagine") ? QVariantMap{{"image", p.value("immagine").toString()}} : QVariantMap{{"text", p.value("testo").toString()}});
    }
    QVariantList stream = m_runStreams.value(id);
    if (stream.isEmpty())
        for (const QJsonValue &v : record.value("flusso").toArray())
            stream << v.toObject().toVariantMap();
    return QVariantMap{{"found", !record.isEmpty()}, {"system", record.value("istruzioni").toString()}, {"parts", parts},
                       {"response", record.value("risposta").toString()}, {"stream", stream}, {"error", record.value("motivo").toString()}};
}
