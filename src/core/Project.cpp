#include "core/Project.h"
#include "core/Git.h"

#include "core/Files.h"
#include "core/Pages.h"
#include "core/Tools.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>

namespace tx {

namespace {

// Senza stile un progetto è un classico documento matematico: article e amsthm, nessun colore.
const char *const MAIN_TEMPLATE = R"(\documentclass[11pt,a4paper]{article}
\usepackage[T1]{fontenc}
\usepackage[italian]{babel}
\usepackage{texfix}

\title{@TITOLO@}
\author{}
\date{}

\begin{document}

\maketitle
\tableofcontents
\clearpage

\end{document}
)";

const char *const PACKAGE_HEAD = R"(% Ciò che Texfix aggiunge al documento, e lo stile del progetto. Lo scrive il programma, per intero: le modifiche
% fatte qui si perdono.
\NeedsTeXFormat{LaTeX2e}
\ProvidesPackage{texfix}[2026/11/14 Texfix]
)";


const char *const PACKAGE_TAIL = R"(
% Impaginazione: un paragrafo non lascia una riga sola in fondo o in cima alla pagina, né prima di una formula
\clubpenalty=10000 \widowpenalty=10000 \displaywidowpenalty=10000 \brokenpenalty=10000
% (dove sta il testo nella pagina, scritto nel log: serve a misurare i vuoti)
\AtBeginDocument{\typeout{TEXFIX pagina: alto \the\dimexpr 1in+\voffset+\topmargin+\headheight+\headsep\relax, testo \the\textheight, colonna \the\columnwidth}}

% Le righe fuori misura: ogni sforamento oltre mezzo punto è segnalato nel log
\hfuzz=0.5pt

% Aggiunte e correzioni dichiarate da chi ha scritto gli appunti: testo più chiaro, con una sigla davanti
\newcommand\texfix@mark[1]{{\fboxsep=1.5pt\fboxrule=0.4pt\fcolorbox{black!45}{white}{\tiny\bfseries\color{black!60}#1}}\hspace{0.45em}\ignorespaces}
\@ifundefined{addedtext}{\newenvironment{addedtext}{\par\begingroup\color{black!62}\noindent\texfix@mark{+}}{\par\endgroup}}{}
\@ifundefined{correction}{\newenvironment{correction}{\par\begingroup\color{black!62}\noindent\texfix@mark{CORREZIONE}}{\par\endgroup}}{}

% Il segnaposto di una figura ancora da inserire: \imgslot[larghezza]{nome}{altezza su larghezza}{descrizione}
\providecommand{\imgslot}[4][0.8\linewidth]{\fbox{\parbox[c][#3\dimexpr#1\relax][c]{\dimexpr#1-2\fboxsep-2\fboxrule\relax}{%
  \centering\small Figura da inserire: #4}}}

% \lezione{N}{data}: dove comincia, dentro un argomento, il materiale di una lezione; si stampa solo la data, se c'è
\providecommand{\lezione}[2]{\if\relax\detokenize{#2}\relax\else\par\noindent\textit{%
  #2}\par\nobreak\fi}

% \approfondimento{titolo}: in fondo a una lezione, ciò che la approfondisce senza essere stato spiegato quel giorno
\providecommand{\approfondimento}[1]{\par\medskip\noindent{\small\scshape Approfondimento}\quad\textbf{#1}\par\nobreak\smallskip}
)";

const char *const LATEXMKRC = R"(# Compilazione del documento: `latexmk` dalla cartella del progetto -> build/main.pdf (ausiliari in build/).
# Texfix compila allo stesso modo e legge questo file: qui si possono aggiungere regole (bibliografia, indici).
$pdf_mode = 1;
$out_dir = 'build';
$pdflatex = 'pdflatex -interaction=nonstopmode -file-line-error -synctex=1 %O %S';
@default_files = ('main.tex');
# righe del log intere: gli avvisi si leggono con il loro file e la loro riga
$ENV{'max_print_line'} = 100000;
$ENV{'error_line'} = 254;
$ENV{'half_error_line'} = 238;
)";

const char *const GITIGNORE = "build/\nsalvataggi/chat/\nsalvataggi/cronologia/\n.DS_Store\n";


// Il testo senza i commenti, riga per riga (le righe restano le stesse).
QString withoutComments(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (QStringView line : QStringView(text).split('\n')) {
        out += uncommented(line);
        out += '\n';
    }
    return out;
}

}

QStringView uncommented(QStringView line)
{
    for (qsizetype i = 0; i < line.size(); ++i) {
        if (line[i] == '\\')
            ++i;
        else if (line[i] == '%')
            return line.left(i);
    }
    return line;
}

qsizetype closingBrace(QStringView text, qsizetype open)
{
    if (open < 0 || open >= text.size() || text[open] != '{')
        return -1;
    int depth = 0;
    for (qsizetype i = open; i < text.size(); ++i) {
        if (text[i] == '\\')
            ++i;
        else if (text[i] == '{')
            ++depth;
        else if (text[i] == '}' && --depth == 0)
            return i;
    }
    return -1;
}

int braceBalance(QStringView text)
{
    int depth = 0;
    for (QStringView line : text.split(u'\n')) {
        line = uncommented(line);
        for (qsizetype i = 0; i < line.size(); ++i) {
            if (line[i] == '\\')
                ++i;
            else if (line[i] == '{')
                ++depth;
            else if (line[i] == '}')
                --depth;
        }
    }
    return depth;
}

int environmentBalance(QStringView text, const QStringList &names)
{
    int depth = 0;
    for (QStringView line : text.split(u'\n')) {
        line = uncommented(line);
        if (names.isEmpty()) {
            depth += int(line.count(u"\\begin{") - line.count(u"\\end{"));
            continue;
        }
        for (const QString &name : names)
            depth += int(line.count(QStringView(QString("\\begin{" + name + "}"))) - line.count(QStringView(QString("\\end{" + name + "}"))));
    }
    return depth;
}

LessonMark lessonIn(QStringView line)
{
    static const QRegularExpression re(R"(^(\s*)\\lezione\s*\{\s*(\d*)\s*\}\s*\{([^}]*)\})");
    const auto m = re.matchView(uncommented(line));
    if (!m.hasMatch())
        return {};
    return LessonMark{true, m.captured(2), m.captured(3).trimmed(), m.capturedLength(1), m.capturedLength(0) - m.capturedLength(1)};
}

Heading headingIn(QStringView line, const QString &command)
{
    static QHash<QString, QRegularExpression> cache;
    static QMutex mutex;
    QRegularExpression re;
    {
        QMutexLocker lock(&mutex);
        if (!cache.contains(command))
            cache.insert(command, QRegularExpression(QStringLiteral(R"(^\s*\\%1(\*?)\s*(?:\[[^\]]*\])?\s*\{)").arg(command)));
        re = cache.value(command);
    }
    const QStringView code = uncommented(line);
    const auto m = re.matchView(code);
    if (!m.hasMatch())
        return {};
    Heading out{true, !m.captured(1).isEmpty(), {}, m.capturedEnd() - 1};
    if (const qsizetype close = closingBrace(code, out.open); close > 0)
        out.title = code.mid(out.open + 1, close - out.open - 1).toString().trimmed();
    return out;
}

QString indentOf(const QString &line)
{
    qsizetype n = 0;
    while (n < line.size() && line[n].isSpace())
        ++n;
    return line.left(n);
}

QString braced(QStringView text, qsizetype open, qsizetype *next)
{
    const qsizetype close = closingBrace(text, open);
    if (next)
        *next = close < 0 ? -1 : close + 1;
    return close < 0 ? QString() : text.mid(open + 1, close - open - 1).toString();
}

bool isHeading(QStringView line)
{
    if (const QStringView t = line.trimmed(); !t.startsWith(u"\\section") && !t.startsWith(u"\\sub"))
        return false;                                  // la via corta: quasi nessuna riga è un titolo
    for (const char *command : {"section", "subsection", "subsubsection"})
        if (headingIn(line, QString::fromLatin1(command)).found)
            return true;
    return false;
}

QString deepeningIn(QStringView line)
{
    static const QRegularExpression re(R"(^\s*\\approfondimento\s*\{)");
    const QStringView code = uncommented(line);
    const auto m = re.matchView(code);
    if (!m.hasMatch())
        return {};
    const qsizetype close = closingBrace(code, m.capturedEnd() - 1);
    return close < 0 ? QString("") : code.mid(m.capturedEnd(), close - m.capturedEnd()).toString().trimmed();
}

Project::Project(const QString &root) : m_root(QDir::cleanPath(QDir(root).absolutePath())) {}

QString Project::name() const { return QFileInfo(m_root).fileName(); }

QString Project::relative(const QString &absolute) const { return QDir(m_root).relativeFilePath(absolute); }

bool Project::isProject(const QString &dir) { return QFileInfo::exists(dir + '/' + STATE); }

QString Project::incompatible(const QString &dir)
{
    if (!isProject(dir))
        return {};
    const int format = files::readObject(dir + '/' + STATE).value("formato").toInt();
    if (format == FORMAT)
        return {};
    return format > FORMAT ? QStringLiteral("«%1» è stato creato con una versione più nuova di Texfix: aggiorna Texfix per aprirlo.").arg(QFileInfo(dir).fileName())
                           : QStringLiteral("«%1» è stato creato con una versione di Texfix che non è più compatibile: non lo apro, per non "
                                            "rovinarlo. Crea un progetto nuovo e aggiungi le sue fonti come materiale.").arg(QFileInfo(dir).fileName());
}

QList<std::pair<QString, QString>> Project::loose(const QString &dir)
{
    QList<std::pair<QString, QString>> out;
    if (!QFileInfo(dir).isDir())
        return out;
    QStringList found;
    for (QDirIterator it(dir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext();) {
        const QString rel = QDir(dir).relativeFilePath(it.next());
        const QStringList parts = rel.split('/');
        if (std::none_of(parts.begin(), parts.end(), [](const QString &p) { return p.startsWith('.'); }))   // anche su Windows
            found << rel;
    }
    std::sort(found.begin(), found.end(), [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) < 0; });
    for (const QString &rel : std::as_const(found))
        out.append({rel, rel.startsWith("docs/") ? QStringLiteral("docs") : Project::isQueued(rel) ? QStringLiteral("coda")
                         : QFileInfo(QDir(dir).filePath(rel)).size() == 0 ? QStringLiteral("lascia")   // vuoto: non è materiale
                         : Pages::kindOf(rel) == "altro" ? QStringLiteral("docs") : QStringLiteral("coda")});
    return out;
}

QString Project::create(const QString &dir, const QHash<QString, QString> &placement, QStringList *moved, const QString &chosen)
{
    const QDir d(dir);
    if (d.exists() && !d.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot) && placement.isEmpty())
        return QStringLiteral("La cartella non è vuota.");
    if (!QDir().mkpath(dir))
        return QStringLiteral("Non riesco a creare la cartella.");
    // i file che c'erano: in arrivo, da consultare (con le loro cartelle) o dove sono
    QStringList left;
    for (const auto &[rel, proposed] : loose(dir)) {
        const QString where = placement.value(rel, QStringLiteral("lascia"));
        if ((where == "docs" && rel.startsWith("docs/")) || (where == "coda" && Project::isQueued(rel)) || where == "lascia")
            continue;                                  // è già dove va
        const QString to = where == "coda" ? files::freeName(d.filePath(Project::queued(rel.split('/').join(QStringLiteral(" - ")))))   // il nome dice da quale cartella viene
                                           : files::freeName(d.filePath("docs/" + rel));
        QDir().mkpath(QFileInfo(to).absolutePath());
        if (!QDir().rename(d.filePath(rel), to)) {
            left << rel;
            continue;
        }
        if (moved)
            *moved << QStringLiteral("%1 → %2").arg(rel, d.relativeFilePath(to));
        // le cartelle rimaste vuote, risalendo fino alla radice
        for (QString folder = QFileInfo(rel).path(); folder != "." && !folder.isEmpty(); folder = QFileInfo(folder).path())
            if (!d.rmdir(folder))
                break;
    }
    const Project project(dir);
    QDir().mkpath(project.path("salvataggi"));
    const auto copy = [&](const QString &from, const QString &to) {
        if (!QFileInfo::exists(project.path(to)) && QFile::copy(from, project.path(to)))
            QFile::setPermissions(project.path(to), QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
    };
    copy(":/profili/neutro.profilo.md", PROFILE);
    // lo stile scelto, con la sua descrizione accanto, o quello di partenza: il progetto nasce con lui
    const bool given = !chosen.isEmpty() && QFileInfo::exists(chosen) && QFileInfo::exists(QFileInfo(chosen).path() + '/' + QFileInfo(chosen).completeBaseName() + ".stile.json");
    const QString style = given ? QFileInfo(chosen).completeBaseName() : QString::fromUtf8(DEFAULT_STYLE);
    const QString from = given ? QFileInfo(chosen).path() + '/' : QStringLiteral(":/stili/");
    for (const QString &file : {style + ".sty", style + ".stile.json"})
        copy(from + file, file);
    if (!isProject(dir))
        files::writeObject(project.path(STATE), QJsonObject{{"formato", FORMAT}, {"stile", style}});
    project.complete();
    if (!isProject(dir))
        return QStringLiteral("Non riesco a scrivere nella cartella.");
    return left.isEmpty() ? QString() : QStringLiteral("Non sono riuscito a spostare %1: sono rimasti dov'erano.").arg(left.join(", "));
}

QStringList Project::complete() const
{
    QStringList added;
    for (const char *dir : {"src", "imgs", Project::QUEUE, Project::USED, "docs", "salvataggi"})
        if (!QFileInfo(path(dir)).isDir() && QDir().mkpath(path(dir)))
            added << QString::fromUtf8(dir) + '/';

    auto ensure = [&](const char *file, const QString &text) {
        if (!QFileInfo::exists(path(file)) && files::write(path(file), text))
            added << QString::fromUtf8(file);
    };
    ensure(MAIN, QString::fromUtf8(MAIN_TEMPLATE).replace("@TITOLO@", name()));
    if (!QFileInfo::exists(path("latexmkrc")))
        ensure(".latexmkrc", QString::fromUtf8(LATEXMKRC));
    const QJsonObject state = files::readObject(path(STATE));
    // texfix.sty è del programma: se non è quello di questa versione e di questo stile, lo riscrive
    QStringList packages;
    for (const QJsonValue &name : state.value("pacchetti").toArray())
        packages << name.toString();
    QStringList carried;
    for (const QJsonValue &line : state.value("macro_portate").toArray())
        carried << line.toString();
    const QString package = packageText(state.value("stile").toString(), packages, carried);
    if (files::read(path(PACKAGE)) != package && files::write(path(PACKAGE), package))
        added << QString::fromUtf8(PACKAGE);

    // un repository suo solo se non è già dentro uno (allora il version control di Texfix non c'è: git::hasRepository
    // guarda la cartella del progetto, perché i comandi non tocchino il repository di sopra)
    if (!hasRepository()) {
        ensure(".gitignore", QString::fromUtf8(GITIGNORE));
        if (git::init(*this))
            added << QStringLiteral("il repository");
    }
    return added;
}

QString Project::defaultLatexmkrc() { return QString::fromUtf8(LATEXMKRC); }

QString Project::packageText(const QString &style, const QStringList &packages, const QStringList &carried)
{
    QString middle = QStringLiteral("\n% Lo stile del progetto\n\\RequirePackage{%1}\n").arg(style);
    // le figure: TikZ e pgfplots ci sono sempre, i pacchetti che un disegno chiede si aggiungono
    middle += QStringLiteral("\n% Le figure\n\\RequirePackage{tikz,pgfplots}\n\\usetikzlibrary{arrows.meta,calc,angles,quotes,intersections}\n"
                             "\\pgfplotsset{compat=1.18}\n"
                             // uno stile senza ambiente delle figure le mette in un \begin{center}: lì una didascalia vale
                             // come in una figura (come nella resa delle figure, figures::compile), non è un errore
                             "\\AtBeginDocument{\\providecommand\\@captype{figure}}\n");
    for (const QString &package : packages)
        middle += QStringLiteral("\\RequirePackage{%1}\n").arg(package);
    if (!carried.isEmpty()) {                         // dopo lo stile: chi le definisce già vince
        middle += QStringLiteral("\n% Macro dello stile di prima che le lezioni usano ancora\n");
        for (const QString &line : carried)
            middle += line + '\n';
    }
    return QString::fromUtf8(PACKAGE_HEAD) + middle + QString::fromUtf8(PACKAGE_TAIL);
}

QStringList Project::inputs() const { return inputsOf(files::read(path(MAIN))); }

namespace {
const QRegularExpression &inputRe()
{
    static const QRegularExpression re(R"(\\input\{\s*(src/[^}\s]+)\s*\})");
    return re;
}
QString withTex(const QString &name) { return name.endsWith(".tex") ? name : name + ".tex"; }
}

QString Project::inputIn(QStringView line)
{
    const auto m = inputRe().matchView(uncommented(line));
    return m.hasMatch() ? withTex(m.captured(1)) : QString();
}

qsizetype Project::inputAt(const QStringList &main, const QString &lesson)
{
    bool body = false;
    for (qsizetype i = 0; i < main.size(); ++i) {
        body = body || uncommented(main[i]).contains(QLatin1String("\\begin{document}"));
        if (body && inputIn(main[i]) == withTex(lesson))
            return i;
    }
    return -1;
}

void Project::dropInput(QStringList &main, qsizetype at)
{
    if (at < 0 || at >= main.size())
        return;
    main.removeAt(at);
    if (at < main.size() && main[at].trimmed() == "\\clearpage")
        main.removeAt(at);
}

QStringList Project::inputsOf(const QString &mainText)
{
    QStringList names;
    bool body = false;
    for (QStringView raw : QStringView(mainText).split('\n')) {
        QStringView line = uncommented(raw);
        if (!body) {
            const qsizetype at = line.indexOf(QLatin1String("\\begin{document}"));
            if (at < 0)
                continue;
            body = true;
            line = line.mid(at);
        }
        for (auto it = inputRe().globalMatchView(line); it.hasNext();)
            names << withTex(it.next().captured(1));
    }
    return names;
}

QList<Lesson> Project::lessons() const
{
    QList<Lesson> out;
    for (const QString &file : inputs()) {
        bool ok = false;
        const QString text = files::read(path(file), &ok);
        if (ok)
            out << lessonOf(file, text);
    }
    return out;
}

Lesson Project::lessonOf(const QString &file, const QString &text)
{
    Lesson lesson;
    lesson.file = file;
    bool marked = false, titled = false;
    qsizetype at = 0;
    for (QStringView line : QStringView(text).split(u'\n')) {
        if (!marked)
            if (const LessonMark m = lessonIn(line); m.found) {
                lesson.number = m.number.toInt();
                lesson.date = m.date;
                marked = true;
            }
        if (!titled)
            if (const Heading h = headingIn(line); h.found) {
                // il titolo può andare a capo: le graffe si chiudono più avanti
                lesson.title = (h.title.isEmpty() ? braced(withoutComments(text.mid(at)), h.open) : h.title).simplified();
                titled = true;
            }
        if (marked && titled)
            break;
        at += line.size() + 1;
    }
    return lesson;
}

bool Project::hasRepository() const { return !git::repositoryOf(m_root).isEmpty(); }

}

namespace tx::fileops {

namespace {
// Toglie o rinomina l'\input di una lezione nel documento (con il \clearpage che lo segue, se si toglie).
void updateMain(const Project &project, const QString &lesson, const QString &replacement)
{
    QStringList lines = files::read(project.path(Project::MAIN)).split('\n');
    for (qsizetype at = Project::inputAt(lines, lesson); at >= 0; at = Project::inputAt(lines, lesson)) {
        if (replacement.isEmpty()) {
            Project::dropInput(lines, at);
            continue;
        }
        lines[at].replace(inputRe().match(lines[at]).captured(0), QStringLiteral("\\input{%1}").arg(replacement));
        if (withTex(replacement) == withTex(lesson))
            break;
    }
    files::write(project.path(Project::MAIN), lines.join('\n'));
}
}

QString rename(const Project &project, const QString &file, const QString &newName)
{
    QString name = newName.trimmed();
    if (name.isEmpty() || name.contains('/'))
        return QStringLiteral("Serve un nome, senza barre.");
    const QFileInfo info(project.path(file));
    if (!info.suffix().isEmpty() && QFileInfo(name).suffix().isEmpty())
        name += '.' + info.suffix();                   // l'estensione resta, se non la si scrive
    const QString target = info.path() + '/' + name;
    if (QFileInfo::exists(target))
        return QStringLiteral("«%1» c'è già.").arg(name);
    const bool lesson = project.inputs().contains(file);
    if (!QFile::rename(info.filePath(), target))
        return QStringLiteral("Non riesco a rinominare il file.");
    if (lesson)
        updateMain(project, file, project.relative(target));
    return {};
}

QString duplicate(const Project &project, const QString &file)
{
    const QString target = files::freeName(project.path(file));
    return QFile::copy(project.path(file), target) ? project.relative(target) : QString();
}

QString trash(const Project &project, const QString &file)
{
    const bool lesson = project.inputs().contains(file);
    if (!QFile::moveToTrash(project.path(file)))
        return QStringLiteral("Non riesco a spostare il file nel Cestino.");
    if (lesson)
        updateMain(project, file, {});
    return {};
}

}
