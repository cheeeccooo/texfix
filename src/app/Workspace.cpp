#include "Workspace.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include "core/Prompts.h"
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
const char *const NAMES_IN_PDF = "build/nomi-nel-pdf.json";   // Workspace::m_inPdf
const char *const STATES = "build/stato-lezioni.json"; // lo stato dell'ultima compilazione di ogni lezione: si rifà
const char *const UNRECOGNIZED = "build/lavori/smistamento/non-riconosciuti.json";   // in arrivo, non riconosciuti: il perché

using words::plural;
}

Workspace::Workspace()
{
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(150);
    connect(&m_refresh, &QTimer::timeout, this, [this] {
        refreshTreeLater();
        emit filesChanged();
    });
    // ciò che Texfix stesso ha appena scritto (una decisione) non rifà tutto subito: la vista l'ha già aggiornato, e
    // l'albero intero aspetta che niente si muova più
    m_treeSoon.setSingleShot(true);
    m_treeSoon.setInterval(1200);
    connect(&m_treeSoon, &QTimer::timeout, this, &Workspace::refreshTreeLater);
    auto changed = [this] { QDateTime::currentMSecsSinceEpoch() < m_selfUntil ? m_treeSoon.start() : m_refresh.start(); };
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, changed);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, changed);

    // velocità e tetto dei lavori, come li ha lasciati l'utente
    tx::Model::setPace(settings().value("lavori/velocita", "veloce").toString());
    m_capOn = settings().value("lavori/tetto", false).toBool();
    m_capPercent = qBound(10, settings().value("lavori/tetto_percento", 80).toInt(), 95);
    tx::usage::setCap(m_capOn ? m_capPercent / 100.0 : 0);
    // l'utilizzo di Claude: lo dicono le chiamate, da qualunque thread; ogni mezzo minuto si rilegge («di N minuti fa»)
    tx::usage::onChange([this] { QMetaObject::invokeMethod(this, [this] { emit usageChanged(); }); });
    m_usageTick.setInterval(30000);
    connect(&m_usageTick, &QTimer::timeout, this, &Workspace::usageChanged);
    connect(&m_usageTick, &QTimer::timeout, this, &Workspace::nextLater);   // ciò che aspettava il limite
    connect(&m_usageTick, &QTimer::timeout, this, [this] { refreshUsage(3 * 60); });   // l'utilizzo fuori da Texfix
    m_usageTick.start();
    connect(this, &Workspace::busyChanged, this, [this] {   // da quando si lavora: il ritmo si misura da lì
        const bool working = jobRunning() || m_agentRunning;
        if (working && !m_workStarted.isValid())
            m_workStarted = QDateTime::currentDateTime();
        else if (!working)
            m_workStarted = {};
        emit usageChanged();
    });

    connect(this, &Workspace::compilingChanged, this, &Workspace::busyChanged);
    connect(this, &Workspace::jobChanged, this, &Workspace::busyChanged);
    connect(this, &Workspace::busyChanged, this, &Workspace::nextSort, Qt::QueuedConnection);   // prima il materiale che aspetta
    connect(this, &Workspace::busyChanged, this, &Workspace::nextLater, Qt::QueuedConnection);
    connect(this, &Workspace::busyChanged, this, &Workspace::nextAgentAction, Qt::QueuedConnection);   // ciò che ha avviato l'agente, uno alla volta
    connect(this, &Workspace::busyChanged, this, &Workspace::renumberTopics, Qt::QueuedConnection);    // dopo, se niente è ripartito
    m_runTimer.setSingleShot(true);
    m_runTimer.setInterval(250);
    connect(&m_runTimer, &QTimer::timeout, this, [this] {
        emit runChanged();
        saveRunView();
    });
    connect(this, &Workspace::pdfChanged, this, &Workspace::computeTags);
    connect(this, &Workspace::pdfRebuilt, this, &Workspace::computeTags);
    m_showTags = settings().value("vista/tag", false).toBool();
    connect(&m_compiler, &Compiler::started, this, [this] {
        m_progress = 0;
        m_progressLabel.clear();
        emit progressChanged();
        emit compilingChanged();
    });
    connect(&m_compiler, &Compiler::progress, this, [this](double fraction, const QString &label) {
        m_progress = fraction;
        m_progressLabel = label;
        emit progressChanged();
    });
    connect(&m_compiler, &Compiler::finished, this, &Workspace::onBuildFinished);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Workspace::closeProject);   // ferma i lavori, butta la cronologia
}

Workspace *Workspace::instance()
{
    static Workspace *workspace = new Workspace;
    return workspace;
}

Workspace *Workspace::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(instance(), QJSEngine::CppOwnership);
    return instance();
}

QSettings Workspace::settings()
{
    QString file = qEnvironmentVariable("TEXFIX_PREFERENZE");
    if (file.isEmpty()) {                              // accanto alla libreria: tutto ciò che è di Texfix in una cartella sola
        file = files::dataDir() + "/preferenze.ini";
        static const bool imported = [&file] {         // la prima volta, quelle che stavano dove le vuole il sistema
            QSettings before;
            before.setFallbacksEnabled(false);         // sul Mac ci sarebbero anche quelle di tutti i programmi
            const QStringList keys = before.allKeys();
            if (QFileInfo::exists(file) || qEnvironmentVariableIsSet("TEXFIX_DATI") || keys.isEmpty())
                return false;
            QSettings now(file, QSettings::IniFormat);
            for (const QString &key : keys)
                now.setValue(key, before.value(key));
            return true;
        }();
        Q_UNUSED(imported);
    }
    return QSettings(file, QSettings::IniFormat);
}

QString Workspace::localPath(const QUrl &url) { return url.isLocalFile() ? url.toLocalFile() : url.toString(); }

QVariantList Workspace::recents() const
{
    QVariantList out;
    for (const QString &path : settings().value("recenti").toStringList())
        if (Project::isProject(path))
            out << QVariantMap{{"path", path}, {"name", QFileInfo(path).fileName()},
                               {"where", QDir::toNativeSeparators(QFileInfo(path).path()).replace(QDir::homePath(), "~")}};
    return out;
}

void Workspace::remember(const QString &path)
{
    QSettings s = settings();
    QStringList list = s.value("recenti").toStringList();
    list.removeAll(path);
    list.prepend(path);
    s.setValue("recenti", list.mid(0, 12));
    emit recentsChanged();
}

QString Workspace::openFolder(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isDir())
        return QStringLiteral("La cartella non c'è più.");
    if (!Project::isProject(info.absoluteFilePath()))
        return QStringLiteral("prepara");
    if (const QString why = Project::incompatible(info.absoluteFilePath()); !why.isEmpty())
        return why;
    open(info.absoluteFilePath());
    return {};
}

QVariantList Workspace::folderFiles(const QString &path) const
{
    QVariantList out;
    for (const auto &[file, where] : Project::loose(path))
        out << QVariantMap{{"file", file}, {"dove", where}};
    return out;
}

QString Workspace::newProject(const QString &path, const QString &profile, const QVariantMap &placement, const QString &style)
{
    QHash<QString, QString> where;
    for (auto it = placement.begin(); it != placement.end(); ++it)
        where.insert(it.key(), it.value().toString());
    QStringList moved;
    // lo stile scelto: il progetto nasce con lui (uno da creare con l'agente o da un file arriva dopo)
    const QString sty = style.isEmpty() || style.startsWith('@') ? QString() : styleswitch::libraryFile(style);
    QString problem = Project::create(path, where, &moved, sty);
    if (!Project::isProject(path))                     // non è nato: il perché
        return problem;
    if (!profile.isEmpty())
        if (const QString p = profiles::setForProject(Project(path), profile); !p.isEmpty())
            problem = problem.isEmpty() ? p : problem + ' ' + p;
    open(path);
    const int queued = int(std::count_if(moved.begin(), moved.end(), [](const QString &m) { return m.contains(QLatin1String("→ fonti/coda/")); }));
    if (queued > 0)                                    // in arrivo, da smistare: non parte niente da sé
        say(QStringLiteral("Progetto pronto: %1 in arrivo, «Smista» %2 riconosce e fa il piano.").arg(plural(queued, "file", "file"), queued == 1 ? "lo" : "li"));
    if (!problem.isEmpty())
        say(problem);
    return {};
}

QStringList Workspace::profiles() const { return profiles::builtin() + profiles::library(); }
QStringList Workspace::builtinProfiles() const { return profiles::builtin(); }
QString Workspace::styleForProfile(const QString &name) const { return profiles::styleOf(name); }
QString Workspace::paceWords(const QString &pace) const { return Model::paceWords(pace); }
QString Workspace::dayWords(const QString &date) const
{
    const QDate day = course::dateOf(date);
    return day.isValid() ? words::day(day, false) : QString();
}
QStringList Workspace::libraryProfiles() const { return profiles::library(); }

QString Workspace::useProfile(const QString &name)
{
    if (!hasProject())
        return QStringLiteral("Apri prima un progetto.");
    const QString error = profiles::setForProject(m_project, name);
    if (!error.isEmpty())
        return error;
    loadSettings();
    emit settingsChanged();
    refreshTree();
    say(QStringLiteral("Il progetto usa il profilo «%1».").arg(name));
    return {};
}

QString Workspace::importProfileToLibrary(const QString &path) { return profiles::importFile(path); }

QString Workspace::importProfile(const QString &path)
{
    const QString error = profiles::importFile(path);
    if (!error.isEmpty())
        return error;
    bool ok = false;
    const rules::Profile p = rules::Profile::parse(files::read(path), &ok);
    return useProfile(ok ? p.name : QFileInfo(path).fileName().section('.', 0, 0));
}

QString Workspace::exportProfile(const QString &path)
{
    const QString error = profiles::exportFile(m_project, path);
    if (error.isEmpty())
        say(QStringLiteral("Profilo esportato in %1.").arg(QFileInfo(path).fileName()));
    return error;
}

QVariantList Workspace::structuralSections() const
{
    QVariantList out;
    for (const rules::Section &s : rules::structural())
        out << QVariantMap{{"id", s.id}, {"title", s.title}, {"text", s.text}};
    return out;
}

bool Workspace::styleModified() const { return hasProject() && styleswitch::modified(m_project); }

QString Workspace::saveStyleToLibrary(const QString &name, bool replace)
{
    if (!hasProject())
        return QStringLiteral("Apri prima un progetto.");
    const QString error = styleswitch::saveToLibrary(m_project, name.trimmed(), replace);
    if (!error.isEmpty())
        return error;
    loadSettings();
    refreshTree();
    emit settingsChanged();
    say(QStringLiteral("Lo stile «%1» è nella libreria.").arg(name.trimmed()));
    return {};
}

QString Workspace::exportStyle(const QString &dir)
{
    const QString error = styleswitch::exportTo(m_project, dir);
    if (error.isEmpty())
        say(QStringLiteral("Lo stile è in %1.").arg(dir));
    return error;
}

QString Workspace::saveProfile(const QString &name, bool replace)
{
    const QString error = profiles::saveToLibrary(m_project, name, replace);
    if (error.isEmpty()) {
        loadSettings();
        say(QStringLiteral("Profilo «%1» salvato nella libreria: un progetto nuovo può partire da qui.").arg(name.trimmed()));
    }
    return error;
}

void Workspace::removeProfile(const QString &name)
{
    if (const QString error = profiles::remove(name); !error.isEmpty())
        say(error);
}

void Workspace::open(const QString &path)
{
    closeProject();
    m_project = Project(path);
    // un agente rimasto acceso da un Texfix morto (ucciso, in crash) scriverebbe ancora nel progetto: prima di tutto si ferma
    const int strays = worker::stopStrays(m_project);
    m_project.complete();                              // un progetto a cui manca qualcosa si completa da sé
    m_compiler.setProject(m_project);
    m_history = std::make_unique<History>(m_project.root());
    // com'era alla chiusura: se da allora i file sono cambiati, il primo passo lo dice
    const QString closed = files::read(m_project.path("build/stato-alla-chiusura")).trimmed();
    if (!closed.isEmpty() && closed != m_history->digest())
        m_history->renameFirst(QStringLiteral("Modifiche fuori da Texfix"));
    loadSettings();
    const QJsonObject unrecognized = files::readObject(m_project.path(UNRECOGNIZED));
    for (auto it = unrecognized.begin(); it != unrecognized.end(); ++it)
        m_unrecognized.insert(it.key(), it.value().toString());

    const QJsonObject saved = files::readObject(m_project.path(STATES));
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        m_states[it.key()] = it.value().toObject().value("stato").toString();
        m_details[it.key()] = it.value().toObject().value("dettaglio").toString();
    }
    if (QFileInfo::exists(Compiler::pdfOf(m_project, {})))
        m_pdf = Compiler::pdfOf(m_project, {});
    const QJsonObject names = files::readObject(m_project.path(NAMES_IN_PDF));
    for (auto it = names.begin(); it != names.end(); ++it)
        m_inPdf.insert(it.key(), it.value().toString());
    loadRun();                                         // un lavoro di «Avvia» non archiviato: la sua finestra lo mostra
    remember(m_project.root());
    refreshTreeNow();
    emit projectChanged();
    emit pdfChanged();
    if (strays > 0)
        say(QStringLiteral("Texfix si era chiuso male e %1 di un lavoro %2 ancora: %3 fermat%4. Il lavoro si riprende da «Riprendi».")
                .arg(strays == 1 ? QStringLiteral("un agente") : QStringLiteral("%1 agenti").arg(strays), strays == 1 ? "lavorava" : "lavoravano",
                     strays == 1 ? "l'ho" : "li ho", strays == 1 ? "o" : "i"));
    QTimer::singleShot(0, this, &Workspace::renumberTopics);   // dopo che la finestra ha preso il progetto
}

void Workspace::closeProject()
{
    if (!hasProject())
        return;
    if (m_jobThread) {                                 // chiuso il progetto (o il programma) tutto si ferma
        m_closing = true;                              // un lavoro di «Avvia» resta interrotto, da riprendere
        m_jobControl->stop();
        m_jobThread->wait();
        QCoreApplication::sendPostedEvents(this);      // la fine del lavoro, prima di smontare il progetto
        m_closing = false;
    }
    m_compiler.stop();
    if (m_history)
        files::write(m_project.path("build/stato-alla-chiusura"), m_history->digest());
    m_history.reset();                                 // la cronologia vale finché il progetto è aperto
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    m_run.id.clear();                                   // il lavoro di «Avvia» resta nei file del progetto
    m_run.state.clear();
    m_run.clear();
    emit runChanged();
    m_unrecognized.clear();
    m_sortWaiting.clear();
    m_later.clear();                                   // aspettavano il limite nel progetto di prima
    emit waitingLimitChanged();
    m_project = Project();
    m_compiler.setProject(m_project);
    m_lessons.clear();
    m_documentFiles.clear();
    m_queue.clear();
    m_documents.clear();
    m_images.clear();
    m_issues.clear();
    m_states.clear();
    m_details.clear();
    m_inPdf.clear();
    m_errorCount = 0;
    m_pdf.clear();
    emit treeChanged();
    emit issuesChanged();
    emit pdfChanged();
    emit projectChanged();
}

void Workspace::watch()
{
    QStringList paths{m_project.root(), m_project.path(Project::MAIN), m_project.path("src"), m_project.path(Project::QUEUE),
                      m_project.path("docs"), m_project.path("imgs"), m_project.path("salvataggi"), m_project.path(agent::PROPOSALS)};
    for (const QVariant &lesson : std::as_const(m_lessons))
        paths << m_project.path(lesson.toMap().value("file").toString());
    for (const QString &path : std::as_const(paths))
        if (QFileInfo::exists(path) && !m_watcher.files().contains(path) && !m_watcher.directories().contains(path))
            m_watcher.addPath(path);
}

void Workspace::readProposals()
{
    QVariantList out;
    for (const agent::Proposal &p : agent::proposals(m_project))
        out << QVariantMap{{"kind", p.kind}, {"name", p.name}, {"now", p.now}, {"proposed", p.proposed}, {"fresh", p.fresh}};
    if (out != m_proposals) {
        m_proposals = out;
        emit proposalsChanged();
    }
}

void Workspace::askAgent(const QString &kind)
{
    static const QHash<QString, QString> titles{{"crea-profilo", "Il profilo del corso"}, {"migliora-profilo", "Migliora il profilo"},
                                                {"crea-stile", "Lo stile del corso"}, {"migliora-stile", "Migliora lo stile"}};
    if (hasProject() && titles.contains(kind))
        emit agentAsked(prompts::procedure(m_project, kind), titles.value(kind));
}

QString Workspace::acceptProposal(const QString &kind)
{
    QString note;
    if (kind == "profilo") {
        checkpoint(QStringLiteral("Modifiche a mano"));
        if (const QString error = agent::acceptProfile(m_project, &note); !error.isEmpty())
            return error;
        checkpoint(QStringLiteral("Profilo «%1»").arg(profiles::ofProject(m_project).name));
        loadSettings();
        emit settingsChanged();
    } else if (kind == "stile") {
        const QString before = m_settings.style;
        checkpoint(QStringLiteral("Modifiche a mano"));
        QString name;
        if (const QString error = agent::acceptStyle(m_project, &name, &note); !error.isEmpty())
            return error;
        if (name == before) {                          // lo stesso stile, cambiato: la descrizione è quella proposta
            m_project.complete();
            checkpoint(QStringLiteral("Stile «%1» cambiato").arg(name));
            loadSettings();
            emit settingsChanged();
        } else {
            applyStyle(name);                          // uno stile nuovo: le lezioni passano a lui (con le domande, se servono)
        }
    }
    readProposals();
    refreshTree();
    if (!note.isEmpty())
        say(note);
    return {};
}

void Workspace::discardProposal(const QString &kind)
{
    agent::discardProposal(m_project, kind);
    readProposals();
}

// La riga di una lezione (un argomento) nell'albero, e ciò che le resta da rivedere: la rifà refreshTree per tutte,
// refreshLesson per una sola (una decisione).
QVariantMap Workspace::lessonRow(const TreeInput &in, const Lesson &lesson, const QString &text, const QVariantList &sources, LessonCounts &counts)
{
    QVariantList pieces;                           // dentro l'argomento: le sue lezioni, con la data e gli approfondimenti
    for (const course::Piece &piece : course::pieces(text))
        pieces << QVariantMap{{"name", course::nameOf(piece)}, {"line", piece.first + 1},
                              {"detail", piece.deepenings.isEmpty() ? QString() : plural(int(piece.deepenings.size()), "approfondimento", "approfondimenti")},
                              {"deepenings", piece.deepenings}};
    // ciò che c'è da rivedere nella lezione: quanto resta, e se c'è qualcosa da mostrare
    const review::Summary sum = review::summarize(in.project, in.settings, lesson.file, text, in.states.value(lesson.file, "idle"), in.details.value(lesson.file));
    QVariantList rows;
    auto row = [&rows](const QString &name, const QString &panel, int all, int left) {
        if (all > 0)
            rows << QVariantMap{{"name", name}, {"panel", panel}, {"detail", left > 0 ? QString::number(left) : QStringLiteral("✓")}};
    };
    counts.doubts += sum.doubtsOpen;
    counts.declared += sum.declaredOpen;
    counts.figures += sum.figuresOpen;
    counts.layout += sum.movesOpen + (sum.paginate ? 1 : 0);       // da impaginare solo ciò che compila pulito
    QString state = in.states.value(lesson.file, "idle"), detail = in.details.value(lesson.file);
    if (sum.toReview() > 0 && state != "bad") {    // pronta solo quando non resta niente da decidere
        state = "warn";
        detail = QStringLiteral("%1 da rivedere").arg(sum.toReview());
    }
    const QString status = sum.status;
    row(QStringLiteral("Dubbi"), "rivedi:dubbi", sum.doubts, sum.doubtsOpen);
    row(QStringLiteral("Correzioni"), "rivedi:correzioni", sum.declared, sum.declaredOpen);
    row(QStringLiteral("Impaginazione"), "rivedi:impaginazione", sum.moves, sum.movesOpen);
    row(QStringLiteral("Figure"), "rivedi:figure", sum.figures, sum.figuresOpen);
    return QVariantMap{{"file", lesson.file},
                           {"rows", rows}, {"sources", sources}, {"pieces", pieces}, {"status", status},
                           {"number", lesson.number},
                           {"date", lesson.date},
                           {"title", lesson.title.isEmpty() ? QFileInfo(lesson.file).completeBaseName() : lesson.title},
                           {"state", state},
                           {"detail", detail}};
}

// Ciò che serve per rifare l'albero, copiato dalla finestra: così lo si rifà anche in un altro thread.
Workspace::TreeInput Workspace::treeInput() const
{
    TreeInput in;
    in.project = m_project;
    in.settings = m_settings;
    in.style = m_style;
    in.states = m_states;
    in.details = m_details;
    in.sortWaiting = m_sortWaiting;
    in.unrecognized = m_unrecognized;
    in.recognizing = m_jobTitle == QStringLiteral("Riconosco il materiale") && jobRunning();
    if (!m_run.id.isEmpty() && m_run.state != "finito")
        in.run = m_run.id;
    return in;
}

// L'albero letto dal disco: le lezioni con i loro conti, il documento, le fonti, in arrivo, i piani. Non tocca la
// finestra (applyTree lo fa): costa (nel progetto vero 200 ms: i riassunti, le figure fuori registro, git), e il
// guardiano dei file lo fa fare in un altro thread.
Workspace::Tree Workspace::collectTree(const TreeInput &in)
{
    Tree tree;
    const Project &m_project = in.project;             // i nomi di prima: il corpo è quello di quando stava nella finestra
    QVariantList &lessons = tree.lessons, &others = tree.others;
    QStringList inMain;
    tree.openFigures = figures::unadopted(m_project, in.style);   // le figure scritte fuori, non ancora nel registro
    // le fonti usate, e di chi sono (sources::map: della lezione che le nomina nei suoi marcatori; un originale delle
    // lezioni che hanno le sue figlie)
    const QList<Lesson> known = m_project.lessons();
    QHash<QString, QString> textOf;
    for (const Lesson &lesson : known)
        textOf.insert(lesson.file, files::read(m_project.path(lesson.file)));
    const sources::Map sourceMap = sources::map(m_project, textOf);
    QList<std::pair<QString, QString>> used;           // (file, nome) di ogni fonte usata, originale o figlia, per nome
    QHash<QString, QStringList> usedBy;                // fonte usata → le sue lezioni
    QHash<QString, QString> &m_versionTarget = tree.versionTarget;   // di chi si carica una versione nuova: l'originale, anche dalla sua figlia
    for (const sources::Original &o : sourceMap.originals) {
        used.append({o.file, o.name});
        usedBy.insert(o.file, o.lessons);
        m_versionTarget.insert(o.file, o.file);
    }
    for (const sources::Child &c : sourceMap.children) {
        if (!c.arriving) {
            used.append({c.file, c.name});
            usedBy.insert(c.file, c.lessons);
        }
        QStringList parents;
        for (const sources::Parent &p : c.parents)
            if (!p.file.isEmpty() && !parents.contains(p.file))
                parents << p.file;
        if (parents.size() == 1)
            m_versionTarget.insert(c.file, parents.first());
    }
    std::sort(used.begin(), used.end(), [](const auto &a, const auto &b) { return a.second.localeAwareCompare(b.second) < 0; });
    QStringList texts;
    for (const Lesson &lesson : known) {
        inMain << lesson.file;
        const QString text = textOf.value(lesson.file);
        texts << text;
        QVariantList sources;
        for (const auto &[file, name] : std::as_const(used))
            if (usedBy.value(file).contains(lesson.file))
                sources << QVariantMap{{"file", file}, {"name", name}};
        LessonCounts counts;
        const QVariantMap entry = lessonRow(in, lesson, text, sources, counts);
        tree.counts.insert(lesson.file, counts);
        tree.openDoubts += counts.doubts;
        tree.openDeclared += counts.declared;
        tree.openFigures += counts.figures;
        tree.openLayout += counts.layout;
        lessons << entry;
    }
    // il documento e, sotto, lo stile che usa; texfix.sty è del programma e non si mostra
    if (QFileInfo::exists(m_project.path(Project::MAIN)))
        others << QVariantMap{{"file", QString::fromUtf8(Project::MAIN)}, {"name", QString::fromUtf8(Project::MAIN)}};
    if (const QString &style = in.settings.style; QFileInfo::exists(m_project.path(style + ".sty")))
        others << QVariantMap{{"file", style + ".sty"}, {"name", style + ".sty"}, {"indent", 22}, {"detail", QStringLiteral("stile")}};
    if (!in.settings.profile.name.isEmpty())           // il profilo del corso: si apre nella sua finestra
        others << QVariantMap{{"file", QStringLiteral("profilo:")}, {"name", in.settings.profile.name}, {"indent", 22}, {"detail", QStringLiteral("profilo")}};
    for (const QString &name : QDir(m_project.path("src")).entryList({"*.tex"}, QDir::Files, QDir::Name))
        if (!inMain.contains("src/" + name))
            others << QVariantMap{{"file", "src/" + name}, {"name", name}};
    // i file di una cartella, anche nelle sue sottocartelle, in ordine di nome
    auto listing = [&m_project](const char *dir) {
        QVariantList out;
        const QString base = m_project.path(dir);
        for (QDirIterator it(base, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString path = it.next();
            if (!it.fileName().startsWith('.'))
                out << QVariantMap{{"file", m_project.relative(path)}, {"name", QDir(base).relativeFilePath(path)}};
        }
        std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value("name").toString().localeAwareCompare(b.toMap().value("name").toString()) < 0;
        });
        return out;
    };
    tree.changeCount = int(git::changes(m_project).size());
    QVariantList &jobs = tree.jobs;
    for (const plans::Info &info : plans::open(m_project))
        jobs << QVariantMap{{"id", info.id}, {"title", info.title}, {"state", info.state}, {"kind", plans::load(m_project, info.id).value("tipo").toString()},
                            {"run", !run::load(m_project, info.id).isEmpty()}};   // avviato: si apre la finestra del lavoro
    QVariantList &outcomes = tree.outcomes;            // «AAAA-MM-GG HH.MM — titolo.md»: il titolo a sinistra, quando a destra
    for (const QString &name : QDir(m_project.path(plans::OUTCOMES)).entryList({"*.md"}, QDir::Files, QDir::Name | QDir::Reversed)) {
        const QString stem = QFileInfo(name).completeBaseName();
        outcomes << QVariantMap{{"file", QString::fromLatin1(plans::OUTCOMES) + '/' + name}, {"name", stem.section(" — ", 1)}, {"detail", stem.section(" — ", 0, 0)}};
    }
    QVariantList &originals = tree.originals;          // le fonti originali: a destra le lezioni che le usano
    QHash<QString, QString> shortName;                 // argomento → il suo titolo
    for (const Lesson &lesson : known)
        shortName.insert(lesson.file, lesson.title);
    for (const sources::Original &o : sourceMap.originals) {
        QStringList where;
        for (const QString &lesson : o.lessons)
            where << shortName.value(lesson);
        const QString detail = where.isEmpty() ? QStringLiteral("senza lezione")
                             : where.size() == 1 ? where.first() : QStringLiteral("%1 argomenti").arg(where.size());
        originals << QVariantMap{{"file", o.file}, {"name", o.name}, {"detail", detail}, {"state", where.isEmpty() ? "sola" : ""}};
    }
    tree.documents = listing("docs");
    // in arrivo: ogni file ha uno stato (state: piano, lavoro, attesa, errore, smistare) e il suo perché
    QHash<QString, QString> inPlan;                    // file → il piano che lo contiene
    for (const plans::Info &info : plans::open(m_project)) {
        const QJsonObject plan = plans::load(m_project, info.id);
        if (plan.value("tipo").toString() == "materiale" && info.state == "piano")
            for (const QJsonValue &f : plan.value("file").toArray())
                inPlan.insert(f.toString(), info.id);
    }
    QSet<QString> waiting;
    for (const QStringList &files : std::as_const(in.sortWaiting))
        for (const QString &f : files)
            waiting.insert(f);
    QSet<QString> runFiles;                            // ciò che il lavoro di «Avvia» sta usando
    if (!in.run.isEmpty()) {
        const QJsonObject state = run::load(m_project, in.run);
        for (const QJsonValue &v : state.value("fonti").toArray())
            runFiles.insert(texsource::parseSpec(v.toString()).path);
        for (const QJsonValue &t : state.value("compiti").toArray())
            for (const QJsonValue &v : t.toObject().value("fonti").toArray())
                runFiles.insert(v.toString());
    }
    QVariantList &queue = tree.queue;
    queue = listing(Project::QUEUE);
    for (QVariant &v : queue) {
        QVariantMap entry = v.toMap();
        const QString file = entry.value("file").toString();
        if (runFiles.contains(file)) {
            entry["state"] = "lavoro";
            entry["detail"] = QStringLiteral("in lavorazione");
        } else if (inPlan.contains(file)) {
            entry["state"] = "piano";
            entry["detail"] = QStringLiteral("nel piano");
        } else if (waiting.contains(file) || in.recognizing) {
            entry["state"] = "attesa";
            entry["detail"] = QStringLiteral("da riconoscere");
        } else if (in.unrecognized.contains(file)) {
            entry["state"] = "errore";
            entry["detail"] = QStringLiteral("non riconosciuto");
            entry["why"] = in.unrecognized.value(file);
        } else {
            entry["state"] = "smistare";
            entry["detail"] = QStringLiteral("da smistare");
        }
        v = entry;
    }
    QVariantList &images = tree.images;                // di ogni immagine, la lezione che la usa
    images = listing("imgs");
    for (QVariant &v : images) {
        QVariantMap image = v.toMap();
        const QString stem = QFileInfo(image.value("file").toString()).completeBaseName();
        for (qsizetype i = 0; i < texts.size() && i < known.size(); ++i)
            if (texts[i].contains(stem)) {
                image["detail"] = QFileInfo(known[i].file).completeBaseName();
                break;
            }
        v = image;
    }
    return tree;
}

// L'albero nella finestra: ciò che è cambiato, con i suoi segnali.
void Workspace::applyTree(const Tree &tree)
{
    readProposals();
    const auto counted = std::tuple(m_openDoubts, m_openDeclared, m_openFigures, m_openLayout);
    m_lessonCounts = tree.counts;
    m_openDoubts = tree.openDoubts;
    m_openDeclared = tree.openDeclared;
    m_openFigures = tree.openFigures;
    m_openLayout = tree.openLayout;
    m_versionTarget = tree.versionTarget;
    const bool gitChanged = tree.changeCount != m_changeCount;
    m_changeCount = tree.changeCount;
    const bool lessonsMoved = tree.lessons != m_lessons || counted != std::tuple(m_openDoubts, m_openDeclared, m_openFigures, m_openLayout);
    if (lessonsMoved) {
        m_lessons = tree.lessons;
        emit lessonsChanged();
    }
    if (gitChanged || lessonsMoved || tree.originals != m_originals || tree.outcomes != m_outcomes || tree.jobs != m_jobs || tree.others != m_documentFiles
        || tree.queue != m_queue || tree.documents != m_documents || tree.images != m_images) {
        m_jobs = tree.jobs;
        m_outcomes = tree.outcomes;
        m_originals = tree.originals;
        m_documentFiles = tree.others;
        m_queue = tree.queue;
        m_documents = tree.documents;
        m_images = tree.images;
        emit treeChanged();
    }
    watch();
}

// L'albero si legge in un thread (refreshTreeLater): leggerlo nel thread della finestra la fermava fino a 200 ms, a ogni
// decisione e a ogni compilazione. Subito solo dove ciò che segue lo legge (aprire un progetto, la fine di un turno).
void Workspace::refreshTree() { refreshTreeLater(); }

void Workspace::refreshTreeNow()
{
    if (!hasProject())
        return;
    ++m_treeGeneration;                                // un albero letto prima in un altro thread non vale più
    applyTree(collectTree(treeInput()));
}

// Come refreshTree, ma letto in un altro thread: per il guardiano dei file, che durante un lavoro scatta a ogni
// scrittura (prima, nel progetto vero, 200 ms di finestra ferma ogni volta: scorrere una revisione scattava). Uno solo
// alla volta; ciò che arriva intanto ne fa fare un altro dopo.
void Workspace::refreshTreeLater()
{
    if (!hasProject())
        return;
    if (m_treeRunning) {
        m_treeAgain = true;
        return;
    }
    m_treeRunning = true;
    const quint64 generation = m_treeGeneration;
    const QString root = m_project.root();
    auto *watcher = new QFutureWatcher<Tree>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation, root] {
        const Tree tree = watcher->result();
        watcher->deleteLater();
        m_treeRunning = false;
        if (hasProject() && m_project.root() == root && generation == m_treeGeneration)
            applyTree(tree);
        if (m_treeAgain) {
            m_treeAgain = false;
            refreshTreeLater();
        }
    });
    watcher->setFuture(QtConcurrent::run(&Workspace::collectTree, treeInput()));
}



// Dopo una decisione: solo la riga della sua lezione e i conti (l'albero intero si rifà poco dopo, quando niente si muove:
// lì ci sono anche Version control, i piani, le fonti).
void Workspace::refreshLesson(const QString &file)
{
    if (!hasProject())
        return;
    if (m_treeRunning) {                               // un albero letto prima della decisione non deve rimettere la riga
        ++m_treeGeneration;                            // com'era: lo si butta e se ne legge un altro
        m_treeAgain = true;
    }
    for (qsizetype i = 0; i < m_lessons.size(); ++i) {
        QVariantMap old = m_lessons[i].toMap();
        if (old.value("file").toString() != file)
            continue;
        LessonCounts counts;
        const QVariantMap row = lessonRow(treeInput(), Project::lessonOf(file, read(file)), read(file), old.value("sources").toList(), counts);
        const LessonCounts was = m_lessonCounts.value(file);
        m_openDoubts += counts.doubts - was.doubts;
        m_openDeclared += counts.declared - was.declared;
        m_openFigures += counts.figures - was.figures;
        m_openLayout += counts.layout - was.layout;
        m_lessonCounts.insert(file, counts);
        m_lessons[i] = row;
        emit lessonsChanged();
        break;
    }
    m_selfUntil = QDateTime::currentMSecsSinceEpoch() + 600;
    m_treeSoon.start();
}

QString Workspace::read(const QString &file) const { return files::read(m_project.path(file)); }

bool Workspace::save(const QString &file, const QString &text)
{
    if (files::write(m_project.path(file), text)) {
        if (file == m_settings.style + ".sty")
            QTimer::singleShot(0, this, &Workspace::styleFileChanged);      // lo stile cambiato a mano: la descrizione lo segue
        return true;
    }
    say(QStringLiteral("Non riesco a salvare «%1».").arg(file));
    return false;
}

bool Workspace::isLesson(const QString &file) const { return m_project.inputs().contains(file); }

void Workspace::compileFile(const QString &file)
{
    if (!hasProject() || compiling())
        return;
    if (isLesson(file))
        m_compiler.compileLesson(file);
    else
        m_compiler.compileDocument();
}

void Workspace::compileDocument()
{
    if (hasProject() && !compiling())
        m_compiler.compileDocument();
}

void Workspace::stop()
{
    if (m_jobControl)
        m_jobControl->stop();                          // il lavoro si chiude da sé, subito
    m_compiler.stop();
}

void Workspace::say(const QString &text)
{
    if (text.isEmpty())
        return;
    m_console << QTime::currentTime().toString("HH:mm:ss  ") + text;
    emit consoleChanged();
    emit message(text);
}

void Workspace::onBuildFinished(const BuildResult &result)
{
    emit compilingChanged();
    if (result.stopped) {
        say(QStringLiteral("Compilazione fermata."));
        emit buildFinished();
        return;
    }
    if (!result.failure.isEmpty()) {
        m_issues = {QVariantMap{{"kind", "error"}, {"file", QString()}, {"line", 0}, {"text", result.failure}, {"detail", QString()}}};
        m_errorCount = 1;
        emit issuesChanged();
        say(result.failure);
        emit buildFinished();
        return;
    }

    // gli avvisi, e per ogni lezione quanti errori e quante righe fuori misura
    struct Count { int errors = 0, rows = 0; };
    QHash<QString, Count> counts;
    // una lezione compilata da sola rifà solo i suoi avvisi: quelli delle altre restano (in Rivedi correzioni le
    // lezioni non spariscono e ricompaiono a ogni compilazione)
    QVariantList kept;
    if (!result.lesson.isEmpty())
        for (const QVariant &v : std::as_const(m_issues)) {
            const QString file = v.toMap().value("file").toString();
            if (!file.isEmpty() && file != result.lesson)
                kept << v;
        }
    m_issues = kept;
    m_errorCount = 0;
    for (const QVariant &v : std::as_const(kept))
        m_errorCount += v.toMap().value("kind").toString() == "error";
    int rows = 0, errors = 0;                          // di questa compilazione
    for (const Issue &issue : result.issues) {
        if (!result.lesson.isEmpty() && !issue.file.isEmpty() && issue.file != result.lesson)
            continue;                                  // di un altro file: c'è già, dall'ultima compilazione del documento
        const bool error = issue.kind == Issue::Error;
        (error ? counts[issue.file].errors : counts[issue.file].rows)++;
        (error ? errors : rows)++;
        m_errorCount += error;
        m_issues << QVariantMap{{"kind", error ? "error" : issue.kind == Issue::WideLine ? "wide" : "loose"},
                                {"file", issue.file},
                                {"line", issue.line},
                                {"text", issue.text},
                                {"detail", issue.amount}};
    }
    emit issuesChanged();

    // il documento intero aggiorna tutte le lezioni, una lezione da sola aggiorna la sua
    const QStringList touched = result.lesson.isEmpty() ? m_project.inputs() : QStringList{result.lesson};
    for (const QString &file : touched) {
        const Count c = counts.value(file);
        m_states[file] = c.errors ? "bad" : c.rows ? "warn" : "good";
        m_details[file] = c.errors ? plural(c.errors, "errore", "errori") : c.rows ? plural(c.rows, "riga fuori misura", "righe fuori misura") : QString();
    }
    QJsonObject saved;
    for (auto it = m_states.cbegin(); it != m_states.cend(); ++it)
        saved[it.key()] = QJsonObject{{"stato", it.value()}, {"dettaglio", m_details.value(it.key())}};
    files::writeObject(m_project.path(STATES), saved);
    refreshTree();
    if (result.lesson.isEmpty() && QFileInfo::exists(result.pdf) && !m_inPdf.isEmpty()) {   // il documento ha i nomi di adesso
        m_inPdf.clear();
        QFile::remove(m_project.path(NAMES_IN_PDF));
    }

    if (QFileInfo::exists(result.pdf)) {
        if (m_pdf != result.pdf) {
            m_pdf = result.pdf;
            emit pdfChanged();
        } else {
            emit pdfRebuilt();
        }
    }
    const QString what = result.lesson.isEmpty() ? QStringLiteral("Documento compilato") : QStringLiteral("Lezione compilata");
    const QString seconds = words::number(result.ms / 1000.0, 1);
    if (errors)
        say(QStringLiteral("%1 con %2.").arg(what, plural(errors, "errore", "errori")));
    else if (rows)
        say(QStringLiteral("%1 in %2 s, %3.").arg(what, seconds, plural(rows, "riga fuori misura", "righe fuori misura")));
    else
        say(QStringLiteral("%1 in %2 s.").arg(what, seconds));
    emit buildFinished();
}

void Workspace::watchFile(const QString &file)
{
    const QString path = m_project.path(file);
    if (hasProject() && QFileInfo::exists(path) && !m_watcher.files().contains(path))
        m_watcher.addPath(path);
}

void Workspace::openExternally(const QString &file) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_project.path(file)));
}

QVariantMap Workspace::toPdf(const QString &file, int line) const
{
    // il PDF mostrato, poi quello della lezione da sola e quello del documento: il primo che ha la riga. Quello mostrato
    // può essere di un'altra lezione (compilata da sola): lì la riga non c'è, ma non vuol dire che non lasci segno.
    // Un PDF più vecchio del file porterebbe alla riga sbagliata: non si guarda.
    const QDateTime written = QFileInfo(m_project.path(file)).lastModified();
    const QString own = Compiler::pdfOf(m_project, file), whole = Compiler::pdfOf(m_project, {});
    QStringList candidates{m_pdf};
    for (const QString &pdf : {own, whole})
        if (!candidates.contains(pdf))
            candidates << pdf;
    bool stale = true;                                 // nessun PDF aggiornato che contenga il file: va compilato
    for (const QString &pdf : std::as_const(candidates)) {
        if (pdf.isEmpty() || !QFileInfo::exists(pdf) || QFileInfo(pdf).lastModified() < written)
            continue;
        synctex::Spot spot;                            // una riga che non lascia segno (un commento, un comando): una vicina
        for (const int delta : {0, 1, 2, -1, 3, -2, 4, 5, 6}) {
            if (line + delta < 1)
                continue;
            spot = synctex::toPdf(m_project.root(), pdf, pdf == whole ? inPdf(file) : file, line + delta);
            if (spot.ok)
                return {{"ok", true}, {"page", spot.page}, {"x", spot.x}, {"y", spot.y}, {"height", spot.height}, {"pdf", pdf}};
        }
        if (pdf == own || pdf == whole)                // aggiornato e con il file dentro: la riga davvero non lascia segno
            stale = false;
    }
    return {{"ok", false}, {"stale", stale}};
}

// Mostra un altro PDF del progetto (quello della lezione, o del documento): il salto ve l'ha trovata.
void Workspace::showPdf(const QString &pdf)
{
    if (pdf.isEmpty() || pdf == m_pdf || !QFileInfo::exists(pdf))
        return;
    m_pdf = pdf;
    emit pdfChanged();
}

QVariantMap Workspace::toSource(int page, qreal x, qreal y) const
{
    const synctex::Spot spot = synctex::toSource(m_project.root(), m_pdf, page, x, y);
    QString file = spot.file;                          // nel PDF del documento un file rinominato ha il nome di prima
    if (m_pdf == Compiler::pdfOf(m_project, {}))
        for (auto it = m_inPdf.cbegin(); it != m_inPdf.cend(); ++it)
            if (it.value() == spot.file)
                file = it.key();
    return {{"ok", spot.ok}, {"file", file}, {"line", spot.line}};
}

void Workspace::moved(const History::Outcome &outcome)
{
    say(outcome.message);
    if (!outcome.ok)
        return;
    loadSettings();                                    // anche le impostazioni possono essere tornate indietro
    emit stepped();
    refreshTree();
    emit filesChanged();                               // gli editor rileggono ciò che è cambiato
}

void Workspace::undo()
{
    if (jobRunning() || m_agentRunning)
        return say(QStringLiteral("Aspetta la fine del lavoro."));
    if (m_history)
        moved(m_history->undo());
}

void Workspace::redo()
{
    if (jobRunning() || m_agentRunning)
        return say(QStringLiteral("Aspetta la fine del lavoro."));
    if (m_history)
        moved(m_history->redo());
}

void Workspace::goToStep(int index)
{
    if (m_history)
        moved(m_history->goTo(index));
}

QString Workspace::undoTitle() const { return m_history ? m_history->undoTitle() : QString(); }
QString Workspace::redoTitle() const { return m_history ? m_history->redoTitle() : QString(); }

QVariantList Workspace::historySteps() const
{
    QVariantList out;
    if (!m_history)
        return out;
    const QList<History::Step> steps = m_history->steps();
    for (int i = 0; i < steps.size(); ++i)
        out << QVariantMap{{"title", steps[i].title}, {"when", steps[i].when}, {"current", i == m_history->cursor()}};
    return out;
}

void Workspace::checkpoint(const QString &title)
{
    if (m_history)
        m_history->record(title);
}

void Workspace::loadSettings()
{
    m_settings = Settings::load(m_project);
    const Style style = styleswitch::current(m_project);
    emit settingsChanged();
    if (style != m_style) {
        m_style = style;
        emit styleChanged();
    }
}

QVariantList Workspace::settingChoices(const QString &key) const
{
    QVariantList out;
    for (const Settings::Choice &choice : Settings::choices(key))
        out << QVariantMap{{"value", choice.value}, {"label", choice.label}};
    return out;
}

QString Workspace::setting(const QString &key) const { return m_settings.value(key); }

void Workspace::setSetting(const QString &key, const QString &value)
{
    if (!hasProject() || m_settings.value(key) == value || !m_settings.setValue(key, value))
        return;
    m_settings.save(m_project);
    emit settingsChanged();
}

void Workspace::setProjectRules(const QStringList &rules)
{
    QStringList clean;
    for (const QString &rule : rules)
        if (!rule.trimmed().isEmpty())
            clean << rule.trimmed();
    if (!hasProject() || clean == m_settings.profile.extra)
        return;
    m_settings.profile.extra = clean;
    profiles::saveToProject(m_project, m_settings.profile);
    emit settingsChanged();
}

QVariantList Workspace::ruleSections() const
{
    QVariantList out;
    const rules::Profile origin = profiles::load(m_settings.profile.name);
    for (const rules::Heading &h : rules::profileSections()) {
        const QString id = QString::fromUtf8(h.id), text = m_settings.profile.sections.value(id);
        out << QVariantMap{{"id", id}, {"title", QString::fromUtf8(h.title)}, {"text", text}, {"custom", text != origin.sections.value(id)}};
    }
    return out;
}

void Workspace::setRuleText(const QString &id, const QString &text)
{
    if (!hasProject() || m_settings.profile.sections.value(id) == text.trimmed())
        return;
    m_settings.profile.sections.insert(id, text.trimmed());
    profiles::saveToProject(m_project, m_settings.profile);
    emit settingsChanged();
}

void Workspace::resetRule(const QString &id)
{
    bool ok = false;
    const rules::Profile origin = profiles::load(m_settings.profile.name, &ok);
    if (ok)
        setRuleText(id, origin.sections.value(id));
}

QVariantMap Workspace::importStyle(const QString &styPath)
{
    if (!hasProject())
        return {{"error", "Apri prima un progetto."}};
    const styleswitch::Imported in = styleswitch::import(m_project, styPath);
    QVariantList environments;
    for (const Style::Environment &env : in.style.environments)
        environments << QVariantMap{{"name", env.name}, {"role", env.role}, {"color", env.color}};
    return {{"error", in.error}, {"name", in.style.name}, {"described", in.described}, {"environments", environments}};
}

QVariantList Workspace::styleRoles() const
{
    QVariantList out;
    for (const Style::Role &role : Style::roles())
        out << QVariantMap{{"value", role.value}, {"label", role.label}};
    return out;
}

void Workspace::setStyleRoles(const QString &name, const QVariantMap &roles)
{
    const QString path = m_project.path(Style::descriptionFile(name));
    bool ok = false;
    Style style = Style::load(path, &ok);
    if (!ok)
        return;
    for (Style::Environment &env : style.environments)
        if (roles.contains(env.name))
            env.role = roles.value(env.name).toString();
    style.save(path);
}

void Workspace::applyStyle(const QString &name) { applyStyleWith(name, {}); }

void Workspace::applyStyleWith(const QString &name, const QVariantMap &choices)
{
    if (!hasProject() || busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    // ciò che nel nuovo stile non ha un corrispondente è una domanda, prima di toccare le lezioni
    if (choices.isEmpty()) {
        QVariantList questions;
        for (const styleswitch::Orphan &o : styleswitch::orphans(m_project, name)) {
            QString role = o.role;
            for (const Style::Role &r : Style::roles())
                if (r.value == o.role)
                    role = r.label;
            questions << QVariantMap{{"name", o.name}, {"role", role}, {"options", o.options}};
        }
        if (!questions.isEmpty()) {
            emit styleQuestions(name, questions);
            return;
        }
    }
    QHash<QString, QString> chosen;
    for (auto it = choices.constBegin(); it != choices.constEnd(); ++it)
        chosen.insert(it.key(), it.value().toString());
    checkpoint(QStringLiteral("Modifiche a mano"));
    const styleswitch::Outcome outcome = styleswitch::apply(m_project, name, chosen);
    checkpoint(QStringLiteral("Stile «%1»").arg(name));
    loadSettings();
    refreshTree();
    emit filesChanged();
    if (!outcome.error.isEmpty())
        return say(outcome.error);
    QString text = QStringLiteral("Il progetto usa lo stile «%1»").arg(name);
    text += QStringLiteral(": %1.").arg(plural(outcome.lessons, "lezione riscritta", "lezioni riscritte"));
    if (!outcome.unmatched.isEmpty())
        text += QStringLiteral(" Senza corrispondente nel nuovo stile, rimasti com'erano: %1.").arg(outcome.unmatched.join(", "));
    if (!outcome.renamed.isEmpty())
        text += QStringLiteral(" Macro che hanno cambiato nome: %1.").arg(outcome.renamed.join(", "));
    if (!outcome.carried.isEmpty())
        text += QStringLiteral(" Macro dello stile di prima tenute nel documento: %1.").arg(outcome.carried.join(", "));
    say(text);
    m_compiler.compileDocument();                      // si rivede subito com'è venuto
}

namespace {
QVariantList environmentsOf(const Style &style, const QStringList &only = {})
{
    QVariantList out;
    for (const Style::Environment &env : style.environments)
        if (only.isEmpty() || only.contains(env.name))
            out << QVariantMap{{"name", env.name}, {"role", env.role}, {"color", env.color}};
    return out;
}
}

void Workspace::proposeStyle(const QString &name)
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    if (limited(QStringLiteral("Leggo lo stile"), [this, name] { proposeStyle(name); }, "stile:" + name))
        return;
    holdNext({});                                      // legge e basta
    startJob(QStringLiteral("Leggo lo stile"), [this, name, project = m_project, quality = m_settings.quality](JobControl *control) {
        QString note;
        try {
            control->progress(0.3, QStringLiteral("a che cosa serve ogni ambiente"));
            note = styleswitch::propose(project, quality, name, control);
        } catch (const Stopped &) {
            note = QStringLiteral("Lettura fermata: i ruoli vengono dai nomi.");
        }
        return std::function<void()>([this, name, note] {
            if (!note.isEmpty())
                say(note);
            bool ok = false;
            const Style style = Style::load(m_project.path(Style::descriptionFile(name)), &ok);
            emit styleProposed(name, environmentsOf(style));
        });
    });
}

void Workspace::styleFileChanged()
{
    if (!hasProject())
        return;
    const QStringList fresh = styleswitch::refresh(m_project);
    loadSettings();
    if (!fresh.isEmpty())                              // un ambiente nuovo nello stile: a che cosa serve?
        emit styleProposed(m_style.name, environmentsOf(m_style, fresh));
}

QVariantList Workspace::libraryStyles() const
{
    QVariantList out;
    for (const QString &name : styleswitch::library())
        out << QVariantMap{{"name", name}, {"bundled", styleswitch::isBundled(name)}};
    return out;
}

QString Workspace::addStyleToLibrary(const QString &styPath) { return styleswitch::addToLibrary(styPath); }

void Workspace::removeLibraryStyle(const QString &name) { styleswitch::removeFromLibrary(name); }

void Workspace::resume()
{
    if (!m_run.id.isEmpty())                            // il lavoro di «Avvia»: riprende tutto, conversione e compiti dell'agente
        resumeRun();
}

// Le lezioni che il lavoro in corso tiene: lì le decisioni aspettano, se no il lavoro riscriverebbe il file e la scelta
// sparirebbe (R2). «*»: tutte.
bool Workspace::held(const QString &lesson) const
{
    return jobRunning() && (m_jobHolds.contains(QStringLiteral("*")) || m_jobHolds.contains(lesson));
}

bool Workspace::refuseHeld(const QString &lesson)
{
    if (!hasProject())
        return true;
    if (!held(lesson))
        return false;
    say(QStringLiteral("Aspetta: «%1» lo sta scrivendo il lavoro in corso (%2).").arg(Project::lessonOf(lesson, read(lesson)).title, m_jobTitle));
    return true;
}

// Un lavoro: gira qui dentro, in un thread suo (nessun altro processo, nessun file che fa da tramite); ciò che
// restituisce gira alla fine nel thread della finestra.
void Workspace::startJob(const QString &title, std::function<std::function<void()>(JobControl *)> work, bool forRun)
{
    m_jobControl = std::make_unique<JobControl>();
    m_jobControl->onPause = [this](const QDateTime &until, bool connection) {   // il limite, o la rete che non torna
        QMetaObject::invokeMethod(this, [this, until, connection] {
            m_pausedUntil = until;
            m_pauseConnection = connection;
            m_pauseCap = !connection && m_jobControl && m_jobControl->pausedForCap();
            if (m_pauseCap)
                say(QStringLiteral("L'utilizzo di Claude è arrivato al tetto dei lavori (%1%): finisco ciò che è in corso e mi fermo. Riprendo da solo %2.")
                        .arg(m_capPercent).arg(pausedUntil()));
            else if (connection)
                say(QStringLiteral("La connessione non è tornata: finisco ciò che è in corso e mi fermo. Si riprende quando c'è."));
            else if (until.isValid())
                say(QStringLiteral("Limite di utilizzo di Claude raggiunto: finisco ciò che è in corso e mi fermo. Si può riprendere %1.").arg(pausedUntil()));
            emit jobProgressChanged();
            emit runChanged();
        });
    };
    m_jobControl->onOffline = [this](bool on) {         // le chiamate aspettano la rete: lo si dice, e quando torna
        QMetaObject::invokeMethod(this, [this, on] {
            m_offline = on;
            say(on ? QStringLiteral("Manca la connessione: il lavoro aspetta che torni (al più %1 minuti), poi rifà le chiamate.").arg(Model::OFFLINE_WAIT / 60000)
                   : QStringLiteral("La connessione è tornata: il lavoro continua."));
            emit jobProgressChanged();
            emit runChanged();
        });
    };
    if (forRun)
        m_jobControl->onEvent = [this](const QJsonObject &e) { QMetaObject::invokeMethod(this, [this, e] { runEvent(e); }); };
    m_jobControl->onProgress = [this](double fraction, const QString &label) {
        QMetaObject::invokeMethod(this, [this, fraction, label] {
            m_jobProgress = fraction;
            m_jobLabel = label;
            emit jobProgressChanged();
        });
    };
    m_jobControl->onLog = [this](const QString &line) {
        QMetaObject::invokeMethod(this, [this, line] {
            m_console << QTime::currentTime().toString("HH:mm:ss  ") + line;
            emit consoleChanged();
        });
    };
    m_jobTitle = title;
    m_jobHolds = m_nextHolds;
    m_nextHolds = QStringList{QStringLiteral("*")};
    m_jobProgress = 0;
    m_jobLabel.clear();
    m_jobThread = QThread::create([this, work = std::move(work), control = m_jobControl.get(), forRun] {
        std::function<void()> finish;
        try {                                          // niente che esca dal lavoro può chiudere il programma
            finish = work(control);
        } catch (const LimitPause &) {
            finish = [this, connection = control->pausedForConnection()] {     // il controllo non c'è più, quando gira
                if (connection)                        // il limite lo dice later, alla fine: il lavoro riparte da sé
                    say(QStringLiteral("Lavoro fermato: manca la connessione. Ciò che è fatto resta: rifallo quando torna."));
            };
        } catch (const Stopped &) {
            finish = [this] { say(QStringLiteral("Lavoro fermato.")); };
        } catch (const std::exception &e) {
            const QString why = QString::fromUtf8(e.what());
            finish = [this, why] { say(QStringLiteral("Il lavoro si è interrotto: %1").arg(why)); };
        }
        QMetaObject::invokeMethod(this, [this, finish, work, forRun] {
            m_jobThread->wait();
            m_jobThread->deleteLater();
            m_jobThread = nullptr;
            const bool stopped = m_jobControl && (m_jobControl->stopped() || m_jobControl->pausedUntil().isValid());
            // fermato dal limite (non dalla rete): riparte da sé quando la finestra si azzera
            QDateTime limit = m_jobControl && !m_jobControl->pausedForConnection() ? m_jobControl->pausedUntil() : QDateTime();
            const bool byCap = m_jobControl && m_jobControl->pausedForCap();
            if (const QDateTime known = tx::usage::current().blockedUntil(); limit.isValid() && known.isValid())
                limit = known;                         // l'ora detta dal CLI, più esatta di quella letta dal messaggio
            const QString title = m_jobTitle;
            m_jobControl.reset();
            m_recent.prepend(QVariantMap{{"title", m_jobTitle}, {"when", QTime::currentTime().toString("HH:mm")}, {"stopped", stopped}});
            while (m_recent.size() > 12)
                m_recent.removeLast();
            finish();
            if (limit.isValid())
                later(title, forRun ? std::function<void()>([this] { resumeRun(); })
                           : std::function<void()>([this, title, work, forRun] { restartJob(title, work, forRun); }), limit,
                      forRun ? QStringLiteral("lavoro:") + m_run.id : QString(), byCap);
            m_pausedUntil = {};
            m_pauseConnection = m_pauseCap = m_offline = false;
            emit jobChanged();
        });
    });
    m_jobThread->start();
    emit jobChanged();
    emit jobProgressChanged();
}

void Workspace::setAgentRunning(bool running)
{
    if (m_agentRunning == running)
        return;
    m_agentRunning = running;
    if (running) {
        m_turnJobs.clear();
        for (const QVariant &job : std::as_const(m_jobs))
            m_turnJobs.insert(job.toMap().value("id").toString(), job.toMap().value("state").toString());
    }
    emit busyChanged();
}

void Workspace::agentTurnDone()
{
    if (!hasProject())
        return;
    // un piano consegnato in questo turno si apre da sé: rispetto ai lavori di quando l'agente ha cominciato (l'albero si
    // rilegge anche durante il turno)
    const QHash<QString, QString> before = m_turnJobs;
    checkpoint(QStringLiteral("Agente"));
    styleFileChanged();                                // se l'agente ha toccato lo stile, la descrizione lo segue
    loadSettings();
    refreshTreeNow();
    emit filesChanged();
    for (const QVariant &job : std::as_const(m_jobs)) {
        const QVariantMap now = job.toMap();
        if (before.value(now.value("id").toString()) != now.value("state").toString() && now.value("state") != "in_corso")
            emit planReady(now.value("id").toString());
    }
    QTimer::singleShot(0, this, &Workspace::nextAgentAction);   // ciò che l'agente ha avviato parte adesso
}

void Workspace::agentOpen(const QJsonObject &arguments)
{
    const QString where = arguments.value("dove").toString(), lesson = arguments.value("lezione").toString();
    if (where == "impostazioni")
        return emit settingsAsked();
    const QString target = where == "lezione" ? lesson
                         : where.startsWith("rivedi_") ? "rivedi:" + where.mid(7)
                         : where == "piano" ? "piano:" + arguments.value("lavoro").toString()
                         : where == "lavoro" ? "lavoro:" + arguments.value("lavoro").toString()
                         : where == "profilo" ? QStringLiteral("profilo:") : QString();
    if (!target.isEmpty())
        emit openAsked(target, where == "lezione" ? QString() : lesson, arguments.value("riga").toInt());
}

void Workspace::queueAgentAction(const QJsonObject &arguments, const QString &title)
{
    m_agentActions.append({arguments, title});
    if (!m_agentRunning)
        QTimer::singleShot(0, this, &Workspace::nextAgentAction);
}

void Workspace::nextAgentAction()
{
    if (!hasProject() || m_agentActions.isEmpty() || busy())
        return;
    const auto [arguments, title] = m_agentActions.takeFirst();
    say(QStringLiteral("Avviato dall'agente: %1.").arg(title));
    agentAction(arguments);
    if (!m_agentActions.isEmpty() && !busy())          // non è partito niente (o ha già finito): la prossima
        QTimer::singleShot(0, this, &Workspace::nextAgentAction);
}

void Workspace::agentAction(const QJsonObject &arguments)
{
    const QString action = arguments.value("azione").toString(), lesson = arguments.value("lezione").toString();
    if (action == "compila") {
        compileDocument();
    } else if (action == "smista") {
        QStringList waiting;
        for (const QVariant &q : std::as_const(m_queue))
            if (q.toMap().value("state") == "smistare" || q.toMap().value("state") == "errore")
                waiting << q.toMap().value("file").toString();
        if (waiting.isEmpty())
            say(QStringLiteral("Non c'è niente da smistare."));
        else
            sortMaterial(waiting);
    } else if (action == "risolvi_errori") {
        fixAll(lesson);
    } else if (action == "impagina") {
        paginateLesson(lesson);
    } else if (action == "decidi_dubbi") {
        decideDoubts(lesson, {});
    } else if (action == "ridisegna_figura") {
        redoFigure(arguments.value("figura").toString(), QStringLiteral("ridisegna"), arguments.value("commento").toString());
    }
}

QVariantMap Workspace::plan(const QString &id) const { return plans::load(m_project, id).toVariantMap(); }

// Le modifiche al piano, una per una sul file (plans::, sort::setField); la vista si rilegge, tranne mentre si scrive
// un'istruzione (rileggere il piano a ogni tasto toglierebbe il cursore)
void Workspace::setPlanEntry(const QString &id, int section, int entry, const QString &key, const QVariant &value)
{
    if (hasProject() && plans::setEntry(m_project, id, section, entry, key, QJsonValue::fromVariant(value)) && key == "fare")
        emit planEdited(id);
}

void Workspace::setPlanAnswer(const QString &id, int question, const QString &answer)
{
    if (hasProject() && plans::setAnswer(m_project, id, question, answer))
        emit planEdited(id);
}

void Workspace::setPlanField(const QString &id, const QString &list, int index, const QString &key, const QVariant &value)
{
    if (hasProject() && sort::setField(m_project, m_settings.quality, id, list, index, key, QJsonValue::fromVariant(value)) && key != "nota")
        emit planEdited(id);
}

void Workspace::setPlanOrder(const QString &id, bool keep)
{
    if (hasProject() && plans::setOrder(m_project, id, keep))
        emit planEdited(id);
}

void Workspace::setPlanComment(const QString &id, const QString &text)
{
    if (hasProject())
        plans::setText(m_project, id, "commento", text);
}

void Workspace::setOutlineNote(const QString &id, const QString &text)
{
    if (hasProject())
        plans::setText(m_project, id, "nota_scaletta", text);
}

// Ci sono istruzioni per rifare il piano: quelle scritte, o (nel piano dei concetti) un programma del corso diverso da
// quello con cui è stata fatta la mappa.
bool Workspace::planHasInstructions(const QString &id) const
{
    const QJsonObject plan = plans::load(m_project, id);
    return plans::hasInstructions(plan) || (plan.value("formato").toString() == "concetti" && plan.value("stato").toString() == "piano" && plan.value("programma").toString() != m_settings.program);
}

QString Workspace::planRevision(const QString &id)
{
    return prompts::planRevision(id, plans::load(m_project, id));
}

void Workspace::discardPlan(const QString &id)
{
    plans::discard(m_project, id);
    refreshTree();
}

void Workspace::archivePlan(const QString &id)
{
    const QString file = plans::archive(m_project, id);
    run::forget(m_project, id);                        // un lavoro di «Avvia» letto e archiviato: via i registri e la copia
    if (id == m_run.id) {
        m_run.id.clear();
        m_run.state.clear();
        emit runChanged();
    }
    refreshTree();
    if (!file.isEmpty())
        say(QStringLiteral("Archiviato fra gli esiti: %1.").arg(QFileInfo(file).completeBaseName()));
}

QStringList Workspace::localPaths(const QList<QUrl> &urls)
{
    QStringList out;
    for (const QUrl &url : urls)
        out << localPath(url);
    return out;
}

void Workspace::addMaterial(const QStringList &paths, const QString &lesson)
{
    if (!hasProject() || paths.isEmpty())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    int skipped = 0;
    const QStringList added = newlesson::toQueue(m_project, paths, lesson, &skipped);
    // nella prima frase: la barra mostra solo quella
    const QString left = skipped == 0 ? QString()
                       : skipped == 1 ? QStringLiteral(" (uno lasciato fuori: vuoto, o Texfix non sa leggerlo)")
                       : QStringLiteral(" (%1 lasciati fuori: vuoti, o Texfix non sa leggerli)").arg(skipped);
    if (added.isEmpty())
        return say(skipped > 0 ? QStringLiteral("Niente da aggiungere%1.").arg(left) : QStringLiteral("Non riesco a copiare i file nel progetto."));
    checkpoint(QStringLiteral("Materiale aggiunto"));
    refreshTree();                                     // resta in arrivo: lo riconosce «Smista», quando l'utente vuole
    say(QStringLiteral("%1 in arrivo%2: «Smista» %3 riconosce e fa il piano.").arg(plural(added.size(), "file", "file"), left, added.size() == 1 ? "lo" : "li"));
}

void Workspace::newVersion(const QString &used, const QString &path)
{
    if (!hasProject() || !QFileInfo(path).isFile())
        return;
    // arriva con il nome della fonte usata: il piano la riconosce come sua versione nuova
    checkpoint(QStringLiteral("Modifiche a mano"));
    QDir().mkpath(m_project.path(Project::QUEUE));
    const QString target = files::freeName(m_project.path(Project::queued(QFileInfo(used).completeBaseName()) + '.' + QFileInfo(path).suffix()));
    if (!QFile::copy(path, target))
        return say(QStringLiteral("Non riesco a copiare il file nel progetto."));
    sources::chooseVersion(m_project, m_project.relative(target), used);   // vale anche con un'altra estensione
    checkpoint(QStringLiteral("Materiale aggiunto"));
    refreshTree();
    say(QStringLiteral("%1 è in arrivo: «Smista» la confronta con la versione di prima e fa il piano.").arg(QFileInfo(target).fileName()));
}

QVariantMap Workspace::sourceMap() const
{
    if (!hasProject())
        return {};
    QHash<QString, QString> label;                     // argomento → il suo titolo
    for (const Lesson &lesson : m_project.lessons())
        label.insert(lesson.file, lesson.title);
    auto lessonsOf = [&](const QStringList &files) {
        QVariantList out;
        for (const QString &f : files)
            out << QVariantMap{{"file", f}, {"label", label.value(f, QFileInfo(f).completeBaseName())}};
        return out;
    };
    const sources::Map map = sources::map(m_project);
    QVariantList originals, children;
    for (const sources::Original &o : map.originals) {
        QVariantList kids;
        for (int c : o.children)
            kids << c;
        originals << QVariantMap{{"file", o.file}, {"name", o.name}, {"lessons", lessonsOf(o.lessons)}, {"children", kids}};
    }
    for (const sources::Child &c : map.children) {
        QVariantList parents;
        for (const sources::Parent &p : c.parents)
            parents << QVariantMap{{"name", p.name}, {"file", p.file}, {"pages", p.pages}, {"concepts", p.concepts}, {"before", p.before}};
        QVariantList units;
        for (const sources::UnitRef &u : c.units)
            units << QVariantMap{{"name", u.name}, {"also", u.also}};
        children << QVariantMap{{"file", c.file}, {"name", c.name}, {"arriving", c.arriving}, {"purpose", c.purpose},
                                {"created", c.created}, {"lessons", lessonsOf(c.lessons)}, {"parents", parents}, {"units", units}};
    }
    return {{"originals", originals}, {"children", children}};
}

void Workspace::addDocuments(const QStringList &paths)
{
    if (!hasProject() || paths.isEmpty())
        return;
    int n = 0;
    for (const QString &path : paths)
        n += QFileInfo(path).isFile() && QFile::copy(path, files::freeName(m_project.path("docs/" + QFileInfo(path).fileName())));
    refreshTree();
    say(n == 1 ? QStringLiteral("Un file aggiunto fra quelli da consultare.") : QStringLiteral("%1 file aggiunti fra quelli da consultare.").arg(n));
}

void Workspace::sortMaterial(const QStringList &sources) { sortJob(sources, {}, {}); }

void Workspace::reviseSortPlan(const QString &id)
{
    const QJsonObject plan = plans::load(m_project, id);
    QStringList sources;
    for (const QJsonValue &f : plan.value("file").toArray())
        if (QFileInfo::exists(m_project.path(f.toString())))
            sources << f.toString();
    sortJob(sources, plan, id);
}

void Workspace::sortJob(const QStringList &sources, const QJsonObject &previous, const QString &replaces)
{
    if (!hasProject() || sources.isEmpty())
        return;
    if (busy()) {                                      // si riconosce appena niente lavora: intanto la riga lo dice
        m_sortWaiting.append(sources);
        refreshTree();
        return say(QStringLiteral("Riconosco il materiale appena finisce il lavoro in corso."));
    }
    if (limited(QStringLiteral("Riconosco il materiale"), [this, sources, previous, replaces] { sortJob(sources, previous, replaces); }, "smista:" + sources.join('|')))
        return;
    for (const QString &source : sources)
        m_unrecognized.remove(source);
    holdNext({});                                      // fa il piano e basta
    startJob(QStringLiteral("Riconosco il materiale"), [this, sources, previous, replaces, project = m_project, settings = m_settings](JobControl *control) {
        const sort::Outcome outcome = sort::plan(project, settings, sources, control, previous);
        return std::function<void()>([this, outcome, sources, replaces, project] {
            for (auto it = outcome.unread.begin(); it != outcome.unread.end(); ++it)
                m_unrecognized.insert(it.key(), it.value());
            if (outcome.plan.isEmpty()) {              // niente in silenzio: il perché resta accanto a ogni file
                const QString why = outcome.failure.isEmpty() ? QStringLiteral("non sono riuscito a fare il piano") : outcome.failure;
                for (const QString &source : sources)
                    if (!m_unrecognized.contains(source))
                        m_unrecognized.insert(source, why);
                saveUnrecognized();
                refreshTree();
                const QString said = why.left(1).toLower() + why.mid(1);
                return say(QStringLiteral("Materiale non riconosciuto: %1 Resta in arrivo; «Riprova» lo rifà.").arg(said.endsWith('.') ? said : said + '.'));
            }
            plans::discard(project, replaces);         // il piano rifatto prende il posto di quello di prima
            saveUnrecognized();
            refreshTree();
            say(QStringLiteral("Piano del materiale pronto. Costo: %1 $.").arg(words::dollars(outcome.cost)));
            emit planReady(outcome.plan);
        });
    });
    refreshTree();                                     // le righe in arrivo dicono che si sta riconoscendo
}

void Workspace::nextSort()
{
    if (m_sortWaiting.isEmpty() || busy() || !hasProject())
        return;
    const QStringList sources = m_sortWaiting.takeFirst();
    QStringList left;
    for (const QString &source : sources)
        if (QFileInfo::exists(m_project.path(source)))
            left << source;
    sortJob(left, {}, {});
}

void Workspace::saveUnrecognized()
{
    QJsonObject saved;
    for (auto it = m_unrecognized.begin(); it != m_unrecognized.end(); ++it)
        if (QFileInfo::exists(m_project.path(it.key())))
            saved.insert(it.key(), it.value());
    files::writeObject(m_project.path(UNRECOGNIZED), saved);
}

QString Workspace::pausedUntil() const { return m_pausedUntil.isValid() ? words::when(m_pausedUntil) : QString(); }

void Workspace::restartJob(const QString &title, std::function<std::function<void()>(JobControl *)> work, bool forRun)
{
    if (limited(title, [this, title, work, forRun] { restartJob(title, work, forRun); }))
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    startJob(title, work, forRun);
}

bool Workspace::limited(const QString &title, std::function<void()> again, const QString &key, bool capped)
{
    if (m_tryAnyway) {
        m_tryAnyway = false;
        return false;
    }
    if (const QDateTime until = tx::usage::current().blockedUntil(); until.isValid()) {
        later(title, std::move(again), until, key);
        return true;
    }
    if (const QDateTime until = capped ? tx::usage::cappedUntil() : QDateTime(); until.isValid()) {
        later(title, std::move(again), until, key, true);
        return true;
    }
    return false;
}

QString Workspace::pace() const { return Model::pace(); }

void Workspace::setPace(const QString &pace)
{
    if (pace == Model::pace())
        return;
    Model::setPace(pace);
    settings().setValue("lavori/velocita", Model::pace());
    emit usageChanged();
    say(QStringLiteral("Velocità dei lavori: %1, %2%3.").arg(Model::pace(), Model::paceWords(Model::pace()),
                                                           jobRunning() ? QStringLiteral(" (vale per ciò che parte da adesso)") : QString()));
}

void Workspace::setCapOn(bool on)
{
    if (on == m_capOn)
        return;
    m_capOn = on;
    settings().setValue("lavori/tetto", on);
    tx::usage::setCap(on ? m_capPercent / 100.0 : 0);
    emit usageChanged();
    QTimer::singleShot(0, this, &Workspace::nextLater);   // senza tetto, ciò che lo aspettava può partire
}

void Workspace::setCapPercent(int percent)
{
    percent = qBound(10, percent, 95);
    if (percent == m_capPercent)
        return;
    m_capPercent = percent;
    settings().setValue("lavori/tetto_percento", percent);
    if (m_capOn)
        tx::usage::setCap(percent / 100.0);
    emit usageChanged();
    QTimer::singleShot(0, this, &Workspace::nextLater);
}

QVariantMap Workspace::windowsFor(double dollars) const
{
    const tx::usage::Rate rate = tx::usage::perDollar();
    if (!rate.known() || dollars <= 0)
        return {{"known", false}};
    const tx::usage::State s = tx::usage::current();
    const QDateTime now = QDateTime::currentDateTime();
    const double capacity = m_capOn ? m_capPercent / 100.0 : 1.0;   // quanto di una finestra può usare un lavoro
    const double need = dollars * rate.hours;           // in finestre intere (1 = una finestra di 5 ore)
    const bool reset = !s.hours.resets.isValid() || s.hours.resets <= now;
    const double left = qMax(0.0, capacity - (reset || !s.hours.known() ? 0.0 : s.hours.used));   // quanto resta in questa
    const int hoursPercent = qMax(1, qRound(need * 100));
    QString text;
    int windows = 1;
    const QString capped = m_capOn ? QStringLiteral(", con il tetto al %1%").arg(m_capPercent) : QString();
    if (need <= left) {
        text = QStringLiteral("Ci sta nella finestra di adesso: circa il %1% di una finestra di 5 ore").arg(hoursPercent);
    } else if (left <= 0.02 && need <= capacity) {
        text = QStringLiteral("La finestra di adesso è finita%1: basta la prossima, circa il %2% di una finestra di 5 ore")
                   .arg(m_capOn ? QStringLiteral(" (o è al tetto)") : QString()).arg(hoursPercent);
    } else {
        windows = (left > 0.02 ? 1 : 0) + int(std::ceil((need - left) / capacity));
        text = QStringLiteral("Ci vogliono circa %1 finestre di 5 ore (il %2% di una finestra in tutto%3); il lavoro si ferma quando "
                              "una finestra finisce e riparte da sé")
                   .arg(qMax(2, windows)).arg(hoursPercent).arg(capped);
    }
    QVariantMap out{{"known", true}, {"windows", windows}, {"hoursPercent", hoursPercent}};
    if (rate.week > 0) {
        const int weekPercent = qMax(1, qRound(dollars * rate.week * 100));
        out["weekPercent"] = weekPercent;
        const int weekLeft = s.week.known() && s.week.resets.isValid() && s.week.resets > now ? qRound((1 - s.week.used) * 100) : 100;
        text += weekPercent > weekLeft ? QStringLiteral(", e circa il %1% della settimana: più di quanto ne resta (%2%)").arg(weekPercent).arg(weekLeft)
                                       : QStringLiteral(", e circa il %1% della settimana").arg(weekPercent);
    }
    out["text"] = text + '.';
    return out;
}

QVariantMap Workspace::planCost(const QString &id) const
{
    const QJsonObject plan = plans::load(m_project, id);
    if (plan.isEmpty())
        return {};
    const double dollars = plan.contains("stima") ? plan.value("stima").toDouble() : sort::estimate(m_project, plan, m_settings.quality).total();
    return {{"dollars", words::dollars(dollars)}, {"windows", windowsFor(dollars)}};
}

void Workspace::later(const QString &title, std::function<void()> again, const QDateTime &until, const QString &key, bool byCap)
{
    const QString same = key.isEmpty() ? title : key;
    for (const Later &l : std::as_const(m_later))      // la stessa azione chiesta due volte aspetta una volta sola
        if (l.key == same)
            return say(QStringLiteral("«%1» aspetta già la ripresa: riparte da sé %2.").arg(title, words::when(l.until)));
    const QDateTime at = until.isValid() ? until : QDateTime::currentDateTime().addSecs(30 * 60);
    m_later.append({title, std::move(again), at, same, byCap});
    say(byCap ? QStringLiteral("L'utilizzo di Claude è al tetto dei lavori (%1%): «%2» riparte da sé %3.").arg(m_capPercent).arg(title, words::when(at))
              : QStringLiteral("Limite di utilizzo di Claude raggiunto: «%1» riparte da sé %2.").arg(title, words::when(at)));
    emit waitingLimitChanged();
}

QVariantList Workspace::waitingLimit() const
{
    QVariantList out;
    for (const Later &l : m_later)
        out << QVariantMap{{"title", l.title}, {"until", words::when(l.until)}, {"cap", l.cap}, {"key", l.key}};
    return out;
}

void Workspace::retryLater(int index)
{
    if (index < 0 || index >= m_later.size())
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    const Later l = m_later.takeAt(index);
    emit waitingLimitChanged();
    // si prova davvero, anche se il limite ricordato non è ancora passato (l'utilizzo può essere stato comprato): se
    // c'è ancora, la chiamata lo dice e l'azione torna ad aspettare
    m_tryAnyway = true;
    l.again();
    m_tryAnyway = false;
}

void Workspace::dropLater(int index)
{
    if (index < 0 || index >= m_later.size())
        return;
    m_later.removeAt(index);
    emit waitingLimitChanged();
}

void Workspace::nextLater()
{
    if (m_later.isEmpty() || busy() || !hasProject() || m_later.first().until > QDateTime::currentDateTime())
        return;
    retryLater(0);
}

// L'utilizzo si legge dalle chiamate di Texfix; ciò che si usa fuori (un'altra chat, Claude Code) lo si vede solo
// chiedendo: se l'ultimo dato ha più di `maxAge` secondi, `/usage` del CLI in un thread (senza modello, non costa).
// Solo con la finestra in primo piano (nessuno guarda la barra) e mai con un finto modello (le prove contano le chiamate).
void Workspace::refreshUsage(int maxAge)
{
    if (m_usageAsking || !qEnvironmentVariableIsEmpty("TEXFIX_CLAUDE") || tx::Model::reportUnknown())
        return;
    if (maxAge > 60 && QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;
    const tx::usage::State s = tx::usage::current();
    if (s.seen.isValid() && s.seen.secsTo(QDateTime::currentDateTime()) < maxAge)
        return;
    m_usageAsking = true;
    QThreadPool::globalInstance()->start([this] {
        tx::Model::checkUsage();
        QMetaObject::invokeMethod(this, [this] {
            m_usageAsking = false;
            emit usageChanged();
        });
    });
}

QVariantMap Workspace::usage() const
{
    const tx::usage::State s = tx::usage::current();
    if (!s.known())
        return {{"known", false}};
    const QDateTime now = QDateTime::currentDateTime();
    auto window = [&](const tx::usage::Window &w) {
        // passata l'ora in cui si azzera, ciò che diceva l'ultima chiamata non vale più
        const bool reset = w.resets.isValid() && w.resets <= now;
        return QVariantMap{{"known", w.known()}, {"used", reset ? 0 : qRound(w.used * 100)}, {"resets", w.resets.isValid() && !reset ? words::when(w.resets) : QString()},
                           {"status", reset ? QStringLiteral("allowed") : w.status}};
    };
    QVariantMap out{{"known", true}, {"hours", window(s.hours)}, {"week", window(s.week)},
                    {"ago", s.seen.isValid() ? int(s.seen.secsTo(now) / 60) : -1}};
    if (const QDateTime until = s.blockedUntil(); until.isValid())
        out["blocked"] = words::when(until);
    // mentre si lavora: a questo ritmo, quando si arriva al limite (se prima che la finestra si azzeri)
    if (m_workStarted.isValid()) {
        const QDateTime end = tx::usage::runsOutAt(m_workStarted);
        if (end.isValid() && (!s.hours.resets.isValid() || end < s.hours.resets)) {
            const qint64 minutes = qMax<qint64>(1, now.secsTo(end) / 60);
            out["runsOut"] = minutes < 90 ? QStringLiteral("fra circa %1 minuti").arg(minutes) : words::when(end);
            out["runsOutMinutes"] = double(minutes);
        }
    }
    return out;
}

bool Workspace::hasRepository() const { return hasProject() && git::hasRepository(m_project); }

QVariantList Workspace::gitChanges() const
{
    QVariantList out;
    for (const git::Change &c : git::changes(m_project))
        out << QVariantMap{{"file", c.file}, {"state", c.state}};
    return out;
}

QVariantList Workspace::gitLog() const
{
    QVariantList out;
    for (const git::Entry &e : git::log(m_project))
        out << QVariantMap{{"hash", e.hash}, {"when", e.when}, {"subject", e.subject}};
    return out;
}

QString Workspace::gitDiff(const QString &what) const
{
    return what.startsWith("commit:") ? git::show(m_project, what.mid(7)) : git::diff(m_project, what.mid(5));
}

QString Workspace::gitCommit(const QString &message, const QStringList &files)
{
    const QString error = git::commit(m_project, message, files);
    refreshTree();
    emit treeChanged();
    if (error.isEmpty())
        say(QStringLiteral("Commit fatto."));
    return error;
}

void Workspace::gitInit()
{
    git::init(m_project);
    refreshTree();
    emit treeChanged();
}

QString Workspace::renameFile(const QString &file, const QString &newName)
{
    if (busy())
        return QStringLiteral("Aspetta la fine del lavoro in corso.");
    if (isLesson(file)) {                              // una lezione porta con sé ciò che Texfix ne ricorda
        QString name = newName.trimmed();
        if (name.isEmpty() || name.contains('/'))
            return QStringLiteral("Serve un nome, senza barre.");
        if (QFileInfo(name).suffix().isEmpty())
            name += QStringLiteral(".tex");
        const QString to = QFileInfo(file).path() + '/' + name;
        return to == file ? QString() : renameLessons({{file, to}}, QStringLiteral("File rinominato"));
    }
    checkpoint(QStringLiteral("Modifiche a mano"));
    const QString error = fileops::rename(m_project, file, newName);
    if (!error.isEmpty())
        return error;
    checkpoint(QStringLiteral("File rinominato"));
    refreshTree();
    QString name = newName.trimmed();
    if (QFileInfo(name).suffix().isEmpty() && !QFileInfo(file).suffix().isEmpty())
        name += '.' + QFileInfo(file).suffix();
    emit fileRenamed(file, QFileInfo(file).path() + '/' + name);
    return {};
}

void Workspace::renumberTopics()
{
    if (!hasProject() || busy() || resumable() || m_closing || !m_later.isEmpty() || !m_sortWaiting.isEmpty() || !m_agentActions.isEmpty())
        return;
    const QHash<QString, QString> map = course::numbering(m_project);
    if (map.isEmpty())
        return;
    if (const QString error = renameLessons(map, QStringLiteral("File degli argomenti rinumerati")); !error.isEmpty())
        say(error);
}

QString Workspace::renameLessons(const QHash<QString, QString> &map, const QString &title)
{
    emit aboutToRenameFiles();                         // ciò che è in sospeso negli editor va nel file di prima
    checkpoint(QStringLiteral("Modifiche a mano"));
    if (const QString error = course::renameTopics(m_project, map); !error.isEmpty())
        return error;
    checkpoint(title);                                 // ⌘Z torna ai nomi di prima

    // ciò che la finestra tiene per file
    auto rekey = [&map](QHash<QString, QString> &hash) {
        QHash<QString, QString> out;
        for (auto it = hash.cbegin(); it != hash.cend(); ++it)
            out.insert(map.value(it.key(), it.key()), it.value());
        hash = out;
    };
    rekey(m_states);
    rekey(m_details);
    for (QVariant &v : m_issues) {
        QVariantMap issue = v.toMap();
        issue["file"] = map.value(issue.value("file").toString(), issue.value("file").toString());
        v = issue;
    }
    m_shotsTried.clear();
    // il PDF del documento ha ancora i nomi di prima: i salti li traducono finché non si ricompila
    QHash<QString, QString> now;
    for (auto it = map.cbegin(); it != map.cend(); ++it)
        now.insert(it.value(), inPdf(it.key()));
    for (auto it = m_inPdf.cbegin(); it != m_inPdf.cend(); ++it)
        if (!map.contains(it.key()) && !now.contains(it.key()))
            now.insert(it.key(), it.value());
    for (auto it = now.begin(); it != now.end();)
        it = it.key() == it.value() ? now.erase(it) : std::next(it);
    m_inPdf = now;
    QJsonObject names;
    for (auto it = m_inPdf.cbegin(); it != m_inPdf.cend(); ++it)
        names.insert(it.key(), it.value());
    files::writeObject(m_project.path(NAMES_IN_PDF), names);
    if (!m_pdf.isEmpty() && !QFileInfo::exists(m_pdf)) {   // il PDF di una lezione rinominata: si rifà
        const QString whole = Compiler::pdfOf(m_project, {});
        m_pdf = QFileInfo::exists(whole) ? whole : QString();
        emit pdfChanged();
    }

    refreshTreeNow();
    emit issuesChanged();
    QVariantMap renamed;
    for (auto it = map.cbegin(); it != map.cend(); ++it)
        renamed.insert(it.key(), it.value());
    emit filesRenamed(renamed);
    emit filesChanged();
    if (map.size() == 1)
        say(QStringLiteral("«%1» ora si chiama «%2».").arg(QFileInfo(map.cbegin().key()).fileName(), QFileInfo(map.cbegin().value()).fileName()));
    else
        say(QStringLiteral("I file degli argomenti hanno il nome del loro posto nel documento: %1 rinominati (⌘Z li riporta come erano).").arg(map.size()));
    return {};
}

QString Workspace::inPdf(const QString &file) const { return m_inPdf.value(file, file); }

void Workspace::duplicateFile(const QString &file)
{
    checkpoint(QStringLiteral("Modifiche a mano"));
    if (fileops::duplicate(m_project, file).isEmpty())
        return say(QStringLiteral("Non riesco a duplicare il file."));
    checkpoint(QStringLiteral("File duplicato"));
    refreshTree();
}

void Workspace::trashFile(const QString &file)
{
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    const QString error = fileops::trash(m_project, file);
    if (!error.isEmpty())
        return say(error);
    checkpoint(QStringLiteral("File nel Cestino"));     // ⌘Z lo riporta
    refreshTree();
    emit fileRenamed(file, QString());
    say(QStringLiteral("«%1» è nel Cestino.").arg(QFileInfo(file).fileName()));
}

void Workspace::revealFile(const QString &file) const
{
    const QString path = m_project.path(file);
#if defined(Q_OS_MACOS)
    QProcess::startDetached("open", {"-R", path});
#elif defined(Q_OS_WIN)
    QProcess::startDetached("explorer", {"/select," + QDir::toNativeSeparators(path)});
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).path()));     // la cartella che lo contiene
#endif
}

void Workspace::copyText(const QString &text) const { QGuiApplication::clipboard()->setText(text); }

void Workspace::setProgram(const QString &path)
{
    if (!hasProject())
        return;
    Settings settings = Settings::load(m_project);
    if (path.isEmpty()) {
        settings.program.clear();
    } else {
        const QFileInfo info(path);
        QString inside = m_project.relative(info.absoluteFilePath());
        if (!info.isFile())
            return say(QStringLiteral("Non trovo %1.").arg(path));
        if (inside.isEmpty() || inside.startsWith("..") || QFileInfo(inside).isAbsolute()) {   // da fuori: va fra i documenti
            const QString copy = files::freeName(m_project.path("docs/" + info.fileName()));
            QDir().mkpath(m_project.path("docs"));
            if (!QFile::copy(path, copy))
                return say(QStringLiteral("Non riesco a copiare %1 nel progetto.").arg(info.fileName()));
            inside = m_project.relative(copy);
        }
        settings.program = inside;
    }
    settings.save(m_project);
    loadSettings();
    refreshTree();
    say(path.isEmpty() ? QStringLiteral("Il corso non ha più un programma.")
                       : QStringLiteral("Il programma del corso è %1: gli argomenti seguiranno il suo ordine.").arg(QFileInfo(settings.program).fileName()));
}

QStringList Workspace::styleLibrary() const { return styleswitch::library(); }

void Workspace::useLibraryStyle(const QString &name)
{
    if (!hasProject())
        return;
    const styleswitch::Imported in = styleswitch::importFromLibrary(m_project, name);
    if (!in.error.isEmpty())
        return say(in.error);
    applyStyle(name);
}

void Workspace::setShowTags(bool show)
{
    if (show == m_showTags)
        return;
    m_showTags = show;
    settings().setValue("vista/tag", show);
    emit tagsChanged();
    computeTags();
}

void Workspace::setMarkHidden(const QString &mark, bool hidden)
{
    m_hiddenMarks.removeAll(mark);
    if (hidden)
        m_hiddenMarks << mark;
    emit tagsChanged();
}

QVariantList Workspace::tagSources() const
{
    QVariantList out;
    if (!hasProject())
        return out;
    for (const provenance::Source &s : provenance::sources(m_project, m_style))
        out << QVariantMap{{"mark", s.mark}, {"name", s.name}, {"path", s.path}, {"hidden", m_hiddenMarks.contains(s.mark)}};
    return out;
}

// Dove cade ogni blocco lo dice la compilazione: si calcola in un thread, e resta solo l'ultimo calcolo chiesto.
void Workspace::computeTags()
{
    const int run = ++m_tagsRun;
    if (!m_showTags || m_pdf.isEmpty() || !hasProject()) {
        if (!m_tags.isEmpty()) {
            m_tags.clear();
            emit tagsChanged();
        }
        return;
    }
    QThreadPool::globalInstance()->start([this, run, project = m_project, style = m_style, pdf = m_pdf] {
        QHash<QString, QString> paths;
        for (const provenance::Source &s : provenance::sources(project, style))
            paths.insert(s.name, s.path);
        QVariantList tags;
        for (const provenance::Tag &t : provenance::tags(project, style, pdf))
            tags << QVariantMap{{"page", t.page}, {"y", t.y}, {"mark", t.mark}, {"source", t.source}, {"sourcePage", t.sourcePage},
                                {"path", paths.value(t.source)}, {"block", t.block}};
        QMetaObject::invokeMethod(this, [this, run, tags] {
            if (run != m_tagsRun)
                return;
            m_tags = tags;
            emit tagsChanged();
        });
    });
}

QString Workspace::fileStamp(const QString &path) const
{
    const QFileInfo info(QFileInfo(path).isAbsolute() ? path : m_project.path(path));
    return info.exists() ? QString::number(info.lastModified().toMSecsSinceEpoch()) + '-' + QString::number(info.size()) : QString();
}

QUrl Workspace::fileUrl(const QString &path, bool stamped) const
{
    if (path.isEmpty())
        return {};
    QUrl url = QUrl::fromLocalFile(QFileInfo(path).isAbsolute() ? path : m_project.path(path));
    if (stamped)
        url.setQuery(fileStamp(path));
    return url;
}

void Workspace::recheckFigures()
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    emit agentAsked(prompts::recheckFigures(), QStringLiteral("Figure: ricontrollo con le fonti"));
}

void Workspace::reopenLesson(const QString &lesson, const QString &section)
{
    if (refuseHeld(lesson))
        return;
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    QString error;
    if (section == "dubbi") {
        for (const review::Doubt &d : review::doubts(m_project, lesson))
            if (!d.open && error.isEmpty())
                error = review::reopen(m_project, lesson, d.id, false);
    } else {
        for (const review::Declared &d : review::declared(m_project, lesson)) {
            if (d.state == "tenuta")
                review::keep(m_project, lesson, d.hash, false);
            else if (d.state == "tolta" && error.isEmpty())
                error = review::restore(m_project, lesson, d.hash);
        }
    }
    decided(lesson, QStringLiteral("Lezione riaperta"), error);
}

bool Workspace::showsLesson(const QString &file) const { return hasProject() && m_pdf == Compiler::pdfOf(m_project, file); }
