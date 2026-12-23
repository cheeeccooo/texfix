#include "core/Model.h"

#include "core/Files.h"
#include "core/Tools.h"
#include "core/Usage.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QMutex>
#include <QWaitCondition>
#include <QThread>
#include <QTimeZone>

namespace tx {

namespace {
// i posti fra le chiamate in corso: quanti, lo dice la velocità, che può cambiare mentre si aspetta
QMutex g_slotsMutex;
QWaitCondition g_slotsFree;
int g_running = 0;
std::atomic<int> g_calls{Model::PARALLEL}, g_agents{2};
QString g_pace = QStringLiteral("veloce");

struct Slot {                                          // un posto fra le chiamate in corso, lasciato comunque
    Slot()
    {
        QMutexLocker lock(&g_slotsMutex);
        while (g_running >= g_calls.load())
            g_slotsFree.wait(&g_slotsMutex);
        ++g_running;
    }
    ~Slot()
    {
        QMutexLocker lock(&g_slotsMutex);
        --g_running;
        g_slotsFree.wakeAll();
    }
};

// Senza versione: è Claude Code a dare la più recente di ogni famiglia, e Texfix segue i modelli nuovi da sé. Quale ha
// risposto davvero lo dice il CLI (Lines::model) e lo tiene il registro della chiamata.
const char *const SONNET = "sonnet";
const char *const OPUS = "opus";
const char *const HAIKU = "haiku";

}

QString Model::program()
{
    const QString custom = qEnvironmentVariable("TEXFIX_CLAUDE");   // per le prove: un finto modello
    return custom.isEmpty() ? QStringLiteral("claude") : custom;
}

QByteArray Model::userLine(const QJsonValue &content)
{
    return QJsonDocument(QJsonObject{{"type", "user"}, {"message", QJsonObject{{"role", "user"}, {"content", content}}}}).toJson(QJsonDocument::Compact) + '\n';
}

QList<QJsonObject> Model::Lines::feed(const QByteArray &bytes)
{
    pending += bytes;
    QList<QJsonObject> out;
    for (qsizetype end; (end = pending.indexOf('\n')) >= 0;) {
        const QJsonObject line = QJsonDocument::fromJson(pending.left(end)).object();
        pending.remove(0, end + 1);
        usage::record(line);                           // la barra dell'utilizzo
        if (const QString said = line.value("session_id").toString(); !said.isEmpty())
            session = said;
        if (line.value("type").toString() == "system" && line.value("subtype").toString() == "init" && line.contains("model"))
            model = line.value("model").toString();
        if (line.value("type").toString() == "result")
            result = line;
        out << line;
    }
    return out;
}

QString Model::Lines::text() const { return result.value("result").toString(); }

bool Model::limitIn(const QString &text, const QString &errors, QDateTime *until, QString *said)
{
    // un risultato lungo che parla di limiti è una risposta, non il limite
    if (!text.trimmed().isEmpty() ? text.size() < 300 && limit(text, until) : limit(errors, until)) {
        if (said)
            *said = !text.trimmed().isEmpty() ? text.trimmed() : errors.simplified().left(300);
        return true;
    }
    return false;
}

void Model::await(QProcess &process, JobControl *control, qint64 maxMs, const std::function<void()> &tick)
{
    QElapsedTimer running;
    running.start();
    while (!process.waitForFinished(200)) {        // a piccoli passi: «Ferma» arriva subito
        if (tick)
            tick();
        if ((control && control->stopped()) || running.elapsed() > maxMs) {
            tools::stopGroup(process.processId());
            process.waitForFinished(2000);
            break;
        }
    }
}

bool Model::checkUsage()
{
    // `/usage` lo fa il CLI da sé, senza modello (costo 0): il suo testo dice le due finestre
    QProcess process;
    tools::ownGroup(process);
    process.setProcessEnvironment(tools::environment());
    process.setWorkingDirectory(QDir::tempPath());
    tools::start(process, program(), {"-p", "/usage", "--output-format", "stream-json", "--verbose", "--no-session-persistence",
                                      "--tools", "", "--setting-sources", "", "--strict-mcp-config"});
    if (!process.waitForStarted(10000))
        return false;
    process.closeWriteChannel();
    if (!process.waitForFinished(60000)) {
        tools::stopGroup(process.processId());
        process.waitForFinished(3000);
        return false;
    }
    for (const QByteArray &line : process.readAllStandardOutput().split('\n')) {
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.value("type").toString() != "result")
            continue;
        if (o.value("total_cost_usd").toDouble() > 0)   // un CLI che non lo conosce l'ha mandato al modello: non si rifà
            s_noReport = true;
        const QJsonObject event = usage::fromReport(o.value("result").toString());
        if (event.isEmpty())
            return false;
        usage::record(event);
        return true;
    }
    return false;
}

namespace {
// i numeri di una velocità: chiamate insieme, agenti insieme
std::pair<int, int> limitsOf(const QString &pace)
{
    return pace == "piano" ? std::pair{2, 1} : pace == "normale" ? std::pair{4, 1} : std::pair{int(Model::PARALLEL), 2};
}
}

QString Model::paceWords(const QString &pace)
{
    const auto [calls, agents] = limitsOf(pace);
    return agents == 1 ? QStringLiteral("%1 chiamate e un agente alla volta").arg(calls)
                       : QStringLiteral("%1 chiamate e %2 agenti insieme").arg(calls).arg(agents == 2 ? QStringLiteral("due") : QString::number(agents));
}

void Model::setPace(const QString &pace)
{
    const QString chosen = pace == "piano" || pace == "normale" ? pace : QStringLiteral("veloce");
    QMutexLocker lock(&g_slotsMutex);
    g_pace = chosen;
    g_calls.store(limitsOf(chosen).first);
    g_agents.store(limitsOf(chosen).second);
    g_slotsFree.wakeAll();                             // più posti: chi aspetta parte subito
}

QString Model::pace()
{
    QMutexLocker lock(&g_slotsMutex);
    return g_pace;
}

int Model::parallelCalls() { return g_calls.load(); }
int Model::parallelAgents() { return g_agents.load(); }

// «You've hit your 5-hour limit · resets 8:50pm (Europe/Rome)», «resets Nov 20, 7:30pm»: l'ora, nel fuso detto fra
// parentesi (altrimenti quello del computer), più un minuto di margine. Se l'ora non si legge, fra mezz'ora.

bool Model::limit(const QString &text, QDateTime *until)
{
    static const QRegularExpression said(R"((hit your [^.\n]*limit|usage limit|session limit|weekly limit|rate.?limit|limit reached))",
                                         QRegularExpression::CaseInsensitiveOption);
    if (!said.match(text).hasMatch())
        return false;
    if (!until)
        return true;
    const QDateTime now = QDateTime::currentDateTime(), reset = usage::resetIn(text, now);
    *until = reset.isValid() ? reset.addSecs(60) : now.addSecs(30 * 60);     // un minuto di margine; senza l'ora, mezz'ora
    return true;
}

bool Model::offline(const QString &text)
{
    static const QRegularExpression said(R"((connection error|unable to connect|could not connect|connection (?:refused|reset|closed)|ECONNREFUSED|ECONNRESET|ENOTFOUND|ETIMEDOUT|EAI_AGAIN|ENETUNREACH|EHOSTUNREACH|getaddrinfo|fetch failed|socket hang up|network (?:error|is unreachable)|request timed out))",
                                         QRegularExpression::CaseInsensitiveOption);
    return said.match(text).hasMatch();
}

bool Model::online()
{
    if (const QString forced = qEnvironmentVariable("TEXFIX_RETE"); !forced.isEmpty())     // le prove
        return forced != "assente";
    // qualunque risposta di api.anthropic.com (anche un errore HTTP) vuol dire che la rete c'è
    return tools::run("curl", {"-sS", "-o", tools::nullDevice(), "--max-time", "8", "https://api.anthropic.com"}, QDir::tempPath(), 12000).ok;
}

bool Model::awaitOnline(JobControl *control, qint64 maxMs)
{
    if (!control)
        return false;                                  // senza un lavoro nessuno può aspettare
    struct Waiting {
        JobControl *control;
        explicit Waiting(JobControl *c) : control(c) { control->waitingOnline(true); }
        ~Waiting() { control->waitingOnline(false); }
    } waiting(control);
    const bool forced = !qEnvironmentVariableIsEmpty("TEXFIX_RETE");
    const int every = forced ? 200 : 15000;
    if (forced)
        maxMs = qMin<qint64>(maxMs, 1000);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < maxMs) {
        for (int slept = 0; slept < every; slept += 200) {
            control->check();
            if (control->pausedUntil().isValid())      // un'altra chiamata ha già deciso di fermare il lavoro
                return false;
            QThread::msleep(200);
        }
        if (online())
            return true;
    }
    return false;
}

Model::Model(const QString &quality, const QString &directory, JobControl *control)
    : m_quality(quality), m_directory(directory), m_control(control)
{
}

QString Model::modelFor(const QString &quality, const QString &stage)
{
    if (quality == "massima")
        return OPUS;
    // la verifica di un blocco scritto da un .tex: il confronto è fra due testi LaTeX, la fonte ha già struttura e formule;
    // basta il modello più piccolo (nella prova generale le verifiche erano 2,12 $ su 10 della conversione, quasi tutte .tex)
    if (stage == "verifytex")
        return HAIKU;
    if (quality == "bilanciata" && stage == "figure")  // le figure della qualità bilanciata le disegna il modello più forte
        return OPUS;
    if (quality != "veloce" && stage == "map")         // la mappa dei concetti è un giudizio su tutto il corso: il più forte
        return OPUS;
    return SONNET;
}

QString Model::nameOf(const QString &model)
{
    static const QRegularExpression parts("(opus|sonnet|haiku|fable)((?:-\\d{1,2}(?!\\d))*)");
    const QRegularExpressionMatch m = parts.match(model);
    if (!m.hasMatch())
        return model;
    const QString family = m.captured(1), version = m.captured(2).mid(1).replace('-', '.');
    return family.left(1).toUpper() + family.mid(1) + (version.isEmpty() ? QString() : " " + version);
}

QString Model::effortFor(const QString &quality, const QString &stage)
{
    if (quality == "veloce")
        return stage == "figure" ? "medium" : "low";
    if (quality == "massima")
        return stage == "fix2" || stage == "fix3" || stage == "concepts" || stage == "map" || stage == "integrate" ? "high" : "medium";
    if (stage == "transcribe" || stage == "figure" || stage == "fix3" || stage == "concepts" || stage == "map" || stage == "integrate")
        return "high";
    return stage == "fix" ? "low" : "medium";            // anche «decide»: un dubbio alla volta, con la pagina
}

// chi è una chiamata per chi guarda: il suo ruolo e su che cosa lavora
QString Model::roleOf(const QString &stage, const QString &tag)
{
    if (stage == "outline")
        return tag.endsWith(" titolo") ? QStringLiteral("Titolo") : QStringLiteral("Scaletta");
    if (stage == "transcribe")
        return tag.endsWith(" correzione") ? QStringLiteral("Correzione dopo la verifica") : QStringLiteral("Trascrizione");
    if (stage == "verify" || stage == "verifytex")
        return QStringLiteral("Verifica");
    if (stage == "figure")
        return QStringLiteral("Figura");
    if (stage.startsWith("fix"))
        return QStringLiteral("Errori e righe");
    if (stage == "decide")
        return QStringLiteral("Dubbio");
    if (stage == "integrate")
        return QStringLiteral("Agente");
    if (stage == "concepts")
        return QStringLiteral("Lettura dei concetti");
    if (stage == "map")
        return tag == "concetti uniti" ? QStringLiteral("Le fonti fra loro") : QStringLiteral("Mappa dei concetti");
    if (stage == "program")
        return QStringLiteral("Programma del corso");
    return stage;
}
QString Model::whatOf(const QString &stage, const QString &tag)
{
    static const QRegularExpression block(R"(#(\d+))"), figure(R"(-(\d+)$)");
    if (stage == "integrate")
        return {};
    if (const auto m = block.match(tag); m.hasMatch())
        return QStringLiteral("blocco %1").arg(m.captured(1));
    if (const auto m = figure.match(tag); m.hasMatch() && stage == "figure")
        return QStringLiteral("figura %1").arg(m.captured(1).toInt());
    return {};
}

QString Model::block(const QString &text, const QString &lang)
{
    const QRegularExpression re("```" + lang + R"([^\n]*\n(.*?)```)", QRegularExpression::DotMatchesEverythingOption);
    const auto m = re.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}

QJsonValue Model::json(const QString &text)
{
    const qsizetype brace = text.indexOf('{'), bracket = text.indexOf('[');
    const QStringList candidates{block(text, "json"), text, brace < 0 ? QString() : text.mid(brace, text.lastIndexOf('}') + 1 - brace),
                                 bracket < 0 ? QString() : text.mid(bracket, text.lastIndexOf(']') + 1 - bracket)};
    for (const QString &candidate : candidates) {
        if (candidate.trimmed().isEmpty())
            continue;
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(candidate.toUtf8(), &error);
        if (error.error == QJsonParseError::NoError)
            return doc.isObject() ? QJsonValue(doc.object()) : QJsonValue(doc.array());
    }
    throw std::runtime_error(("risposta non leggibile: " + text.left(200)).toStdString());
}

QString Model::ask(const QString &stage, const QString &system, const QStringList &parts, const QString &tag)
{
    QString model = modelFor(m_quality, stage);        // dalla prima risposta, quello che ha risposto davvero
    const QString effort = effortFor(m_quality, stage);
    QJsonArray content, recorded;
    for (const QString &part : parts) {
        if (part.endsWith(".png") && !part.contains('\n')) {
            QFile image(part);
            if (image.open(QIODevice::ReadOnly))
                content.append(QJsonObject{{"type", "image"},
                                           {"source", QJsonObject{{"type", "base64"}, {"media_type", "image/png"},
                                                                  {"data", QString::fromLatin1(image.readAll().toBase64())}}}});
            recorded.append(QJsonObject{{"immagine", part}});
        } else {
            content.append(QJsonObject{{"type", "text"}, {"text", part}});
            recorded.append(QJsonObject{{"testo", part}});
        }
    }
    const QByteArray message = userLine(content);
    const QStringList arguments{"-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                                "--model", model, "--effort", effort, "--no-session-persistence", "--system-prompt", system,
                                "--tools", "", "--setting-sources", "", "--strict-mcp-config", "--disable-slash-commands"};

    // chi guarda il lavoro vede la chiamata partire e finire; il registro ha istruzioni, parti e risposta
    const int id = m_control ? m_control->nextCall() : 0;
    const qint64 started = QDateTime::currentMSecsSinceEpoch();
    QJsonObject event{{"tipo", "chiamata"}, {"id", id}, {"cantiere", Site::current()}, {"etichetta", tag}, {"fase", stage},
                      {"modello", model}, {"impegno", effort}, {"inizio", double(started)}};
    const QString record = m_control && !m_control->records.isEmpty() ? QStringLiteral("%1/%2.json").arg(m_control->records).arg(id) : QString();
    auto report = [&](const QString &state, const QJsonObject &extra = {}) {
        if (!m_control)
            return;
        QJsonObject e = event;
        e["modello"] = model;
        e["stato"] = state;
        for (auto it = extra.begin(); it != extra.end(); ++it)
            e[it.key()] = it.value();
        m_control->event(e);
        if (!record.isEmpty()) {
            e["istruzioni"] = system;
            e["parti"] = recorded;
            files::writeObject(record, e);
        }
    };

    QElapsedTimer timer;
    timer.start();
    QJsonObject result;
    bool got = false;
    QString reason;                                    // perché non ha risposto, se non risponde
    int drops = 0;                                     // le volte che è mancata la connessione
    for (int attempt = 0; attempt < 3 && !(got && !result.value("is_error").toBool()); ++attempt) {
        if (m_control) {
            m_control->check();
            m_control->checkLimit();                   // il limite è stato raggiunto: nessuna chiamata nuova parte
        }
        if (attempt > 0)
            QThread::sleep(5);
        Slot slot;
        if (m_control) {
            m_control->check();
            m_control->checkLimit();                   // il limite è arrivato mentre aspettava il suo posto
        }
        report(attempt == 0 ? QStringLiteral("in_corso") : QStringLiteral("riprova"));
        QProcess process;
        tools::ownGroup(process);
        process.setProcessEnvironment(tools::environment());
        process.setWorkingDirectory(m_directory);
        tools::start(process, program(), arguments);
        if (!process.waitForStarted(10000)) {
            report(QStringLiteral("fallita"), {{"motivo", "Non trovo il programma «claude»"}});
            throw std::runtime_error("Non trovo il programma «claude»: serve Claude Code installato.");
        }
        const qint64 pid = process.processId();
        if (m_control)
            m_control->track(pid);
        process.write(message);
        process.closeWriteChannel();
        await(process, m_control, 25 * 60 * 1000);
        if (m_control) {
            m_control->untrack(pid);
            if (m_control->stopped())
                report(QStringLiteral("fermata"), {{"secondi", timer.elapsed() / 1000.0}});
            m_control->check();
        }
        Lines read;
        read.feed(process.readAllStandardOutput() + '\n');
        result = read.result;
        if (!read.model.isEmpty())
            model = read.model;
        got = !result.isEmpty();
        const QString text = read.text();
        const QStringList errors = QString::fromUtf8(process.readAllStandardError()).trimmed().split('\n', Qt::SkipEmptyParts);
        QDateTime until;
        if (QString said; limitIn(text, errors.join('\n'), &until, &said)) {
            if (!m_control)
                throw LimitReached(said.toStdString(), until);
            // non è un errore: il lavoro finisce ciò che è in corso e si ferma; questa chiamata si rifà alla ripresa
            report(QStringLiteral("limite"), {{"motivo", said}, {"fino", until.toString(Qt::ISODate)}});
            m_control->pause(until, said);
            throw LimitPause();
        }
        if (text.isEmpty())
            got = false;
        // la connessione che manca non è un errore del modello: si aspetta che torni e la chiamata si rifà, senza
        // contarla fra i tentativi; se non torna, il lavoro si ferma come per il limite
        const QString said = (text + '\n' + errors.join('\n')).trimmed();
        if (!(got && !result.value("is_error").toBool()) && drops < 6 && (offline(said) || !online())) {
            ++drops;
            const QString why = said.isEmpty() ? QStringLiteral("nessuna risposta") : said.simplified().left(200);
            if (!m_control) {
                report(QStringLiteral("fallita"), {{"motivo", why}});
                throw std::runtime_error("Manca la connessione a internet: il modello non si raggiunge.");
            }
            report(QStringLiteral("connessione"), {{"motivo", why}});
            if (!awaitOnline(m_control)) {
                m_control->check();
                m_control->pause(QDateTime::currentDateTime(), why, true);
                report(QStringLiteral("limite"), {{"motivo", QStringLiteral("manca la connessione")}, {"connessione", true}});
                throw LimitPause();
            }
            --attempt;
            got = false;
            continue;
        }
        if (got && result.value("is_error").toBool() && !text.trimmed().isEmpty())
            reason = text.trimmed().left(200);
        else if (!errors.isEmpty())
            reason = errors.last().trimmed().left(200);
        else if (!got)
            reason = process.exitStatus() == QProcess::CrashExit ? QStringLiteral("il programma si è chiuso da sé")
                                                                  : QStringLiteral("il programma è uscito senza risposta (codice %1)").arg(process.exitCode());
    }
    const QJsonObject usage = result.value("usage").toObject();
    Call call{stage, tag, model, effort, timer.elapsed() / 1000.0, result.value("total_cost_usd").toDouble(),
              usage.value("input_tokens").toInt() + usage.value("cache_creation_input_tokens").toInt() + usage.value("cache_read_input_tokens").toInt(),
              usage.value("output_tokens").toInt(), got && !result.value("is_error").toBool()};
    {
        QMutexLocker lock(&m_mutex);
        m_calls << call;
    }
    report(call.ok ? QStringLiteral("fatta") : QStringLiteral("fallita"),
           {{"secondi", call.seconds}, {"costo", call.cost}, {"risposta", result.value("result").toString()}, {"motivo", reason}});
    if (!call.ok)
        throw std::runtime_error(QStringLiteral("Il modello non ha risposto%1").arg(reason.isEmpty() ? QStringLiteral(".") : ": " + reason).toStdString());
    return result.value("result").toString();
}

QList<Model::Call> Model::calls() const
{
    QMutexLocker lock(&m_mutex);
    return m_calls;
}

double Model::cost() const
{
    double total = 0;
    for (const Call &call : calls())
        total += call.cost;
    return total;
}

}
