#include "core/Figures.h"
#include "core/Prompts.h"
#include "core/Pages.h"
#include "core/Sources.h"
#include <QThreadPool>
#include "core/Blocks.h"
#include "core/Course.h"

#include "core/Files.h"
#include "core/Settings.h"
#include "core/Compiler.h"
#include "core/Snippets.h"
#include "core/Rules.h"
#include "core/TexLog.h"
#include "core/Tools.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>

using RE = QRegularExpression;

namespace tx::figures {

namespace {
// Gli ambienti in cui sta una figura, come li dicono i blocchi (Style::units()): quello dello stile, `figure`, e `center`
// quando dentro c'è un disegno (lo dice blocks::drawingIn a chi guarda dentro).
QStringList wrappers(const Style &style)
{
    const blocks::Units units = style.units();
    QStringList out = units.figures + units.drawn;
    out.removeDuplicates();
    return out;
}

// Le immagini incluse: le opzioni (2: il file).
const RE &included()
{
    static const RE re(R"(\\includegraphics\s*(\[[^\]]*\])?\s*\{([^}]+)\})");
    return re;
}

QStringList packagesAsked(const QString &code) { return Settings::packagesAsked(code); }

const char *const REGISTRY = "salvataggi/figure.json";
QMutex g_lock;                                         // il registro e le lezioni si scrivono uno alla volta

QJsonObject toJson(const Figure &f)
{
    QJsonArray box;
    for (const double v : f.box)
        box.append(v);
    QJsonArray erase;
    for (const QList<double> &zone : f.erase) {
        QJsonArray z;
        for (const double v : zone)
            z.append(v);
        erase.append(z);
    }
    QJsonObject o{{"nome", f.id}, {"fonte", f.source}, {"pagina", f.page}, {"riquadro", box}, {"descrizione", f.description},
                  {"larghezza", f.width}, {"stato", f.state}, {"nota", f.note}, {"costo", f.cost}};
    if (!f.decision.isEmpty())
        o["decisione"] = f.decision;
    if (!erase.isEmpty())
        o["cancellino"] = erase;
    if (f.boxChosen)
        o["riquadro_scelto"] = true;
    return o;
}
Figure fromJson(const QJsonObject &o)
{
    Figure f;
    f.id = o.value("nome").toString();
    f.source = o.value("fonte").toString();
    f.page = o.value("pagina").toInt();
    for (const QJsonValue &v : o.value("riquadro").toArray())
        f.box << v.toDouble();
    f.description = o.value("descrizione").toString();
    f.width = o.value("larghezza").toString();
    f.state = o.value("stato").toString("da_inserire");
    f.note = o.value("nota").toString();
    f.cost = o.value("costo").toDouble();
    f.decision = o.value("decisione").toString();
    for (const QJsonValue &z : o.value("cancellino").toArray()) {
        QList<double> zone;
        for (const QJsonValue &v : z.toArray())
            zone << v.toDouble();
        if (zone.size() == 4)
            f.erase << zone;
    }
    f.boxChosen = o.value("riquadro_scelto").toBool();
    return f;
}
QString workDir(const Project &project, const QString &id) { return project.path("build/lavori/figure/" + id); }
QString mark(const QString &id) { return blocks::figureSign(id); }
// Ciò che di una figura si tiene (costa, o è una scelta): l'ultimo disegno, il codice dell'autore.
QString drawingFile(const Project &project, const QString &id) { return project.path("salvataggi/figure/" + id + ".tex"); }
QString authorFile(const Project &project, const QString &id) { return project.path("salvataggi/figure/" + id + "-autore.tex"); }

// Le righe della figura nella lezione: quella del \begin con il segno e quella del suo \end.
bool span(const QStringList &lines, const QString &id, int *begin, int *end, QString *indent = nullptr)
{
    static const RE open(R"(^(\s*)\\begin\{([A-Za-z]+\*?)\})");
    const QString text = mark(id);
    for (int i = 0; i < lines.size(); ++i) {
        // il segno, per nome intero («% img src1-1» non è «% img src1-10»): una ricerca semplice prima, la riga dopo
        if (!lines[i].contains(text) || blocks::figureOf(lines[i]) != id)
            continue;
        const auto m = open.match(lines[i]);
        if (!m.hasMatch())
            return false;
        const QString close = "\\end{" + m.captured(2) + "}";
        int last = i + 1;
        while (last < lines.size() && !lines[last].trimmed().startsWith(close))
            ++last;
        if (last >= lines.size())
            return false;
        *begin = i;
        *end = last;
        if (indent)
            *indent = m.captured(1);
        return true;
    }
    return false;
}

// Compila il disegno da solo, con il preambolo del progetto. Vuoto se compila; altrimenti il primo errore.
QString compile(const Project &project, const QString &id, const QString &code, QString *png, bool *tooWide = nullptr)
{
    const QString dir = workDir(project, id);
    QDir().mkpath(dir);
    // il preambolo del documento, com'è (i pacchetti che l'utente carica in main.tex, come circuitikz, servono), più
    // quelli che il disegno chiede con «% package:»
    QString preamble = files::read(project.path("main.tex"));
    const qsizetype start = preamble.indexOf("\\begin{document}");
    preamble = start > 0 ? preamble.left(start) : QStringLiteral("\\documentclass[11pt,a4paper]{article}\n\\usepackage{texfix}\n");
    // i pacchetti chiesti entrano nel progetto (texfix.sty li carica): il preambolo resta quello del documento, e si
    // compila con il suo formato; uno che TeX non ha si aggiunge qui, e l'errore si vede nella resa
    Settings::askPackages(project, code);
    const QStringList loaded = Settings::load(project).packages;
    for (const QString &name : packagesAsked(code))
        if (!preamble.contains("{" + name + "}") && !loaded.contains(name))
            preamble += "\\usepackage{" + name + "}\n";
    const QString format = Compiler::formatFor(project, preamble);
    files::write(dir + "/fig.tex", preamble + "\\begin{document}\n\\pagestyle{empty}\\setlength{\\columnseprule}{0pt}\\thispagestyle{empty}\n"
                                 // una didascalia dentro la figura (\caption) qui non ha la figura attorno: vale come dentro
                                 "\\makeatletter\\def\\@captype{figure}\\makeatother\n\\begin{center}\n" + code + "\n\\end{center}\n\\end{document}\n");
    QFile::remove(dir + "/fig.pdf");
    // percorsi relativi alla cartella del progetto, da cui pdflatex parte: TeX non legge un percorso con «~» (iCloud)
    const QDir root(project.root());
    QStringList args{"-interaction=nonstopmode", "-halt-on-error", "-file-line-error", "-output-directory=" + root.relativeFilePath(dir)};
    if (!format.isEmpty())
        args.prepend("-fmt=" + format);
    tools::run("pdflatex", args + QStringList{root.relativeFilePath(dir + "/fig.tex")}, project.root(), 120000);
    if (!format.isEmpty() && !QFileInfo::exists(dir + "/fig.pdf") && !QFileInfo::exists(dir + "/fig.log"))   // il formato non si carica
        tools::run("pdflatex", args.mid(1) + QStringList{root.relativeFilePath(dir + "/fig.tex")}, project.root(), 120000);
    if (!QFileInfo::exists(dir + "/fig.pdf")) {
        for (const Issue &issue : texlog::parse(texlog::read(dir + "/fig.log")))
            if (issue.kind == Issue::Error)
                return issue.text.isEmpty() ? QStringLiteral("errore di LaTeX") : issue.text;
        return QStringLiteral("il disegno non compila");
    }
    tools::run("pdftoppm", {"-png", "-r", "110", "-singlefile", dir + "/fig.pdf", dir + "/fig"}, dir, 60000);
    if (tooWide)
        *tooWide = files::read(dir + "/fig.log").contains("Overfull \\hbox");
    // la resa è una pagina intera: se ne tiene solo il disegno, con un po' di margine
    QImage page(dir + "/fig.png");
    if (!page.isNull()) {
        QRect ink;
        for (int y = 0; y < page.height(); ++y)
            for (int x = 0; x < page.width(); ++x)
                if (qGray(page.pixel(x, y)) < 245)
                    ink |= QRect(x, y, 1, 1);
        if (!ink.isEmpty())
            page.copy(ink.adjusted(-12, -12, 12, 12).intersected(page.rect())).save(dir + "/fig.png");
    }
    if (png)
        *png = dir + "/fig.png";
    return {};
}

QString picture(const QString &answer)
{
    QString code = Model::block(answer, "latex").trimmed();
    static const RE body(R"(\\begin\{tikzpicture\}.*\\end\{tikzpicture\})", RE::DotMatchesEverythingOption);
    const auto m = body.match(code);
    return m.hasMatch() ? m.captured(0) : QString();
}
}

QList<Figure> all(const Project &project)
{
    QList<Figure> out;
    for (const QJsonValue &v : files::readObject(project.path(REGISTRY)).value("figure").toArray())
        out << fromJson(v.toObject());
    return out;
}

Figure find(const Project &project, const QString &id)
{
    for (const Figure &f : all(project))
        if (f.id == id)
            return f;
    return {};
}

void save(const Project &project, const Figure &figure)
{
    QMutexLocker lock(&g_lock);
    QJsonArray list = files::readObject(project.path(REGISTRY)).value("figure").toArray();
    bool found = false;
    for (qsizetype i = 0; i < list.size() && !found; ++i) {
        if (list[i].toObject().value("nome").toString() == figure.id) {
            list[i] = toJson(figure);
            found = true;
        }
    }
    if (!found)
        list.append(toJson(figure));
    files::writeObject(project.path(REGISTRY), QJsonObject{{"figure", list}});
}

QString lessonOf(const Project &project, const QString &id)
{
    const RE sign(RE::escape(mark(id)) + R"((?![\w-]))");
    for (const QString &file : project.inputs())
        if (sign.match(files::read(project.path(file))).hasMatch())
            return file;
    return {};
}

int pending(const Project &project, const QString &lesson)
{
    // i segni della lezione, letti una volta (non una ricerca per ogni figura del registro), e per nome intero:
    // «% img src1-1» non è «% img src1-10»
    const QStringList signs = blocks::figuresIn(files::read(project.path(lesson)));
    const QSet<QString> here(signs.begin(), signs.end());
    if (here.isEmpty())
        return 0;
    int n = 0;
    for (const Figure &f : all(project))
        n += (f.state == "da_inserire" || f.decision.isEmpty()) && here.contains(f.id);       // da inserire, o da rivedere
    return n;
}

QList<Placed> placed(const Project &project, const QString &only)
{
    QHash<QString, Figure> byId;
    for (const Figure &f : all(project))
        byId.insert(f.id, f);
    QList<Placed> out;
    for (const Lesson &lesson : project.lessons()) {
        if (!only.isEmpty() && lesson.file != only)
            continue;
        const QString text = files::read(project.path(lesson.file));
        const QList<course::Piece> pieces = course::pieces(text);
        const QStringList lines = text.split('\n');
        int n = 0;
        for (int i = 0; i < lines.size(); ++i) {      // i segni nel loro ordine, letti una volta
            const QString id = blocks::figureOf(lines[i]);
            if (id.isEmpty() || !byId.contains(id))
                continue;
            out << Placed{byId.value(id), lesson.file, course::pieceAt(pieces, i + 1), i + 1, ++n};
        }
    }
    return out;
}

// Le righe del disegno dentro una figura: un tikzpicture (con i \resizebox e \scalebox che lo avvolgono) o un'immagine
// (\includegraphics, \imgslot) fino alla fine delle sue graffe. Le altre (\centering, \caption, \label) non ne fanno parte.
QString fitToColumn(const QString &code, const QString &indent)
{
    // i «%» in fondo: uno spazio prima o dopo il disegno allargherebbe la scatola, e il disegno non starebbe al centro
    return indent + "\\resizebox{\\linewidth}{!}{% larghezza della colonna\n" + code + "%\n" + indent + "}% larghezza della colonna";
}

bool drawingSpan(const QStringList &inner, int *from, int *to)
{
    static const RE wrap(R"(^\s*\\(resizebox|scalebox)(?![A-Za-z]).*\{%)");
    static const RE close(R"(^\s*\}\s*(%.*)?$)");
    for (int i = 0; i < inner.size(); ++i) {
        const QString line = uncommented(inner[i]).toString();
        const QString drawing = blocks::drawingIn(line);
        const bool picture = drawing == "tikzpicture" || drawing == "circuitikz";
        if (!picture && drawing != "includegraphics" && drawing != "imgslot")
            continue;
        int last = -1, depth = 0;
        for (int k = i; k < inner.size() && last < 0; ++k) {
            const QString here = uncommented(inner[k]).toString();
            depth += picture ? environmentBalance(here, {drawing}) : braceBalance(here);
            if (depth <= 0)
                last = k;
        }
        if (last < 0)
            return false;
        // gli involucri: tante righe che aprono prima quante righe che chiudono dopo
        int first = i, opened = 0;
        while (first > 0 && wrap.match(inner[first - 1]).hasMatch()) {
            --first;
            ++opened;
        }
        int end = last;
        while (opened > 0 && end + 1 < inner.size() && close.match(inner[end + 1]).hasMatch()) {
            ++end;
            --opened;
        }
        if (opened > 0) {                              // non si chiudono come ci si aspetta: solo il disegno
            first = i;
            end = last;
        }
        *from = first;
        *to = end;
        return true;
    }
    return false;
}

QString place(const Project &project, const QString &id, const QString &content)
{
    QMutexLocker lock(&g_lock);
    const QString lesson = lessonOf(project, id);
    if (lesson.isEmpty())
        return QStringLiteral("La figura non è più in nessuna lezione.");
    QStringList lines = files::read(project.path(lesson)).split('\n');
    int begin = -1, end = -1;
    QString indent;
    if (!span(lines, id, &begin, &end, &indent))
        return QStringLiteral("Non trovo il posto della figura nella lezione.");
    // dentro la figura cambia solo il disegno: \centering, \caption e \label restano (senza un disegno riconoscibile,
    // per esempio il segnaposto di una figura da inserire, cambia tutto)
    const QStringList before = lines.mid(begin + 1, end - begin - 1);
    int from = 0, to = int(before.size()) - 1;
    QString lead = indent + "    ";
    if (drawingSpan(before, &from, &to)) {
        const QString &first = before[from];
        qsizetype n = 0;
        while (n < first.size() && first[n].isSpace())
            ++n;
        lead = first.left(n);
    } else {
        from = 0;
        to = int(before.size()) - 1;
    }
    QStringList inner = before.mid(0, from);
    for (const QString &line : content.split('\n'))
        inner << (line.trimmed().isEmpty() ? QString() : lead + line);
    inner += before.mid(to + 1);
    lines = lines.mid(0, begin + 1) + inner + lines.mid(end);
    return files::write(project.path(lesson), lines.join('\n')) ? QString() : QStringLiteral("Non riesco a scrivere la lezione.");
}


QString draw(const Project &project, const Settings &settings, const Style &style, Model &model, Figure figure, const QString &pageImage,
             const QString &instruction)
{
    auto fail = [&](const QString &why) {
        figure.note = why;
        save(project, figure);
        return why;
    };
    // ciò che sta attorno alla figura nella lezione: dice che cosa deve mostrare
    const QString lesson = lessonOf(project, figure.id);
    QString around;
    if (!lesson.isEmpty()) {
        const QStringList lines = files::read(project.path(lesson)).split('\n');
        for (int i = 0; i < lines.size(); ++i)
            if (lines[i].contains(mark(figure.id)))
                around = lines.mid(qMax(0, i - 25), 45).join('\n');
    }
    const QString system = prompts::figure(settings, style);
    QStringList parts;
    if (QFileInfo::exists(pageImage))
        parts << QStringLiteral("The page with the sketch:") << pageImage;
    parts << QStringLiteral("The figure to redraw: %1%2\n\nSurrounding LaTeX (the figure goes where `%3` is):\n```latex\n%4\n```")
                 .arg(figure.description,
                      figure.box.size() == 4 ? QStringLiteral("\nIts position on the page, as fractions from the top-left corner: x %1-%2, y %3-%4.")
                                                   .arg(figure.box[0]).arg(figure.box[2]).arg(figure.box[1]).arg(figure.box[3])
                                             : QString(),
                      mark(figure.id), around);
    // «Rigenera»: il disegno com'è adesso, e che cosa cambiare. Senza una fonte, il disegno com'è è tutto ciò che c'è.
    if (!instruction.trimmed().isEmpty() || !QFileInfo::exists(pageImage)) {
        if (!QFileInfo::exists(pageImage))
            parts << QStringLiteral("There is no source sketch: the figure is already drawn in the notes. Redraw it keeping everything it shows.");
        if (const QString now = rendered(project, figure.id); !now.isEmpty())
            parts << QStringLiteral("How the figure is drawn now in the notes:") << now;
        if (const QString current = code(project, figure.id); !current.trimmed().isEmpty())
            parts << "Its current code:\n```latex\n" + current + "\n```";
        if (!instruction.trimmed().isEmpty())
            parts << "What the author of the notes asks to change (follow it):\n" + instruction.trimmed();
    }
    // un disegno già fatto e pagato per questa stessa richiesta si riusa (un lavoro ripreso)
    const QString cache = workDir(project, figure.id) + "/disegno-"
                          + files::footprint((system + parts.join(QChar(0))).toUtf8()) + ".tex";
    QString code = files::read(cache), error, png;
    try {
        const bool reused = !code.isEmpty() && compile(project, figure.id, code, &png).isEmpty();
        if (!reused)
            code = picture(model.ask("figure", system, parts, figure.id));
        if (!reused)
            error = code.isEmpty() ? QStringLiteral("il modello non ha dato un disegno") : compile(project, figure.id, code, &png);
        if (!error.isEmpty()) {                        // una seconda prova, con l'errore
            const QString again = picture(model.ask("figure", system,
                                                    parts + QStringList{prompts::figureDoesNotCompile(code, error)},
                                                    figure.id + " errore"));
            if (!again.isEmpty()) {
                code = again;
                error = compile(project, figure.id, code, &png);
            }
        }
        if (!error.isEmpty())
            return fail(QStringLiteral("Il disegno non compila (%1).").arg(error));

        // la revisione: il modello guarda la resa del suo disegno accanto allo schizzo
        const QString verdict = reused ? QStringLiteral("OK") : model.ask("figure", system,
                                          parts + QStringList{png, prompts::figureReview(code)},
                                          figure.id + " revisione");
        if (const QString revised = picture(verdict); !revised.isEmpty() && revised != code) {
            const QString previous = code;
            if (compile(project, figure.id, revised, &png).isEmpty())
                code = revised;
            else
                compile(project, figure.id, previous, &png);                           // resta quello che compilava
        }
    } catch (const std::exception &e) {
        rethrowStops();
        return fail(QString::fromUtf8(e.what()));
    }

    // i pacchetti che il disegno chiede entrano fra quelli del progetto
    Settings::askPackages(project, code);
    // un disegno più largo della colonna si restringe quanto basta (le proporzioni restano)
    bool tooWide = false;
    compile(project, figure.id, code, &png, &tooWide);
    if (tooWide && !code.startsWith("\\resizebox")) {
        const QString fitted = fitToColumn(code);
        if (compile(project, figure.id, fitted, &png, &tooWide).isEmpty() && !tooWide)
            code = fitted;
    }
    files::write(cache, code);
    if (const QString error = place(project, figure.id, code); !error.isEmpty())
        return fail(error);
    files::write(drawingFile(project, figure.id), code);       // l'ultimo disegno resta, anche passando al ritaglio
    figure.state = "disegnata";
    figure.note.clear();
    figure.decision.clear();                                   // una figura nuova è da rivedere
    save(project, figure);
    return {};
}

QString crop(const Project &project, Figure figure, const QString &pageImage)
{
    QImage page(pageImage);
    if (page.isNull() || figure.box.size() != 4) {
        figure.note = QStringLiteral("Non so dov'è la figura nella pagina.");
        save(project, figure);
        return figure.note;
    }
    // il cancellino: le zone coperte di bianco
    if (!figure.erase.isEmpty()) {
        page = page.convertToFormat(QImage::Format_RGB32);
        QPainter painter(&page);
        for (const QList<double> &z : std::as_const(figure.erase))
            painter.fillRect(QRectF(QPointF(z[0] * page.width(), z[1] * page.height()), QPointF(z[2] * page.width(), z[3] * page.height())).normalized(), Qt::white);
    }
    // un po' di margine attorno se il riquadro l'ha detto il modello (approssimato); esatto se l'ha scelto l'utente
    const double margin = figure.boxChosen ? 0.0 : 0.02;
    const QRectF unit = QRectF(QPointF(figure.box[0] - margin, figure.box[1] - margin), QPointF(figure.box[2] + margin, figure.box[3] + margin))
                            .normalized().intersected(QRectF(0, 0, 1, 1));
    const QRect pixels(qRound(unit.x() * page.width()), qRound(unit.y() * page.height()), qRound(unit.width() * page.width()),
                       qRound(unit.height() * page.height()));
    const QString file = QStringLiteral("imgs/%1.png").arg(figure.id);
    QDir().mkpath(project.path("imgs"));
    if (pixels.isEmpty() || !page.copy(pixels).save(project.path(file))) {
        figure.note = QStringLiteral("Non riesco a ritagliare la figura.");
        save(project, figure);
        return figure.note;
    }
    if (figure.state == "disegnata")                           // il disegno che c'era resta, per tornarci
        if (QString drawn = code(project, figure.id); !drawn.trimmed().isEmpty()) {
            const QStringList inner = drawn.split('\n');  // solo il disegno: la didascalia resta nella figura
            if (int from = 0, to = 0; drawingSpan(inner, &from, &to))
                drawn = inner.mid(from, to - from + 1).join('\n');
            files::write(drawingFile(project, figure.id), drawn);
        }
    const QString width = figure.width.isEmpty() ? QStringLiteral("0.8\\linewidth") : figure.width;
    if (const QString error = place(project, figure.id, QStringLiteral("\\includegraphics[width=%1]{%2}").arg(width, file)); !error.isEmpty()) {
        figure.note = error;
        save(project, figure);
        return error;
    }
    figure.state = "ritagliata";
    figure.note.clear();
    figure.decision.clear();
    save(project, figure);
    return {};
}

QString preview(const Project &project, const Figure &figure)
{
    const QString cropped = project.path(QStringLiteral("imgs/%1.png").arg(figure.id));
    if (figure.state == "ritagliata" && QFileInfo::exists(cropped))
        return cropped;
    const QString drawn = workDir(project, figure.id) + "/fig.png";
    return QFileInfo::exists(drawn) ? drawn : QString();
}

}

namespace tx::figures {

Authored authored(const Project &project, const Settings &settings, const Style &style, Model &model, const QString &lesson, const QString &source)
{
    Authored out;
    const QString path = project.path(lesson), stem = QFileInfo(lesson).completeBaseName();
    const QStringList wrappers = tx::figures::wrappers(style);
    int from = 0;
    for (int guard = 0; guard < 200; ++guard) {
        QStringList lines = files::read(path).split('\n');
        // la prossima figura dell'autore: un disegno dentro l'ambiente delle figure, senza il segno di una figura di Texfix
        int begin = -1, end = -1, first = -1, last = -1;
        QString wrapper, kind;
        for (int i = from; i < lines.size() && begin < 0; ++i) {
            for (const QString &w : wrappers) {
                if (!lines[i].trimmed().startsWith("\\begin{" + w + "}") || !blocks::figureOf(lines[i]).isEmpty())
                    continue;
                int e = i + 1;
                while (e < lines.size() && !lines[e].trimmed().startsWith("\\end{" + w + "}"))
                    ++e;
                if (e >= lines.size())
                    continue;
                for (int k = i + 1; k < e && first < 0; ++k)
                    // il codice di un disegno da tenere o ridisegnare (un'immagine inclusa non lo è)
                    if (const QString d = blocks::drawingIn(lines[k]); d == "tikzpicture" || d == "circuitikz") {
                        first = k;
                        kind = d;
                    }
                if (first < 0)
                    continue;
                for (int k = e - 1; k >= first && last < 0; --k)
                    if (lines[k].contains("\\end{" + kind + "}"))
                        last = k;
                if (last < 0) {
                    first = -1;
                    continue;
                }
                begin = i;
                end = e;
                wrapper = w;
                break;
            }
        }
        if (begin < 0)
            break;
        from = end + 1;
        QString code = lines.mid(first, last - first + 1).join('\n');
        const QString work = QStringLiteral("%1-autore-%2").arg(stem).arg(guard + 1);
        QString png;
        bool tooWide = false;
        if (!compile(project, work, code, &png, &tooWide).isEmpty()) {
            ++out.failed;                              // non compila da sola: resta com'è, la vedranno gli errori della lezione
            continue;
        }
        if (settings.texFigures == "ridisegna") {
            // il disegnatore la rifà nello stile del progetto, guardando la resa del codice dell'autore
            int next = 0;
            for (const Figure &f : all(project))
                if (f.id.startsWith(stem + '-'))
                    next = qMax(next, f.id.section('-', -1).toInt());
            Figure figure;
            figure.id = QStringLiteral("%1-%2").arg(stem).arg(next + 1, 2, 10, QChar('0'));
            figure.source = source;
            figure.description = QStringLiteral("Figura dell'autore: va ridisegnata uguale (stessi elementi, etichette e proporzioni) nello stile del progetto.");
            lines[begin] += " " + mark(figure.id);
            files::write(path, lines.join('\n'));
            save(project, figure);
            files::write(authorFile(project, figure.id), code);     // l'originale, da mettere accanto in Rivedi figure
            if (draw(project, settings, style, model, figure, png).isEmpty()) {
                ++out.redrawn;
            } else {                                   // non è riuscita: resta il disegno dell'autore, senza segno
                QStringList back = files::read(path).split('\n');
                for (QString &line : back)
                    if (line.endsWith(" " + mark(figure.id)))
                        line.chop(mark(figure.id).size() + 1);
                files::write(path, back.join('\n'));
                figure.state = "disegnata";
                figure.note = QStringLiteral("È rimasto il disegno dell'autore: ridisegnarlo non è riuscito.");
                save(project, figure);
                ++out.kept;
            }
            from = begin + 1;                          // il contenuto è cambiato: si riparte da dopo il suo inizio
            continue;
        }
        // «tieni»: il codice dell'autore resta, asciugato (via i suoi commenti e le righe vuote) solo se la resa è identica
        {
            QStringList dry;
            for (const QString &line : code.split('\n')) {
                QString kept = line.contains("% package:") ? line : uncommented(line).toString();
                while (kept.endsWith(' ') || kept.endsWith('\t'))
                    kept.chop(1);
                if (!kept.trimmed().isEmpty())
                    dry << kept;
            }
            const QString tidy = dry.join('\n');
            QString other;
            if (tidy != code && !tidy.isEmpty() && compile(project, work + "-asciutta", tidy, &other).isEmpty() && !QImage(png).isNull()
                && QImage(other) == QImage(png)) {
                for (int k = last; k >= first; --k)
                    lines.removeAt(k);
                for (qsizetype k = 0; k < dry.size(); ++k)
                    lines.insert(first + k, dry[k]);
                last = first + int(dry.size()) - 1;
                code = tidy;
                files::write(path, lines.join('\n'));
                from = last + 2;
                ++out.tidied;
            }
        }
        // se è più largo della colonna si restringe quanto basta
        const bool alreadyFitted = first > 0 && lines[first - 1].trimmed().startsWith("\\resizebox");
        if (tooWide && !alreadyFitted && !code.trimmed().startsWith("\\resizebox")) {
            const QString fitted = fitToColumn(code);
            if (compile(project, work, fitted, &png, &tooWide).isEmpty() && !tooWide) {
                for (int k = last; k >= first; --k)
                    lines.removeAt(k);
                lines.insert(first, fitted);
                files::write(path, lines.join('\n'));
                from = first + int(fitted.count('\n')) + 2;
                ++out.fitted;
                continue;
            }
        }
        ++out.kept;
    }
    return out;
}

}

namespace tx::figures {

namespace {
// Le figure di una lezione senza segno: le righe del loro \begin.
QList<int> unmarked(const QStringList &lines, const Style &style)
{
    QList<int> out;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        for (const QString &w : wrappers(style)) {
            if (!line.startsWith("\\begin{" + w + "}"))
                continue;
            int e = i + 1;
            while (e < lines.size() && !lines[e].trimmed().startsWith("\\end{" + w + "}"))
                ++e;
            if (e >= lines.size())
                break;
            const bool inside = !blocks::drawingIn(lines.mid(i + 1, e - i - 1).join('\n')).isEmpty();
            if (inside && blocks::figureOf(line).isEmpty())
                out << i;
            if (inside)
                i = e;                                 // una figura dentro un'altra (figure con tikzgraph) è la stessa
            break;
        }
    }
    return out;
}
// L'impronta di un .sty per la resa delle figure: il suo testo, senza i pacchetti che i disegni hanno chiesto (le righe
// \RequirePackage della parte «% Le figure» di texfix.sty dopo quelle fisse). Tenuta per file finché il file non cambia:
// la si chiede per ogni figura.
QByteArray styleStamp(const QFileInfo &file)
{
    static QMutex lock;
    static QHash<QString, std::pair<QString, QByteArray>> known;
    const QString when = file.lastModified().toString(Qt::ISODateWithMs) + '/' + QString::number(file.size());
    QMutexLocker locked(&lock);
    if (const auto it = known.constFind(file.absoluteFilePath()); it != known.cend() && it->first == when)
        return it->second;
    QStringList lines = files::read(file.absoluteFilePath()).split('\n');
    if (file.fileName() == QLatin1String(Project::PACKAGE)) {
        static const RE asked(R"(^\\RequirePackage\{[^}]*\}$)");
        const qsizetype figuresAt = lines.indexOf(QStringLiteral("% Le figure"));
        for (qsizetype i = figuresAt < 0 ? lines.size() : figuresAt + 4; i < lines.size() && !lines[i].isEmpty();)
            if (asked.match(lines[i]).hasMatch())
                lines.removeAt(i);
            else
                ++i;
    }
    const QByteArray stamp = files::sha1(lines.join('\n').toUtf8());
    known.insert(file.absoluteFilePath(), {when, stamp});
    return stamp;
}

QString keyOf(const Project &project, const QString &id, const QString &lessonFile = {})
{
    const QString c = code(project, id, lessonFile);
    if (c.trimmed().isEmpty())
        return {};
    QByteArray h = c.toUtf8();
    // le immagini incluse e gli stili: se cambiano, cambia la resa
    for (auto it = included().globalMatch(c); it.hasNext();) {
        const QString name = it.next().captured(2).trimmed();
        for (const QString &ext : QStringList{QString(), QStringLiteral("pdf")} + Pages::includable())   // come le cerca LaTeX
            if (const QFileInfo f(project.path(ext.isEmpty() ? name : name + '.' + ext)); f.exists())
                h += f.lastModified().toString(Qt::ISODateWithMs).toUtf8();
    }
    // degli stili conta il testo, non l'ora: texfix.sty si riscrive anche quando non cambia niente per le figure, e un
    // pacchetto che un disegno chiede (lo aggiunge «Ridisegna») non cambia le altre: con l'ora, ridisegnarne una le
    // faceva rifare tutte
    for (const QFileInfo &f : QDir(project.root()).entryInfoList({"*.sty"}, QDir::Files))
        h += f.fileName().toUtf8() + styleStamp(f);
    return files::footprint(h);
}
}

int unadopted(const Project &project, const Style &style)
{
    int n = 0;
    for (const QString &file : project.inputs())
        n += int(unmarked(files::read(project.path(file)).split('\n'), style).size());
    return n;
}

int bringImages(const Project &project, const QString &lesson)
{
    QString text = files::read(project.path(lesson));
    const QString stem = QFileInfo(lesson).completeBaseName();
    QHash<QString, QString> moved;                     // lo stesso file incluso due volte va in imgs/ una volta
    int n = 0, next = 1;
    QString out;
    qsizetype last = 0;
    for (auto it = included().globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        const QString path = m.captured(2).trimmed();
        QString target = moved.value(path);
        if (target.isEmpty() && !path.startsWith("imgs/") && !QFileInfo(path).isAbsolute() && QFileInfo(project.path(path)).isFile()) {
            const QString ext = QFileInfo(path).suffix().toLower();
            do
                target = QStringLiteral("imgs/%1-d%2.%3").arg(stem).arg(next++, 2, 10, QChar('0')).arg(ext);
            while (QFileInfo::exists(project.path(target)));
            QDir().mkpath(project.path("imgs"));
            if (QFile::copy(project.path(path), project.path(target))) {
                moved.insert(path, target);
                ++n;
            } else {
                target.clear();
            }
        }
        out += text.mid(last, m.capturedStart() - last);
        out += target.isEmpty() ? m.captured(0) : QStringLiteral("\\includegraphics%1{%2}").arg(m.captured(1), target);
        last = m.capturedEnd();
    }
    if (n > 0)
        files::write(project.path(lesson), out + text.mid(last));
    return n;
}

int adopt(const Project &project, const Style &style)
{
    int n = 0;
    const QList<Figure> known = all(project);
    for (const QString &file : project.inputs()) {
        QStringList lines = files::read(project.path(file)).split('\n');
        const QList<int> found = unmarked(lines, style);
        if (found.isEmpty())
            continue;
        const QString stem = QFileInfo(file).completeBaseName();
        int next = 0;                                  // il numero dopo l'ultimo usato, nel registro o nella lezione
        for (const Figure &f : known)
            if (f.id.startsWith(stem + '-'))
                next = qMax(next, f.id.section('-', -1).toInt());
        for (const QString &id : blocks::figuresIn(lines.join('\n')))
            if (id.startsWith(stem + '-'))
                next = qMax(next, id.section('-', -1).toInt());
        QList<Figure> fresh;
        for (const int at : found) {
            Figure f;
            f.id = QStringLiteral("%1-%2").arg(stem).arg(++next, 2, 10, QChar('0'));
            f.state = "scritta";
            lines[at] += " " + mark(f.id);
            fresh << f;
        }
        files::write(project.path(file), lines.join('\n'));
        for (const Figure &f : std::as_const(fresh))
            save(project, f);
        n += int(fresh.size());
    }
    return n;
}

namespace {
// Il codice dei disegni (tikzpicture, circuitikz) di un testo, senza commenti né spazi: due scritture dello stesso
// disegno, rientrate o asciugate in modo diverso, sono uguali
QString drawingsOf(const QString &tex)
{
    static const RE env(R"(\\begin\{(tikzpicture|circuitikz)\}.*?\\end\{\1\})", RE::DotMatchesEverythingOption);
    QString out;
    QString plain;
    for (const QString &line : tex.split('\n'))
        plain += uncommented(line).toString() + '\n';
    for (auto it = env.globalMatch(plain); it.hasNext();) {
        QString code = it.next().captured(0);
        code.remove(QRegularExpression(R"(\s+)"));
        out += code;
    }
    return out;
}
QString withoutSpaces(const QString &tex)
{
    QString plain;
    for (const QString &line : tex.split('\n'))
        plain += uncommented(line).toString();
    plain.remove(QRegularExpression(R"(\s+)"));
    return plain;
}
}

bool fromAuthor(const Project &project, const QString &id, const QString &known)
{
    const QString lesson = known.isEmpty() ? lessonOf(project, id) : known;
    if (lesson.isEmpty())
        return false;
    const QStringList lines = files::read(project.path(lesson)).split('\n');
    int begin = -1, end = -1;
    if (!span(lines, id, &begin, &end))
        return false;
    const QString drawings = drawingsOf(lines.mid(begin, end - begin + 1).join('\n'));
    if (drawings.isEmpty())
        return false;
    // la fonte del blocco: il marcatore più vicino sopra la figura
    QString source;
    for (int k = begin; k >= 0 && source.isEmpty(); --k)
        if (const auto m = blocks::markerOf(lines[k]))
            source = sources::find(project, blocks::sourceName(m->source));
    if (source.isEmpty() || Pages::kindOf(source) != "tex")
        return false;
    // il testo della fonte senza spazi, una volta per file (data e dimensione): Rivedi figure rilegge spesso
    static QMutex lock;
    static QHash<QString, std::pair<QString, QString>> sourceText;
    const QFileInfo info(project.path(source));
    const QString stamp = QStringLiteral("%1 %2").arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size());
    QString text;
    {
        const QMutexLocker locked(&lock);
        if (const auto it = sourceText.constFind(info.absoluteFilePath()); it != sourceText.cend() && it->first == stamp)
            text = it->second;
    }
    if (text.isEmpty()) {
        text = withoutSpaces(files::read(info.absoluteFilePath()));
        const QMutexLocker locked(&lock);
        sourceText.insert(info.absoluteFilePath(), {stamp, text});
    }
    return text.contains(drawings);
}

QString code(const Project &project, const QString &id, const QString &known)
{
    const QString lesson = known.isEmpty() ? lessonOf(project, id) : known;
    if (lesson.isEmpty())
        return {};
    const QStringList lines = files::read(project.path(lesson)).split('\n');
    int begin = -1, end = -1;
    if (!span(lines, id, &begin, &end))
        return {};
    QStringList inner = lines.mid(begin + 1, end - begin - 1);
    // senza il rientro comune
    qsizetype common = -1;
    for (const QString &line : std::as_const(inner)) {
        if (line.trimmed().isEmpty())
            continue;
        qsizetype lead = 0;
        while (lead < line.size() && line[lead].isSpace())
            ++lead;
        common = common < 0 ? lead : qMin(common, lead);
    }
    for (QString &line : inner)
        line = line.trimmed().isEmpty() ? QString() : line.mid(qMax<qsizetype>(common, 0));
    return inner.join('\n');
}

QString caption(const Project &project, const Style &style, const QString &id, const QString &known)
{
    const QString lesson = known.isEmpty() ? lessonOf(project, id) : known;
    if (lesson.isEmpty())
        return {};
    const QStringList lines = files::read(project.path(lesson)).split('\n');
    int begin = -1, end = -1;
    if (!span(lines, id, &begin, &end))
        return {};
    // dentro la figura, o subito dopo (fino a una riga vuota, o a un'altra figura)
    QStringList near = lines.mid(begin, end - begin + 1);
    for (int k = end + 1; k < lines.size() && k <= end + 8; ++k) {
        if (lines[k].trimmed().startsWith("\\begin{") || (lines[k].trimmed().isEmpty() && k > end + 1))
            break;
        near << lines[k];
    }
    QStringList clean;
    for (const QString &line : std::as_const(near))
        clean << uncommented(line).toString();
    const QString text = clean.join('\n');
    // il comando della didascalia: la descrizione dello stile può dirlo con un esempio («\\figcaption[…]{…} sulla riga…»)
    static const RE name(R"(^\s*(\\[A-Za-z@]+))");
    const QString styled = name.match(style.captionCommand).captured(1);
    for (const QString &command : {styled, QStringLiteral("\\caption")}) {
        if (command.isEmpty())
            continue;
        const RE at(RE::escape(command) + R"((?![A-Za-z])\s*(\[[^\]]*\])?\s*)");
        const auto m = at.match(text);
        if (!m.hasMatch())
            continue;
        qsizetype next = -1;
        const QString found = braced(text, m.capturedEnd(), &next);
        if (next > 0)
            return found.simplified();
    }
    return {};
}

QString origin(const Project &project, const Figure &figure)
{
    if (QFileInfo::exists(authorFile(project, figure.id)))
        return QStringLiteral("autore");
    if (!figure.source.isEmpty() && figure.page > 0 && figure.box.size() == 4)
        return QStringLiteral("fonte");
    return {};
}

QString rendered(const Project &project, const QString &id, const QString &lesson)
{
    const QString key = keyOf(project, id, lesson);
    if (key.isEmpty())
        return {};
    const QString file = workDir(project, id) + "/resa/resa-" + key + ".png";
    return QFileInfo::exists(file) ? file : QString();
}

std::pair<int, int> drawingAround(const QStringList &lines, int first, int last)
{
    const QList<int> depth = snippets::drawingDepths(lines);
    const int n = int(lines.size());
    int k = -1;
    for (int i = qMax(0, first - 1); i <= qMin(n - 1, last - 1) && k < 0; ++i)
        if (depth[i] > 0 || depth[i + 1] > 0)
            k = i;
    if (k < 0)
        return {-1, -1};
    int start = k, end = k;                            // in su fino al disegno più esterno, in giù fino alla sua fine
    while (start > 0 && depth[start] > 0)
        --start;
    while (end + 1 < n && depth[end + 1] > 0)
        ++end;
    return {start, end};
}

QString drawingCode(const Project &project, const QString &lesson, int line)
{
    const QStringList lines = files::read(project.path(lesson)).split('\n');
    const auto [start, end] = drawingAround(lines, line, line);
    return start < 0 ? QString() : lines.mid(start, end - start + 1).join('\n');
}

QString drawingAt(const Project &project, const QString &lesson, int line, bool make, const QString &from, const QString &to)
{
    QString code = drawingCode(project, lesson, line);
    if (!from.isEmpty() && from != to) {
        if (code.count(from) != 1)                     // il passo non si trova una volta sola: niente figura
            return {};
        code.replace(from, to);
    }
    if (code.isEmpty())
        return {};
    const QString id = "dubbi/" + files::footprint(code.toUtf8());
    const QString png = workDir(project, id) + "/fig.png";
    if (QFileInfo::exists(png))
        return png;
    QString made;
    return make && compile(project, id, code, &made).isEmpty() ? made : QString();
}

bool render(const Project &project, const QString &id)
{
    if (!rendered(project, id).isEmpty())
        return true;
    const QString key = keyOf(project, id);
    QString png;
    if (key.isEmpty() || !compile(project, id + "/resa", code(project, id), &png).isEmpty())
        return false;
    const QDir dir(workDir(project, id) + "/resa");
    for (const QString &old : dir.entryList({"resa-*.png"}, QDir::Files))
        QFile::remove(dir.filePath(old));
    return QFile::copy(png, dir.filePath("resa-" + key + ".png"));
}

QString originalPath(const Project &project, const Figure &figure)
{
    const QString file = workDir(project, figure.id) + "/originale.png";
    return !origin(project, figure).isEmpty() && QFileInfo::exists(file) ? file : QString();
}

bool original(const Project &project, const Figure &figure, const QString &pageImage)
{
    const QString kind = origin(project, figure), file = workDir(project, figure.id) + "/originale.png";
    if (kind.isEmpty() || QFileInfo::exists(file))
        return !kind.isEmpty();
    QDir().mkpath(workDir(project, figure.id));
    if (kind == "autore") {
        QString png;
        return compile(project, figure.id + "/autore", files::read(authorFile(project, figure.id)), &png).isEmpty() && QFile::copy(png, file);
    }
    const QImage page(pageImage);
    if (page.isNull())
        return false;
    // il pezzo di pagina com'era, con il margine del riquadro detto dal modello: senza cancellino
    const QRectF unit = QRectF(QPointF(figure.box[0] - 0.02, figure.box[1] - 0.02), QPointF(figure.box[2] + 0.02, figure.box[3] + 0.02))
                            .normalized().intersected(QRectF(0, 0, 1, 1));
    const QRect pixels(qRound(unit.x() * page.width()), qRound(unit.y() * page.height()), qRound(unit.width() * page.width()),
                       qRound(unit.height() * page.height()));
    return !pixels.isEmpty() && page.copy(pixels).save(file);
}

QString drawing(const Project &project, const QString &id) { return files::read(drawingFile(project, id)); }

QString useDrawing(const Project &project, const QString &id)
{
    Figure figure = find(project, id);
    const QString drawn = drawing(project, id);
    if (drawn.trimmed().isEmpty())
        return QStringLiteral("Questa figura non ha ancora un disegno.");
    if (const QString error = place(project, id, drawn); !error.isEmpty())
        return error;
    figure.state = "disegnata";
    figure.decision.clear();
    figure.note.clear();
    save(project, figure);
    return {};
}

void decide(const Project &project, const QString &id, bool accepted)
{
    Figure figure = find(project, id);
    if (figure.id.isEmpty())
        return;
    figure.decision = accepted ? QStringLiteral("accettata") : QString();
    save(project, figure);
}


QString pageImage(const Project &project, const Figure &figure, bool make)
{
    if (figure.source.isEmpty() || figure.page <= 0)
        return {};
    const QString dir = project.path("build/lavori/figure/pagine/" + figure.source);
    if (!make) {
        const QString full = dir + "/full-" + QString::number(figure.page) + ".png";
        if (QFileInfo::exists(full))
            return full;
        for (const QString &name : QDir(dir).entryList({"full-*.png"}, QDir::Files, QDir::Name))   // pdftoppm: full-01, full-001
            if (name.section('-', -1).section('.', 0, 0).toInt() == figure.page)
                return dir + "/" + name;
        return {};
    }
    static QMutex rendering;
    QMutexLocker lock(&rendering);
    const QString source = sources::find(project, figure.source);
    if (source.isEmpty())
        return {};
    return Pages::read(project.path(source), dir).full.value(figure.page - 1);
}

void Queue::start(const Item &first)
{
    QMutexLocker lock(&m_lock);
    m_queue = {first};
    m_drawing = {first.id};
    m_done = m_failed = 0;
    m_cost = 0;
}

bool Queue::add(const Item &item)
{
    QMutexLocker lock(&m_lock);
    if (m_drawing.contains(item.id))
        return false;
    m_queue << item;
    m_drawing.insert(item.id);
    m_wake.wakeAll();
    return true;
}

bool Queue::drawing(const QString &id) const
{
    QMutexLocker lock(&m_lock);
    return m_drawing.contains(id);
}

QSet<QString> Queue::drawing() const
{
    QMutexLocker lock(&m_lock);
    return m_drawing;
}

Queue::Outcome Queue::run(const Project &project, const Settings &settings, const Style &style, JobControl *control,
                          const std::function<void(const QString &, const QString &)> &each)
{
    QThreadPool pool;
    pool.setMaxThreadCount(8);
    int active = 0;
    bool limit = false, stopped = false;
    QMutexLocker lock(&m_lock);
    for (;;) {
        if (!stopped && control->stopped())
            stopped = true;
        if (active == 0 && (stopped || limit || m_queue.isEmpty()))
            break;
        if (!stopped && !limit && !m_queue.isEmpty() && active < Model::parallelCalls()) {
            const Item item = m_queue.takeFirst();
            ++active;
            pool.start([this, item, control, &project, &settings, &style, &active, &limit, &each] {
                QString error;
                double cost = 0;
                bool paused = false;
                try {
                    const Figure figure = find(project, item.id);
                    // la pagina della fonte, dalle fonti usate; per una figura dell'autore, la resa del suo codice
                    QString page = pageImage(project, figure, true);
                    if (origin(project, figure) == "autore" && original(project, figure, {}))
                        page = originalPath(project, figure);
                    Model model(settings.quality, project.root(), control);
                    error = item.how == "ritaglia" ? crop(project, figure, page) : draw(project, settings, style, model, figure, page, item.instruction);
                    render(project, item.id);          // com'è venuta, per Rivedi figure
                    cost = model.cost();
                } catch (const LimitPause &) {
                    paused = true;
                } catch (const Stopped &) {
                    error = QStringLiteral("Lavoro fermato.");
                } catch (const std::exception &e) {
                    error = QString::fromUtf8(e.what());
                }
                QMutexLocker done(&m_lock);
                --active;
                if (paused) {                          // si rifà alla ripresa
                    limit = true;
                    m_queue.prepend(item);
                } else {
                    m_drawing.remove(item.id);
                    ++(error.isEmpty() ? m_done : m_failed);
                    m_cost += cost;
                }
                m_wake.wakeAll();
                done.unlock();
                if (!paused && each)
                    each(item.id, error);
            });
        }
        const int finished = m_done + m_failed, all = finished + active + int(m_queue.size());
        control->progress(all > 0 ? double(finished) / all : 0, QStringLiteral("%1 di %2 figure").arg(finished).arg(all));
        m_wake.wait(&m_lock, 300);
    }
    if (stopped) {
        m_queue.clear();
        m_drawing.clear();
    }
    const Outcome out{m_done, m_failed, m_cost, stopped, !stopped && !limit && !m_queue.isEmpty()};
    lock.unlock();
    pool.waitForDone();
    if (limit)
        throw LimitPause();
    return out;
}

}
