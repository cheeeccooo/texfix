#include "core/Compiler.h"

#include "core/Files.h"
#include "core/Job.h"
#include "core/Settings.h"
#include "core/Snippets.h"
#include "core/Tools.h"
#include "core/TexLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QSet>
#include <QRegularExpression>
#include <QThread>

#include <atomic>

#include <optional>

using RE = QRegularExpression;

namespace {
// latexmk è finito male senza riscrivere il log: non ha potuto scrivere in build/ (o non ha trovato il documento)
constexpr const char *UNWRITTEN = "La compilazione non ha potuto scrivere in build/: la cartella del progetto non si può scrivere, "
                                  "o il disco è pieno. Il PDF e gli avvisi sono quelli di prima.";
QDateTime stamp(const QString &log) { return QFileInfo(log).lastModified(); }   // invalida se non c'è
// latexmk è uscito con un errore e il log non è cambiato: o non ha potuto scrivere (permessi, disco pieno) o non ha
// voluto rifare una compilazione già fallita con gli stessi sorgenti. Lo dice un byte scritto accanto al log.
bool unwritable(const QString &log, const QDateTime &before)
{
    const QFileInfo info(log);
    if (info.exists() && info.lastModified() != before)
        return false;
    QFile probe(info.absolutePath() + "/.prova-scrittura");
    const bool ok = probe.open(QIODevice::WriteOnly) && probe.write("x", 1) == 1 && probe.flush();
    probe.close();
    probe.remove();
    return !ok;
}

// Le compilazioni fatte: per ogni PDF i file del progetto che ha letto (dal .fls di latexmk) con la loro data e dimensione,
// e il risultato. Se niente è cambiato e il PDF è ancora quello, compilare di nuovo non serve: l'impaginazione e le
// correzioni misurano molte volte lo stesso testo (dopo ogni prova riuscita, a ogni giro). latexmk lo capirebbe da sé, ma
// in un decimo di secondo per volta.
struct Memo {
    QHash<QString, QString> inputs;                    // percorso assoluto → la sua impronta (fileStamp)
    QString pdf;
    tx::BuildResult result;
};
// Data e dimensione; per un file piccolo (le lezioni, gli stili) anche il contenuto: su un disco che tiene le date al
// secondo una prova e il suo ritorno, lunghi uguali («-1mm» e «-2mm»), avrebbero la stessa data.
QString fileStamp(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists())
        return {};
    QString out = QString::number(info.lastModified().toMSecsSinceEpoch()) + ' ' + QString::number(info.size());
    if (info.size() < 512 * 1024) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            out += ' ' + QString::fromLatin1(tx::files::sha1(f.readAll()));
    }
    return out;
}
QMutex memoLock;
std::atomic<int> g_asked{0}, g_made{0};
QHash<QString, Memo> &memos()
{
    static QHash<QString, Memo> all;
    return all;
}
// I file del progetto letti dalla compilazione: le righe INPUT del .fls dentro la cartella (non TeX e i suoi pacchetti)
QHash<QString, QString> inputsOf(const QString &root, const QString &fls)
{
    QHash<QString, QString> out;
    const QDir dir(root);
    const QString prefix = QDir::cleanPath(root) + '/';
    for (const QString &line : tx::files::read(fls).split('\n')) {
        if (!line.startsWith(QLatin1String("INPUT ")))
            continue;
        const QString path = QDir::cleanPath(dir.absoluteFilePath(line.mid(6).trimmed()));
        if (path.startsWith(prefix) && !out.contains(path))
            out.insert(path, fileStamp(path));
    }
    return out;
}
// Ciò che la compilazione scrive e rilegge la volta dopo (.aux, .toc…): se è cambiato, latexmk rifarebbe una passata
// (i rimandi si sistemano), e la memoria non deve impedirglielo. Il contenuto, prima della compilazione.
QHash<QString, QByteArray> auxiliaries(const QString &base)
{
    QHash<QString, QByteArray> out;
    const QFileInfo info(base);
    for (const QFileInfo &f : QDir(info.absolutePath()).entryInfoList({info.fileName() + ".*"}, QDir::Files))
        if (const QString ext = f.suffix(); f.size() < 4 * 1024 * 1024 && !QStringList{"pdf", "log", "gz", "fls", "fdb_latexmk", "tex"}.contains(ext)) {
            QFile file(f.absoluteFilePath());
            if (file.open(QIODevice::ReadOnly))
                out.insert(QDir::cleanPath(f.absoluteFilePath()), tx::files::sha1(file.readAll()));
        }
    return out;
}
// Vero se un file che la compilazione ha letto e poi riscritto è cambiato: la prossima ne farebbe un'altra
bool rewritten(const QString &root, const QString &fls, const QHash<QString, QByteArray> &before)
{
    const QDir dir(root);
    QSet<QString> read, written;
    for (const QString &line : tx::files::read(fls).split('\n')) {
        if (line.startsWith(QLatin1String("INPUT ")))
            read.insert(QDir::cleanPath(dir.absoluteFilePath(line.mid(6).trimmed())));
        else if (line.startsWith(QLatin1String("OUTPUT ")))
            written.insert(QDir::cleanPath(dir.absoluteFilePath(line.mid(7).trimmed())));
    }
    for (const QString &path : std::as_const(written)) {
        if (!read.contains(path) || path.endsWith(QLatin1String(".tex")))
            continue;
        QFile file(path);
        const QByteArray now = file.open(QIODevice::ReadOnly) ? tx::files::sha1(file.readAll()) : QByteArray();
        if (now != before.value(path))
            return true;
    }
    return false;
}
bool unchanged(const QString &pdf)
{
    const QMutexLocker lock(&memoLock);
    const auto it = memos().constFind(pdf);
    if (it == memos().cend() || it->inputs.isEmpty() || QFileInfo(pdf).lastModified().toMSecsSinceEpoch() != it->pdf.toLongLong())
        return false;
    for (auto in = it->inputs.cbegin(); in != it->inputs.cend(); ++in)
        if (fileStamp(in.key()) != in.value())
            return false;
    return true;
}
}

namespace tx {

namespace {
// Prima di compilare: i pacchetti che la lezione (o, per il documento, ogni lezione) chiede con «% package:» entrano nel
// progetto. Una lezione con un circuito compila da subito, chiunque l'abbia scritta.
void askPackages(const Project &project, const QString &lesson)
{
    QString text;
    if (!lesson.isEmpty())
        text = files::read(project.path(lesson));
    else
        for (const Lesson &l : project.lessons())
            text += files::read(project.path(l.file)) + '\n';
    Settings::askPackages(project, text);
}
}

namespace {
const char *const OUT = "build";
const char *const LESSONS = "build/lezioni";

QString stemOf(const QString &lesson) { return QFileInfo(lesson).completeBaseName(); }

// com'è andata una compilazione, in poche parole: «pulita», «2 errori · 3 righe fuori misura»
QString summary(const BuildResult &built)
{
    if (!built.failure.isEmpty())
        return built.failure;
    int errors = 0, rows = 0;
    for (const Issue &issue : built.issues) {
        if (issue.kind == Issue::Error)
            ++errors;
        else if (built.lesson.isEmpty() || issue.file == built.lesson)   // di una lezione, solo le sue righe
            ++rows;
    }
    return Compiler::said(errors, rows);
}

// Butta .aux e .fdb_latexmk (senza .fdb_latexmk latexmk rifà tutte le passate): dopo una compilazione interrotta il .aux
// può essere troncato. Su Windows pdflatex appena fermato può tenere ancora aperto il file: si riprova per un momento.
void dropAux(const QString &base)
{
    for (const char *ext : {".aux", ".fdb_latexmk"}) {
        const QString file = base + QLatin1String(ext);
        for (int i = 0; i < 20 && QFileInfo::exists(file) && !QFile::remove(file); ++i)
            QThread::msleep(100);
    }
}

int sectionsIn(const QString &text)
{
    int n = 0;                                         // quelle con l'asterisco non hanno numero
    for (QStringView line : QStringView(text).split('\n'))
        if (const Heading h = headingIn(line); h.found && !h.starred)
            ++n;
    return n;
}
}

bool BuildResult::hasErrors() const
{
    if (!failure.isEmpty())
        return true;
    for (const Issue &issue : issues)
        if (issue.kind == Issue::Error)
            return true;
    return false;
}

Compiler::Compiler(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<tx::BuildResult>();
    makeProcess();
    // A volte Qt non si accorge che latexmk è finito: resterebbe «in corso» per sempre. Se il processo non c'è più da
    // un paio di secondi, la compilazione si chiude da qui con ciò che dice il log.
    m_watch.setInterval(1000);
    connect(&m_watch, &QTimer::timeout, this, [this] {
        if (!isRunning())
            return m_watch.stop();
        if (!tools::gone(m_process->processId())) {
            m_goneTicks = 0;
        } else if (++m_goneTicks >= 2) {
            abandon();
            finish();
        }
    });
}

Compiler::~Compiler()
{
    blockSignals(true);                                // chi ascoltava si sta già smontando
    m_process->disconnect(this);
    if (isRunning()) {                                 // alla chiusura: niente attese senza limite
        tools::stopGroup(m_process->processId());
        if (!m_process->waitForFinished(1500))
            abandon();
    }
}

bool Compiler::isRunning() const { return m_process->state() != QProcess::NotRunning; }

void Compiler::makeProcess()
{
    m_process = new QProcess(this);
    tools::ownGroup(*m_process);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &Compiler::readOutput);
    connect(m_process, &QProcess::finished, this, [this] {
        m_watch.stop();
        readOutput();
        m_process->readAllStandardError();
        finish();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        m_watch.stop();
        m_result.failure = QStringLiteral("Non trovo latexmk: serve una distribuzione TeX (MacTeX, TeX Live o MiKTeX).");
        emit finished(m_result);
    });
}

// Un processo di cui Qt non vede la fine si lascia andare (distruggerlo vorrebbe dire aspettarlo) e se ne prepara un altro.
void Compiler::abandon()
{
    m_watch.stop();
    QProcess *old = m_process;
    old->disconnect(this);
    old->setParent(nullptr);
    tools::reap(old->processId());
    makeProcess();
}

QString Compiler::pdfOf(const Project &project, const QString &lesson)
{
    return lesson.isEmpty() ? project.path(QStringLiteral("%1/main.pdf").arg(OUT))
                            : project.path(QStringLiteral("%1/%2.pdf").arg(LESSONS, stemOf(lesson)));
}

QString Compiler::base() const
{
    return Compiler::pdfOf(m_project, m_result.lesson).chopped(4);
}

QString Compiler::reducedMain(const Project &project, const QString &lesson, QString *error)
{
    const QString main = files::read(project.path(Project::MAIN));
    const QStringList inputs = Project::inputsOf(main);
    qsizetype at = inputs.indexOf(lesson);
    // una lezione nuova che l'agente sta scrivendo non è ancora nel documento: si compila come se fosse in fondo
    const bool fresh = at < 0 && lesson.startsWith("src/") && lesson.endsWith(".tex") && QFileInfo(project.path(lesson)).isFile();
    if (at < 0 && !fresh) {
        if (error)
            *error = QStringLiteral("«%1» non è nel documento: manca il suo \\input in main.tex.").arg(lesson);
        return {};
    }
    if (fresh)
        at = inputs.size();
    // le sezioni delle lezioni prima: la lezione da sola ha gli stessi numeri che ha nel documento
    int sections = 0;
    for (qsizetype i = 0; i < at; ++i)
        sections += sectionsIn(files::read(project.path(inputs[i])));

    static const RE clearpage(R"(^\s*\\clearpage\s*$)");
    QStringList out;
    bool body = false, dropped = false;                // dropped: la riga prima era un \input tolto
    for (const QString &line : main.split('\n')) {
        const QStringView code = uncommented(line);
        body = body || code.contains(QLatin1String("\\begin{document}"));
        const QString name = body ? Project::inputIn(line) : QString();
        if (!name.isEmpty()) {
            dropped = name != lesson;
            if (!dropped)
                out << QStringLiteral("\\setcounter{section}{%1}").arg(sections) << line;
            continue;
        }
        if (dropped && clearpage.matchView(code).hasMatch())
            continue;                                   // il \clearpage che seguiva un \input tolto
        dropped = dropped && code.trimmed().isEmpty();
        if (fresh && body && code.contains(QLatin1String("\\end{document}")))
            out << QStringLiteral("\\setcounter{section}{%1}").arg(sections) << QStringLiteral("\\input{%1}").arg(lesson);
        out << line;
    }
    return out.join('\n');
}

void Compiler::compileDocument() { start({}); }
void Compiler::compileLesson(const QString &file) { start(file); }

void Compiler::start(const QString &lesson)
{
    if (isRunning() || !m_project.isValid())
        return;
    m_result = BuildResult();
    m_result.lesson = lesson;
    m_result.pdf = pdfOf(m_project, lesson);
    m_retried = false;
    m_timer.start();
    m_logBefore = stamp(base() + ".log");
    askPackages(m_project, lesson);
    if (!lesson.isEmpty()) {
        QString error;
        const QString main = reducedMain(m_project, lesson, &error);
        if (!error.isEmpty()) {
            m_result.failure = error;
            emit finished(m_result);
            return;
        }
        files::write(base() + ".main.tex", main);
    }
    m_expectedPages = texlog::pages(files::read(base() + ".log"));   // quante pagine aveva l'ultima volta
    launch();                                          // prima il processo: chi sente «started» deve già vederlo al lavoro
    emit started(lesson);
    emit progress(0, QString());
}

void Compiler::launch()
{
    m_process->setProcessEnvironment(environment());
    m_process->setWorkingDirectory(m_project.root());
    m_output.clear();
    m_scanned = 0;
    m_pass = m_pages = m_lastPage = 0;
    m_goneTicks = 0;
    tools::start(*m_process, "latexmk", arguments(m_result.lesson));
    m_watch.start();
}

void Compiler::readOutput()
{
    m_output += m_process->readAllStandardOutput();
    // latexmk dice «Run number N of rule 'pdflatex'» a ogni passata; pdflatex scrive [n] a ogni pagina uscita
    static const RE run(R"(Run number (\d+) of rule '(?:pdf)?latex)"), page(R"(\[(\d+)(?=[\]{<\s]))");
    const qsizetype end = m_output.size() - 8;         // non la coda: un segno può essere a metà
    if (end <= m_scanned)
        return;
    const QString chunk = QString::fromLatin1(m_output.mid(m_scanned, end - m_scanned));
    m_scanned = end;
    const int pagesBefore = m_pages, passBefore = m_pass;
    qsizetype from = 0;
    for (auto it = run.globalMatch(chunk); it.hasNext();) {   // una passata nuova: le pagine si contano da capo
        const auto m = it.next();
        m_pass = m.captured(1).toInt();
        m_pages = m_lastPage = 0;
        from = m.capturedEnd();
    }
    for (auto it = page.globalMatch(chunk.mid(from)); it.hasNext();) {
        const int n = it.next().captured(1).toInt();
        if (n == m_lastPage + 1 || (n == 1 && m_lastPage > 0)) {   // i numeri ripartono se cambia la numerazione
            m_lastPage = n;
            ++m_pages;
        }
    }
    if (m_pages == pagesBefore && m_pass == passBefore)
        return;
    const int expectedPasses = m_result.lesson.isEmpty() ? 2 : 1;
    const int passes = qMax(expectedPasses, m_pass), pass = qMax(1, m_pass);
    const double within = m_expectedPages > 0 ? qMin(0.98, m_pages / double(m_expectedPages)) : 0;
    emit progress(qMin(0.99, (pass - 1 + within) / passes),
                  passes > 1 ? QStringLiteral("passata %1, pagina %2").arg(pass).arg(m_pages)
                             : QStringLiteral("pagina %1").arg(m_pages));
}

void Compiler::stop()
{
    if (!isRunning())
        return;
    m_process->disconnect(this);                       // la fine la diciamo noi, una volta sola
    tools::stopGroup(m_process->processId());          // latexmk e i suoi figli, o pdflatex resta a scrivere in build/
    if (m_process->waitForFinished(3000)) {
        m_process->deleteLater();
        makeProcess();
    } else {
        abandon();
    }
    m_watch.stop();
    dropAux();                                         // interrotta a metà: il suo .aux può essere troncato
    m_result.stopped = true;
    m_result.ms = m_timer.elapsed();
    emit finished(m_result);
}

void Compiler::dropAux() const { tx::dropAux(base()); }

QString Compiler::said(int errors, int rows)
{
    QStringList out;
    if (errors)
        out << (errors == 1 ? QStringLiteral("1 errore") : QStringLiteral("%1 errori").arg(errors));
    if (rows)
        out << (rows == 1 ? QStringLiteral("1 riga fuori misura") : QStringLiteral("%1 righe fuori misura").arg(rows));
    return out.isEmpty() ? QStringLiteral("pulita") : out.join(QStringLiteral(" · "));
}

void Compiler::finish()
{
    // gli avvisi dal log dell'ultima passata (sullo schermo latexmk le mette tutte in fila)
    const QString log = texlog::read(base() + ".log");
    if (!m_retried && texlog::brokenAux(log)) {        // un .aux troncato: lo si butta e si ricompila, una volta
        m_retried = true;
        dropAux();
        launch();
        return;
    }
    m_result.issues = texlog::parse(log.isEmpty() ? QString::fromUtf8(m_output) : log);
    if (log.isEmpty() && !QFileInfo::exists(m_result.pdf))
        m_result.failure = QStringLiteral("La compilazione non è partita.");
    else if (m_process->exitStatus() == QProcess::NormalExit && m_process->exitCode() != 0 && unwritable(base() + ".log", m_logBefore))
        m_result.failure = QString::fromUtf8(UNWRITTEN);   // il log è quello di prima: dirlo pulito sarebbe falso
    m_result.ms = m_timer.elapsed();
    emit finished(m_result);
}

}

namespace tx {

QStringList Compiler::arguments(const QString &lesson)
{
    // latexmk legge il .latexmkrc del progetto (le regole dell'utente); queste opzioni fissano ciò che serve per
    // leggere il log e trovare il risultato. -cd-: si compila dalla radice, qualunque cosa dica il .latexmkrc.
    QStringList args{"-pdf", "-cd-", "-interaction=nonstopmode", "-file-line-error", "-synctex=1"};
    if (lesson.isEmpty())
        return args << "-jobname=main" << QStringLiteral("-outdir=%1").arg(OUT) << Project::MAIN;
    // una lezione da sola: una passata (i rimandi alle altre lezioni restano ??)
    const QString stem = stemOf(lesson);
    return args << "-jobname=" + stem << QStringLiteral("-outdir=%1").arg(LESSONS) << "-e" << "$max_repeat=1"
                << QStringLiteral("%1/%2.main.tex").arg(LESSONS, stem);
}

QProcessEnvironment Compiler::environment()
{
    QProcessEnvironment env = tools::environment();
    env.insert("max_print_line", "100000");
    env.insert("error_line", "254");
    env.insert("half_error_line", "238");
    return env;
}


namespace {
// La via veloce, per le compilazioni di misura di una lezione (impaginazione, correzioni, l'agente che compila): pdflatex
// direttamente, una passata come latexmk con $max_repeat=1, con il preambolo già compilato in un formato se è identico
// (formatIn: da 1,1 a 0,4 s) e i disegni già composti (drawings.tex: in un argomento con 17 circuiti, da 4,2 a 1,4 s). Vale se il
// progetto ha ancora il .latexmkrc di Texfix (un altro motore, delle regole dell'utente: si resta su latexmk), e si può
// spegnere con TEXFIX_COMPILA=latexmk per confrontare.
bool fastWay(const Project &project)
{
    if (qEnvironmentVariable("TEXFIX_COMPILA") == "latexmk")
        return false;
    const QString rc = tx::files::read(project.path(".latexmkrc"));
    return rc.isEmpty() || rc == tx::Project::defaultLatexmkrc();
}

QString preambleOf(const QString &main)
{
    const qsizetype at = main.indexOf(QLatin1String("\\begin{document}"));
    return at < 0 ? QString() : main.left(at);
}

// Il formato del preambolo: il preambolo compilato una volta (mylatexformat), con ciò che serve perché una compilazione
// che lo usa sia identica a una senza. Il \clearpage che la classe fa nel preambolo (\onecolumn) lascia uno stato che il
// formato non porta con sé: due nodi in cima alla prima pagina (\write-{} e il colore), \outputpenalty, \deadcycles e la
// scatola \@holdpg vuota. Si leggono dal log mentre il formato si crea e si rifanno dopo \endofdump (`replay`). Poi un
// controllo: lo stato all'inizio del documento (i registri numerati, le scatole, gli \if del kernel e della classe, la
// pagina in costruzione) dev'essere lo stesso nei due modi, se no il formato non si usa (`exact`). Provato su labss il
// 2/12/2026: 18 argomenti impaginati con le stesse mosse.
struct Format {
    QString rel;                                       // relativo alla radice, senza «.fmt»; vuoto: niente formato
    QString replay;                                    // le righe da mettere dopo \endofdump
    bool exact = false;                                // una compilazione con il formato è identica a una senza
};

// Le righe che scrivono nel log lo stato all'inizio del documento, per il controllo
QString stateProbe(const Project &project, const QString &preamble)
{
    QStringList ifs;
    static const QRegularExpression newif(R"(\\newif\s*\\if([a-zA-Z@]+))"), cls(R"(\\documentclass\s*(?:\[[^\]]*\])?\s*\{([^}]+)\})");
    QString sources = tx::files::read(tools::run("kpsewhich", {"latex.ltx"}, project.root()).text.trimmed());
    if (const auto m = cls.match(preamble); m.hasMatch())
        sources += tx::files::read(tools::run("kpsewhich", {m.captured(1).trimmed() + ".cls"}, project.root()).text.trimmed());
    for (auto it = newif.globalMatch(sources); it.hasNext();)
        if (const QString name = it.next().captured(1); !ifs.contains(name))
            ifs << name;
    QString out = QStringLiteral("\\makeatletter\\def\\texfix@d#1{\\immediate\\write-1{TEXFIXSTATO #1}}%\n");
    for (int i = 0; i < 1000; ++i)
        out += QStringLiteral("\\texfix@d{c%1=\\the\\count%1 d%1=\\the\\dimen%1}%\n").arg(i);
    for (int i = 0; i < 500; ++i)
        out += QStringLiteral("\\texfix@d{s%1=\\the\\skip%1 b%1=\\ifvoid%1 v\\else\\the\\wd%1/\\the\\ht%1/\\the\\dp%1\\fi}%\n").arg(i);
    for (const QString &name : std::as_const(ifs))
        out += QStringLiteral("\\texfix@d{if %1=\\expandafter\\meaning\\csname if%1\\endcsname}%\n").arg(name);
    out += "\\texfix@d{op=\\the\\outputpenalty dc=\\the\\deadcycles pd=\\the\\prevdepth pg=\\the\\pagegoal pt=\\the\\pagetotal}%\n"
           "\\showboxdepth=10000 \\showboxbreadth=10000 \\showlists\\makeatother\n";
    return out;
}

Format formatIn(const Project &project, const QString &preamble)
{
    static QMutex lock;
    static QHash<QString, Format> known;
    QString key = preamble;
    for (const QFileInfo &f : QDir(project.root()).entryInfoList({"*.sty", "*.cls", "*.cfg", "*.def"}, QDir::Files, QDir::Name))
        key += '\n' + f.fileName() + '\n' + tx::files::read(f.absoluteFilePath());
    key += "\nformato 2";                              // cambiato il modo di farlo, i formati di prima non valgono
    const QString name = "texfix-" + tx::files::footprint(key.toUtf8());
    const QString rel = QStringLiteral("build/formato/") + name;
    const QString memo = project.root() + '\n' + name;   // per progetto: un altro con lo stesso preambolo ha il suo file
    const QMutexLocker locked(&lock);
    if (known.contains(memo) && (known.value(memo).rel.isEmpty() || QFileInfo::exists(project.path(rel + ".fmt"))))
        return known.value(memo);
    Format result;
    const QString saved = tx::files::read(project.path(rel + ".ripristino"));   // fatto da un'altra apertura del programma
    if (QFileInfo::exists(project.path(rel + ".fmt")) && !saved.isEmpty()) {
        result = {rel, saved.section('\n', 1), saved.startsWith("esatto")};
        known.insert(memo, result);
        return result;
    }
    known.insert(memo, result);                        // se qualcosa va storto: niente formato, e non si ritenta
    if (tools::run("kpsewhich", {"mylatexformat.ltx"}, project.root()).text.trimmed().isEmpty())
        return result;
    QDir().mkpath(project.path("build/formato"));
    // pochi formati: quelli dei preamboli usati da poco (le lezioni, le rese delle figure con un pacchetto in più)
    const QStringList kept = QDir(project.path("build/formato")).entryList({"texfix-*.fmt"}, QDir::Files, QDir::Time);
    for (qsizetype k = 3; k < kept.size(); ++k)
        for (const QString &ext : {".fmt", ".log", ".tex", ".ripristino"})
            QFile::remove(project.path("build/formato/" + kept[k].chopped(4) + ext));
    // senza caratteri precaricati (cambierebbero \ex@ e simili di amsmath), con lo stato scritto nel log prima di salvare
    tx::files::write(project.path(rel + ".tex"), preamble + "\\makeatletter\\let\\MYLATEX@fontpreloading\\relax\\makeatother\n"
                     "\\showthe\\outputpenalty\n\\showthe\\deadcycles\n\\showthe\\prevdepth\n\\showboxdepth=10000 \\showboxbreadth=10000 \\showlists\n\\endofdump\n");
    tools::run("pdftex", {"-ini", "-interaction=nonstopmode", "-jobname=" + name, "-output-directory=build/formato", "&pdflatex",
                          "mylatexformat.ltx", rel + ".tex"}, project.root(), 120000);
    if (!QFileInfo::exists(project.path(rel + ".fmt")))
        return result;
    result.rel = rel;
    // lo stato da rifare: i tre valori e i nodi della pagina in costruzione (solo quelli che si sanno riscrivere)
    const QString log = tx::files::read(project.path(rel + ".log"));
    static const QRegularExpression shown(R"(^> (-?[0-9.]+(?:pt)?)\.$)", QRegularExpression::MultilineOption);
    QStringList values;
    for (auto it = shown.globalMatch(log); it.hasNext() && values.size() < 3;)
        values << it.next().captured(1);
    QStringList replay{"\\makeatletter\\global\\setbox\\@holdpg\\box\\voidb@x\\makeatother"};
    bool known_nodes = values.size() == 3;
    const qsizetype list = log.indexOf("### vertical mode entered at line 0");
    if (list >= 0) {
        for (const QString &line : log.mid(list).split('\n').mid(1)) {
            if (line.startsWith("prevdepth") || line.startsWith("! ") || line.startsWith("### vertical mode"))
                break;
            if (line.trimmed().isEmpty() || line.startsWith("### ") || line.startsWith("total height") || line.startsWith(" goal height"))
                continue;
            static const QRegularExpression write(R"(^\\write(-?\d*)\{\}$)"), color(R"(^\\pdfcolorstack (\d+) (push|set) \{([^}]*)\}$)"),
                pop(R"(^\\pdfcolorstack (\d+) pop$)");
            if (const auto m = write.match(line); m.hasMatch())
                replay << QStringLiteral("\\write%1{}").arg(m.captured(1) == "-" ? QStringLiteral("-1") : m.captured(1));
            else if (const auto c = color.match(line); c.hasMatch())
                replay << QStringLiteral("\\pdfcolorstack%1 %2{%3}").arg(c.captured(1), c.captured(2), c.captured(3));
            else if (const auto q = pop.match(line); q.hasMatch())
                replay << QStringLiteral("\\pdfcolorstack%1 pop").arg(q.captured(1));
            else
                known_nodes = false;               // un nodo che non si sa rifare: niente formato per le lezioni
        }
    }
    if (known_nodes)
        replay << QStringLiteral("\\outputpenalty=%1 \\deadcycles=%2 \\prevdepth=%3\\relax").arg(values[0], values[1], values[2]);
    result.replay = replay.join("\n");
    // il controllo: lo stesso stato all'inizio del documento, con e senza formato
    if (known_nodes) {
        const QString dir = QStringLiteral("build/formato/prova");
        QDir().mkpath(project.path(dir));
        tx::files::write(project.path(dir + "/stato.tex"), stateProbe(project, preamble));
        const QString body = QStringLiteral("\\begin{document}\\input{%1/stato.tex}\\end{document}\n").arg(dir);
        tx::files::write(project.path(dir + "/senza.tex"), preamble + body);
        tx::files::write(project.path(dir + "/con.tex"), preamble + "\\endofdump\n" + result.replay + '\n' + body);
        QProcessEnvironment env = Compiler::environment();
        env.insert("TEXFORMATS", QFileInfo(project.path(rel)).absolutePath() + QDir::listSeparator() + env.value("TEXFORMATS"));
        auto run = [&](const QString &job, const QStringList &extra) {
            QProcess p;
            p.setProcessEnvironment(env);
            p.setWorkingDirectory(project.root());
            tools::start(p, "pdflatex", extra + QStringList{"-interaction=nonstopmode", "-output-directory=" + dir, dir + '/' + job + ".tex"});
            p.waitForFinished(120000);
            QStringList lines;
            const QString text = tx::files::read(project.path(dir + '/' + job + ".log"));
            for (const QString &line : text.split('\n'))
                if (line.startsWith("TEXFIXSTATO "))
                    lines << line;
            const qsizetype at = text.indexOf("### vertical mode entered at line 0"), end = at < 0 ? -1 : text.indexOf("prevdepth", at);
            lines << (at < 0 || end < 0 ? QString() : text.mid(at, end - at));
            return lines;
        };
        const QStringList without = run("senza", {}), with = run("con", {"-fmt=" + name});
        result.exact = without.size() > 1000 && without == with;
    }
    tx::files::write(project.path(rel + ".ripristino"), (result.exact ? "esatto\n" : "diverso\n") + result.replay);
    known.insert(memo, result);
    return result;
}

// I disegni della lezione: le righe da mettere dopo \begin{document} perché si riusino quelli già composti, e il giro
// che li compone quando mancano. `run` compila (programma, argomenti), con «Ferma».
struct Drawings {
    QString use;                                       // le righe per il documento ridotto; vuote: niente da riusare
};
bool hasDrawings(const QString &text)
{
    return text.contains(QLatin1String("\\begin{tikzpicture}")) || text.contains(QLatin1String("\\begin{circuitikz}"));
}
// i disegni scritti nella lezione: il loro codice, riga per riga, e quali righe sono loro (contate da 1)
struct Pictures {
    QString code;
    QSet<int> lines;
};
Pictures picturesOf(const QString &text)
{
    const QStringList lines = text.split('\n');
    const QList<int> depth = snippets::drawingDepths(lines);
    Pictures result;
    for (int i = 0; i < lines.size(); ++i)
        if (depth[i] > 0 || depth[i + 1] > 0) {
            result.code += lines[i] + '\n';
            result.lines.insert(i + 1);
        }
    return result;
}
QString drawingsSupport(const Project &project)
{
    const QString rel = QStringLiteral("build/disegni/texfix-disegni.tex");
    const QString text = tx::files::read(QStringLiteral(":/drawings.tex"));
    if (tx::files::read(project.path(rel)) != text)
        tx::files::write(project.path(rel), text);
    return rel;
}
}

QString Compiler::formatFor(const Project &project, const QString &preamble)
{
    return fastWay(project) ? formatIn(project, preamble).rel : QString();
}

std::pair<int, int> Compiler::counts() { return {g_asked.load(), g_made.load()}; }

BuildResult Compiler::compileSync(const Project &project, const QString &lesson, JobControl *control)
{
    ++g_asked;
    BuildResult result;
    // per chi guarda il lavoro: un passo, se non è già dentro uno che la copre (una prova che si misura)
    std::optional<Step> step;
    if (control && !Step::covered())
        step.emplace(control, lesson.isEmpty() ? QStringLiteral("Compilo il documento") : QStringLiteral("Compilo %1").arg(lesson));
    result.lesson = lesson;
    result.pdf = pdfOf(project, lesson);
    const QString base = result.pdf.chopped(4);
    askPackages(project, lesson);
    const bool fast = !lesson.isEmpty() && fastWay(project);
    QString main;
    QString format;                                    // il preambolo già compilato, se c'è e se è identico
    if (!lesson.isEmpty()) {
        QString error;
        main = reducedMain(project, lesson, &error);
        if (!error.isEmpty()) {
            result.failure = error;
            if (step)
                step->done(error, false);
            return result;
        }
        // il preambolo già compilato, solo se il controllo l'ha trovato identico a una compilazione senza: le misure devono
        // essere quelle del documento vero
        if (fast && qEnvironmentVariable("TEXFIX_FORMATO") != "no") {
            const Format f = formatIn(project, preambleOf(main));
            if (f.exact) {
                format = f.rel;
                main.replace(QLatin1String("\\begin{document}"), "\\endofdump\n" + f.replay + "\n\\begin{document}");
            }
        }
    }
    QElapsedTimer timer;
    timer.start();
    // una compilazione, con «Ferma» e il tempo massimo: l'uscita, o -1 se non parte
    bool interrupted = false;
    auto launch = [&](const QString &program, const QStringList &args, const QString &logBase, qint64 limit = 10 * 60 * 1000) {
        QElapsedTimer running;
        running.start();
        QProcess process;
        tools::ownGroup(process);
        QProcessEnvironment env = environment();
        if (!format.isEmpty())                         // il formato per nome, cercato anche lì (con un percorso in -fmt,
            env.insert("TEXFORMATS", QFileInfo(project.path(format)).absolutePath() + QDir::listSeparator() + env.value("TEXFORMATS"));
        process.setProcessEnvironment(env);            // -recorder non sa dove scrivere il suo .fls)
        process.setWorkingDirectory(project.root());
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        tools::start(process, program, args);
        if (!process.waitForStarted(10000))
            return -1;
        if (control)
            control->track(process.processId());
        while (!process.waitForFinished(200)) {
            if ((control && control->stopped()) || running.elapsed() > limit) {
                tools::stopGroup(process.processId());
                process.waitForFinished(2000);
                tx::dropAux(logBase);                  // interrotta a metà: il suo .aux può essere troncato
                interrupted = true;
                break;
            }
        }
        const int exit = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : 0;
        if (control) {
            control->untrack(process.processId());
            control->check();
        }
        return exit;
    };
    const QString stem = QFileInfo(base).fileName();
    auto pdflatex = [&](const QString &job, const QString &dir, const QString &file, bool sync) {
        QStringList args;
        if (!format.isEmpty())
            args << "-fmt=" + QFileInfo(format).fileName();
        args << "-interaction=nonstopmode" << "-file-line-error" << "-recorder" << QStringLiteral("-synctex=%1").arg(sync ? 1 : 0)
             << "-jobname=" + job << "-output-directory=" + dir << file;
        return args;
    };
    // i disegni già composti: se mancano (o il preambolo è cambiato) un giro li compone, una volta per lezione
    if (fast && hasDrawings(files::read(project.path(lesson))) && qEnvironmentVariable("TEXFIX_DISEGNI") != "no") {   // per confrontare: senza
        const QString support = drawingsSupport(project);
        const QString dir = QStringLiteral("build/disegni"), cache = dir + '/' + stem + ".pdf", map = dir + '/' + stem + ".map.tex";
        const QString mapText = files::read(project.path(map));
        // il preambolo e gli stili del progetto: cambiati, i disegni si ricompongono
        QString preambleText = preambleOf(main);
        for (const QFileInfo &f : QDir(project.root()).entryInfoList({"*.sty", "*.cls"}, QDir::Files, QDir::Name))
            preambleText += '\n' + files::read(f.absoluteFilePath());
        const QString preambleKey = files::footprint(preambleText.toUtf8());
        // si rifà se manca, se è di un altro preambolo, o se la compilazione di prima ha trovato disegni nuovi (due volte
        // di fila gli stessi: un disegno che cambia a ogni prova non vale un giro)
        const QString missingNow = files::read(project.path(dir + '/' + stem + ".mancanti"));
        const bool stale = !mapText.startsWith("% " + preambleKey) || (!missingNow.isEmpty() && missingNow == files::read(project.path(dir + '/' + stem + ".mancanti-prima")));
        // un giro che non è riuscito si ricorda per i disegni e il preambolo, non per tutta la lezione: le correzioni del
        // testo, una mossa dopo l'altra, non lo rifanno
        const Pictures pictures = picturesOf(files::read(project.path(lesson)));
        const QString failedKey = files::footprint((preambleKey + '\n' + pictures.code).toUtf8());
        if (stale && files::read(project.path(dir + '/' + stem + ".non-composti")) != failedKey) {
            const QString gen = dir + '/' + stem + "-gen";
            QString genMain = main;
            genMain.replace(QLatin1String("\\begin{document}"), QStringLiteral("\\begin{document}\n\\input{%1}\\texfixdrawings{gen}{}").arg(support));
            files::write(project.path(gen + ".tex"), genMain);
            QFile::remove(project.path(gen + ".pdf"));
            // al più tre minuti: è una compilazione della lezione, e un disegno che non finisce non deve fermare la
            // compilazione vera (si compone tutta, come senza)
            const int exit = launch("pdflatex", pdflatex(stem + "-gen", dir, gen + ".tex", false), project.path(gen), 3 * 60 * 1000);
            const bool timedOut = interrupted;
            interrupted = false;
            const QString log = files::read(project.path(gen + ".log"));
            // riuscito: nessun errore dentro un disegno o fuori dalla lezione. Gli errori del testo della lezione (quelli che
            // un lavoro sta sistemando) non contano, ma i disegni si ricompongono una volta quando la lezione non ne ha più
            const QList<Issue> issues = texlog::parse(log);
            bool textErrors = false, pictureErrors = false;
            for (const Issue &i : issues) {
                if (i.kind != Issue::Error)
                    continue;
                (i.file == lesson && i.line > 0 && !pictures.lines.contains(i.line) ? textErrors : pictureErrors) = true;
            }
            const bool clean = exit >= 0 && !timedOut && !pictureErrors && QFileInfo::exists(project.path(gen + ".pdf"));
            QStringList lines{"% " + preambleKey + (textErrors ? QStringLiteral(" provvisorio") : QString())};
            // per impronta del codice: un disegno si riconosce ovunque sia (il numero d'ordine nel log è per chi legge)
            static const QRegularExpression made(R"(^TEXFIX disegno (\d+) ([0-9A-F]{32}) (\d+) (\S+) (\S+) (\S+)\s*$)", QRegularExpression::MultilineOption);
            for (auto it = made.globalMatch(log); it.hasNext();) {
                const auto m = it.next();
                lines << QStringLiteral("\\expandafter\\def\\csname texfix@m%1\\endcsname{{%2}{%3}{%4}{%5}}").arg(m.captured(2), m.captured(3), m.captured(4), m.captured(5), m.captured(6));
            }
            if (clean)
                QFile::remove(project.path(cache));
            if (clean && QFile::rename(project.path(gen + ".pdf"), project.path(cache))) {
                files::write(project.path(map), lines.join('\n') + '\n');
                QFile::remove(project.path(dir + '/' + stem + ".mancanti"));
                QFile::remove(project.path(dir + '/' + stem + ".mancanti-prima"));
            } else {                                   // un disegno con errori non si tiene: la lezione si compone tutta
                QFile::remove(project.path(map));
                files::write(project.path(dir + '/' + stem + ".non-composti"), failedKey);
            }
        }
        if (QFileInfo::exists(project.path(map)) && QFileInfo::exists(project.path(cache)))
            main.replace(QLatin1String("\\begin{document}"), QStringLiteral("\\begin{document}\n\\input{%1}\\makeatletter\\input{%2}\\makeatother\\texfixdrawings{use}{%3}")
                                                               .arg(support, map, cache));
    }
    if (!lesson.isEmpty() && files::read(base + ".main.tex") != main)   // riscritto uguale cambierebbe la data, e la memoria non varrebbe
        files::write(base + ".main.tex", main);
    if (unchanged(result.pdf)) {
        const QMutexLocker lock(&memoLock);
        return memos().value(result.pdf).result;
    }
    ++g_made;
    const QDateTime logBefore = stamp(base + ".log");
    int exitCode = 0;
    const QHash<QString, QByteArray> auxBefore = auxiliaries(base);
    // due volte al più: un .aux troncato (una compilazione interrotta a metà) si butta e si ricompila, una volta
    for (int attempt = 0; attempt < 2; ++attempt) {
        exitCode = fast ? launch("pdflatex", pdflatex(stem, QString::fromLatin1(LESSONS), QStringLiteral("%1/%2.main.tex").arg(LESSONS, stem), true), base)
                        : launch("latexmk", arguments(lesson), base);
        if (exitCode < 0) {
            result.failure = QStringLiteral("Non trovo latexmk: serve una distribuzione TeX (MacTeX, TeX Live o MiKTeX).");
            if (step)
                step->done(result.failure, false);
            return result;
        }
        if (interrupted || attempt > 0 || !texlog::brokenAux(files::read(base + ".log")))
            break;
        tx::dropAux(base);
    }
    // i disegni che mancavano (nuovi o cambiati): la volta dopo, se sono gli stessi, un giro li compone
    if (fast && !lesson.isEmpty()) {
        static const QRegularExpression missing(R"(^TEXFIX disegno mancante ([0-9A-F]{32}))", QRegularExpression::MultilineOption);
        QStringList found;
        for (auto it = missing.globalMatch(files::read(base + ".log")); it.hasNext();)
            found << it.next().captured(1);
        const QString dir = project.path("build/disegni/" + stem);
        const QString was = files::read(dir + ".mancanti");
        if (!was.isEmpty())
            files::write(dir + ".mancanti-prima", was);
        if (found.isEmpty())
            QFile::remove(dir + ".mancanti");
        else
            files::write(dir + ".mancanti", found.join('\n'));
    }
    result.issues = texlog::parse(texlog::read(base + ".log"));
    // disegni composti accanto a errori del testo: ora che la lezione non ne ha, la volta dopo un giro li ricompone
    if (fast && !result.hasErrors() && !interrupted) {
        const QString map = project.path("build/disegni/" + stem + ".map.tex");
        if (files::read(map).section('\n', 0, 0).endsWith(QLatin1String(" provvisorio")))
            QFile::remove(map);
    }
    if (exitCode != 0 && unwritable(base + ".log", logBefore))
        result.failure = QString::fromUtf8(UNWRITTEN);
    result.ms = timer.elapsed();
    {
        const QMutexLocker lock(&memoLock);
        // non si ricorda: una compilazione fallita o fermata, una con errori (un file che mancava e arriva non è nel .fls),
        // una dopo la quale latexmk rifarebbe una passata
        if (result.failure.isEmpty() && !interrupted && !result.hasErrors() && !rewritten(project.root(), base + ".fls", auxBefore))
            memos().insert(result.pdf, Memo{inputsOf(project.root(), base + ".fls"),
                                             QString::number(QFileInfo(result.pdf).lastModified().toMSecsSinceEpoch()), result});
        else
            memos().remove(result.pdf);
    }
    if (step)
        step->done(summary(result), !result.hasErrors());
    return result;
}

}
