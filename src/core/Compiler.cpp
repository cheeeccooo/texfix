#include "core/Compiler.h"

#include "core/Files.h"
#include "core/Job.h"
#include "core/Settings.h"
#include "core/Tools.h"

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
    const QString log = files::read(base() + ".log");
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

BuildResult Compiler::compileSync(const Project &project, const QString &lesson, JobControl *control)
{
    BuildResult result;
    // per chi guarda il lavoro: un passo, se non è già dentro uno che la copre (una prova che si misura)
    std::optional<Step> step;
    if (control && !Step::covered())
        step.emplace(control, lesson.isEmpty() ? QStringLiteral("Compilo il documento") : QStringLiteral("Compilo %1").arg(lesson));
    result.lesson = lesson;
    result.pdf = pdfOf(project, lesson);
    const QString base = result.pdf.chopped(4);
    askPackages(project, lesson);
    if (!lesson.isEmpty()) {
        QString error;
        const QString main = reducedMain(project, lesson, &error);
        if (!error.isEmpty()) {
            result.failure = error;
            if (step)
                step->done(error, false);
            return result;
        }
        if (files::read(base + ".main.tex") != main)   // riscritto uguale cambierebbe la data, e la memoria non varrebbe
            files::write(base + ".main.tex", main);
    }
    if (unchanged(result.pdf)) {
        const QMutexLocker lock(&memoLock);
        return memos().value(result.pdf).result;
    }
    QElapsedTimer timer;
    timer.start();
    const QDateTime logBefore = stamp(base + ".log");
    int exitCode = 0;
    bool interrupted = false;
    const QHash<QString, QByteArray> auxBefore = auxiliaries(base);
    // due volte al più: un .aux troncato (una compilazione interrotta a metà) si butta e si ricompila, una volta
    for (int attempt = 0; attempt < 2; ++attempt) {
        QProcess process;
        tools::ownGroup(process);
        process.setProcessEnvironment(environment());
        process.setWorkingDirectory(project.root());
        process.setStandardOutputFile(QProcess::nullDevice());
        process.setStandardErrorFile(QProcess::nullDevice());
        tools::start(process, "latexmk", arguments(lesson));
        if (!process.waitForStarted(10000)) {
            result.failure = QStringLiteral("Non trovo latexmk: serve una distribuzione TeX (MacTeX, TeX Live o MiKTeX).");
            if (step)
                step->done(result.failure, false);
            return result;
        }
        if (control)
            control->track(process.processId());
        while (!process.waitForFinished(200)) {
            if ((control && control->stopped()) || timer.elapsed() > 10 * 60 * 1000) {
                tools::stopGroup(process.processId());
                process.waitForFinished(2000);
                tx::dropAux(base);                     // interrotta a metà: il suo .aux può essere troncato
                interrupted = true;
                break;
            }
        }
        exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : 0;
        if (control) {
            control->untrack(process.processId());
            control->check();
        }
        if (attempt > 0 || !texlog::brokenAux(files::read(base + ".log")))
            break;
        tx::dropAux(base);
    }
    result.issues = texlog::parse(files::read(base + ".log"));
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
