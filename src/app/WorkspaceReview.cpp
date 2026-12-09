// Le revisioni: ciò che mostrano (dubbi, correzioni, figure, impaginazione) e ciò che vi si decide, con i lavori che ne
// nascono (errori e righe, impaginazione, figure, dubbi decisi dal modello).
#include "Workspace.h"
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

#include <atomic>
#include <QJsonDocument>
#include <QDate>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTime>
#include <QUrl>

using namespace tx;

namespace {

using words::plural;

// Il giro di un lavoro sui suoi elementi, con l'avanzamento: «Ferma» lo interrompe, un errore lo chiude. Il perché, da
// mettere davanti all'esito («Lavoro fermato. »), o vuoto se è andato fino in fondo.
QString eachOne(JobControl *control, qsizetype count, const std::function<QString(qsizetype)> &label, const std::function<void(qsizetype)> &each)
{
    try {
        for (qsizetype i = 0; i < count; ++i) {
            control->progress(double(i) / double(count), label(i));
            each(i);
        }
    } catch (const Stopped &) {
        return QStringLiteral("Lavoro fermato. ");
    } catch (const std::exception &e) {
        return QString::fromUtf8(e.what()) + ' ';
    }
    return {};
}
}

// La fine comune dei lavori che cambiano le lezioni: un passo della cronologia, l'albero e gli editor riletti, l'esito.
void Workspace::jobDone(const QString &step, const QString &said, bool lessons)
{
    if (!step.isEmpty())
        checkpoint(step);
    refreshTree();
    if (lessons)                                       // ciò che sta solo in build/ (pagine in piccolo, rese) non rilegge gli editor
        emit filesChanged();
    if (!said.isEmpty())
        say(said);
}
// La figura di ogni lettura di un dubbio dentro un disegno, com'è ognuna (vuota finché non è fatta, o se non compila).
QStringList Workspace::drawnReadings(const review::Doubt &d, bool make) const
{
    QStringList out;
    for (const review::Reading &r : d.readings)
        out << figures::drawingAt(m_project, d.lesson, d.line, make, d.latex, r.latex);
    return out;
}

namespace {
// Il titolo di un argomento nelle revisioni, con il suo numero nel documento (quello della sua sezione nel PDF, l'ordine
// di main.tex): «3 · Filtri attivi».
QString numbered(const QStringList &order, const QString &file, const QString &title)
{
    const QString name = title.isEmpty() ? QFileInfo(file).completeBaseName() : title;
    const qsizetype at = order.indexOf(file);
    return at < 0 ? name : QStringLiteral("%1 · %2").arg(at + 1).arg(name);
}
}

QVariantList Workspace::reviewItems(const QString &section, bool summary, const QString &only) const
{
    QVariantList out;
    if (!hasProject())
        return out;
    // dove sta una fonte, per mostrarne la pagina
    auto sourcePath = [this](const QString &name) {
        const QString found = sources::find(m_project, name);
        return found.isEmpty() ? QString() : m_project.path(found);
    };
    const QStringList order = m_project.inputs();
    for (const review::Shown &lesson : review::shown(m_project, m_settings, section, summary, only)) {
        QVariantList rows;
        int open = lesson.open;
        for (const review::Doubt &d : lesson.doubts) {
            QVariantList readings;
            for (const review::Reading &r : d.readings)
                readings << QVariantMap{{"text", r.text}, {"latex", r.latex}};
            const bool corrected = d.pending && d.how == "corretta";
            const review::Change change = corrected ? review::change(m_project, d.lesson, d.id) : review::Change{};
            rows << QVariantMap{{"type", "doubt"}, {"lesson", d.lesson}, {"id", d.id}, {"what", d.what}, {"latex", d.latex},
                                {"readings", readings}, {"open", d.open}, {"chosen", d.chosen}, {"how", d.how}, {"line", d.line}, {"code", d.code}, {"parts", d.parts},
                                {"figure", d.code ? figures::drawingAt(m_project, d.lesson, d.line, false) : QString()},
                                {"figures", d.code && d.parts.isEmpty() ? drawnReadings(d) : QStringList()},
                                {"pending", d.pending}, {"why", d.why}, {"before", change.before}, {"after", change.after},
                                {"page", d.page}, {"near", d.near}, {"moved", d.moved}, {"source", d.source}, {"piece", course::pieceAt(lesson.pieces, d.line)},
                                {"sourcePath", d.source.endsWith(".pdf", Qt::CaseInsensitive) ? sourcePath(d.source) : QString()}};
        }
        for (const review::Declared &d : lesson.declared)
            rows << QVariantMap{{"type", "declared"}, {"lesson", d.lesson}, {"kind", d.kind}, {"text", d.text}, {"hash", d.hash},
                                {"state", d.state}, {"open", d.state == "aperta"}, {"line", d.line}, {"piece", course::pieceAt(lesson.pieces, d.line)}};
        // in Rivedi correzioni anche gli errori e le righe fuori misura dell'ultima compilazione: portano a «Sistema»
        if (section != "dubbi")
            for (const QVariant &v : m_issues) {
                const QVariantMap issue = v.toMap();
                if (issue.value("file").toString() != lesson.lesson.file)
                    continue;
                ++open;
                rows << QVariantMap{{"type", "issue"}, {"lesson", lesson.lesson.file}, {"kind", issue.value("kind")}, {"text", issue.value("text")},
                                    {"detail", issue.value("detail")}, {"line", issue.value("line")},
                                    {"piece", course::pieceAt(lesson.pieces, issue.value("line").toInt())}};
            }
        if (rows.isEmpty())
            continue;
        out << QVariantMap{{"type", "lesson"}, {"lesson", lesson.lesson.file}, {"open", open}, {"title", numbered(order, lesson.lesson.file, lesson.lesson.title)}};
        out += rows;
    }
    return out;
}

void Workspace::decided(const QString &lesson, const QString &title, const QString &error)
{
    if (!error.isEmpty())
        return say(error);
    checkpoint(title);
    m_selfUntil = QDateTime::currentMSecsSinceEpoch() + 600;   // la scrittura appena fatta: il guardiano dei file non rifà tutto
    refreshLesson(lesson);
    emit lessonTouched(lesson);
}

void Workspace::chooseReading(const QString &lesson, const QString &id, int reading)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Dubbio deciso"), review::choose(m_project, lesson, id, reading));
}

void Workspace::reopenDoubt(const QString &lesson, const QString &id, bool revert)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Dubbio riaperto"), review::reopen(m_project, lesson, id, revert));
}

void Workspace::keepDeclared(const QString &lesson, const QString &hash, bool keep)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    review::keep(m_project, lesson, hash, keep);
    decided(lesson, keep ? QStringLiteral("Aggiunta tenuta") : QStringLiteral("Aggiunta riaperta"), {});
}

void Workspace::keepAllDeclared(const QString &lesson)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    review::keepAll(m_project, lesson);
    decided(lesson, QStringLiteral("Tenute tutte"), {});
}

void Workspace::dropDeclared(const QString &lesson, const QString &hash)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Aggiunta tolta"), review::drop(m_project, lesson, hash));
}

void Workspace::restoreDeclared(const QString &lesson, const QString &hash)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Aggiunta rimessa"), review::restore(m_project, lesson, hash));
}

namespace {
// La pagina della fonte da cui viene una figura, in immagine (la si rende se `make`; altrimenti vuoto se non c'è ancora).
}

QVariantList Workspace::figureItems(const QString &only) const
{
    QVariantList out;
    if (!hasProject())
        return out;
    const QSet<QString> drawing = drawingFigures() ? m_figureQueue.drawing() : QSet<QString>();   // in coda o a metà
    QString current;
    const QStringList order = m_project.inputs();
    for (const figures::Placed &at : figures::placed(m_project, only)) {
        const figures::Figure &f = at.figure;
        if (at.lesson != current) {                    // una riga per la lezione, prima delle sue figure
            current = at.lesson;
            out << QVariantMap{{"type", "lesson"}, {"lesson", at.lesson}, {"title", numbered(order, at.lesson, Project::lessonOf(at.lesson, read(at.lesson)).title)}};
        }
        // di che cosa si tratta: la didascalia, o ciò che ne ha detto la conversione
        const QString caption = figures::caption(m_project, m_style, f.id, at.lesson);
        const QString origin = figures::origin(m_project, f);
        QVariantList box, erase;
        for (const double v : f.box)
            box << v;
        for (const QList<double> &z : f.erase)
            erase << QVariant(QVariantList{z[0], z[1], z[2], z[3]});
        out << QVariantMap{{"type", "figure"}, {"id", f.id}, {"lesson", at.lesson}, {"name", QStringLiteral("Figura %1").arg(at.number)},
                           {"description", caption.isEmpty() ? f.description : caption}, {"state", f.state}, {"note", f.note},
                           {"source", f.source}, {"page", f.page}, {"decision", f.decision}, {"origin", origin},
                           {"line", at.line}, {"render", figures::rendered(m_project, f.id, at.lesson)}, {"piece", at.piece},
                           {"original", figures::originalPath(m_project, f)}, {"pageImage", origin == "fonte" ? figures::pageImage(m_project, f, false) : QString()},
                           {"hasDrawing", f.state == "disegnata" || !figures::drawing(m_project, f.id).isEmpty()},
                           {"box", box}, {"erase", erase}, {"drawing", drawing.contains(f.id)},
                           {"author", origin.isEmpty() && figures::fromAuthor(m_project, f.id, at.lesson)}};
    }
    return out;
}

void Workspace::redoFigure(const QString &id, const QString &how, const QString &instruction)
{
    if (!hasProject())
        return;
    if (figures::find(m_project, id).id.isEmpty())   // un nome che il registro non ha non deve lasciarvi una voce vuota
        return say(QStringLiteral("Non trovo la figura «%1».").arg(id));
    if (drawingFigures()) {                            // il lavoro delle figure gira: questa si aggiunge e va insieme alle altre
        if (!m_figureQueue.add({id, how, instruction}))
            return;
        m_jobHolds << figures::lessonOf(m_project, id);  // il disegno nuovo si scrive nella sua lezione
        emit treeChanged();
        return;
    }
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (how != "ritaglia" && limited(QStringLiteral("Ridisegno la figura"), [this, id, how, instruction] { redoFigure(id, how, instruction); }, "figura:" + id))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    m_figureQueue.start({id, how, instruction});
    holdNext({figures::lessonOf(m_project, id)});
    startFigureJob();
    emit treeChanged();                                // Rivedi figure: questa è in rigenerazione
}

// «Ridisegno le figure»: prende dalla coda finché ce n'è, al più tante insieme quante chiamate permette la velocità dei
// lavori; ogni figura pronta si vede subito nella revisione. Il limite di utilizzo ferma il lavoro: ciò che non è finito
// resta in coda e si rifà alla ripresa. Alla fine un passo solo della cronologia.
void Workspace::startFigureJob()
{
    startJob(QStringLiteral("Ridisegno le figure"), [this, project = m_project, settings = m_settings, style = m_style](JobControl *control) {
        const figures::Queue::Outcome out = m_figureQueue.run(project, settings, style, control, [this](const QString &id, const QString &error) {
            QMetaObject::invokeMethod(this, [this, id, error] {   // ogni figura pronta si vede subito
                if (!error.isEmpty() && error != QLatin1String("Lavoro fermato."))
                    say(QStringLiteral("La figura %1 non è stata inserita: %2").arg(id, error));
                refreshTree();
                emit filesChanged();
            });
        });
        const int done = out.done, failed = out.failed;
        const double cost = out.cost;
        const bool more = out.more, stopped = out.stopped;
        return std::function<void()>([this, done, failed, cost, more, stopped] {
            checkpoint(done + failed == 1 ? QStringLiteral("Figura ridisegnata") : QStringLiteral("Figure ridisegnate"));
            loadSettings();
            refreshTree();
            emit filesChanged();
            const QString paid = cost > 0 ? QStringLiteral(" Costo: %1 $.").arg(words::dollars(cost)) : QString();
            if (stopped)
                say(QStringLiteral("Lavoro fermato. Figure inserite: %1.").arg(done) + paid);
            else if (done + failed > 1 || failed == 0)
                say((done == 1 ? QStringLiteral("Figura inserita.") : QStringLiteral("Figure inserite: %1.").arg(done))
                    + (failed > 0 ? QStringLiteral(" Non inserite: %1.").arg(failed) : QString()) + paid);
            if (more)                                  // aggiunte proprio mentre il lavoro chiudeva
                QTimer::singleShot(0, this, [this] {
                    if (!busy())
                        startFigureJob();
                });
        });
    });
}

int Workspace::unadoptedFigures() const { return hasProject() ? figures::unadopted(m_project, m_style) : 0; }

// Le figure scritte fuori da Converti entrano nel registro: il loro segno va nelle lezioni.
void Workspace::adoptFigures()
{
    if (!hasProject() || busy())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    const int n = figures::adopt(m_project, m_style);
    if (n == 0)
        return;
    checkpoint(QStringLiteral("Figure nel registro"));
    refreshTree();
    emit filesChanged();
}

// Rivedi figure mostra ogni figura com'è nella lezione e accanto il suo originale: si fanno qui, in un lavoro, quelle che
// mancano (una compilazione per figura). Una volta per codice: se una non compila non si ritenta finché non cambia.
void Workspace::renderFigures()
{
    if (!hasProject() || busy())
        return;
    QList<figures::Figure> todo;
    for (const figures::Figure &f : figures::all(m_project)) {
        if (figures::lessonOf(m_project, f.id).isEmpty())
            continue;
        const bool missing = figures::rendered(m_project, f.id).isEmpty()
                             || (!figures::origin(m_project, f).isEmpty() && figures::originalPath(m_project, f).isEmpty());
        const QString key = f.id + '\n' + figures::code(m_project, f.id);
        if (missing && !m_figuresTried.contains(key)) {
            m_figuresTried.insert(key);
            todo << f;
        }
    }
    if (todo.isEmpty())
        return;
    holdNext({});                                      // le rese stanno in build/
    startJob(QStringLiteral("Preparo le figure"), [this, todo, project = m_project](JobControl *control) {
        // più figure insieme, una per processore: ognuna è una compilazione a sé
        std::atomic<int> finished{0};
        const QString stopped = eachOne(control, 1, [&](qsizetype) { return QStringLiteral("%1 figure insieme").arg(todo.size()); }, [&](qsizetype) {
          parallelFor(int(todo.size()), [&](int i) {
            control->check();
            control->progress(double(finished++) / double(todo.size()), todo[i].id);
            figures::render(project, todo[i].id);
            if (!figures::origin(project, todo[i]).isEmpty()) {
                QString page;
                try {
                    page = figures::pageImage(project, todo[i], true);
                } catch (const std::exception &) {     // senza la pagina, l'originale si fa dal codice dell'autore
                    rethrowStops();
                }
                figures::original(project, todo[i], page);
            }
          });
        });
        return std::function<void()>([this, stopped] { jobDone({}, stopped.startsWith(QLatin1String("Lavoro fermato")) ? QString() : stopped.trimmed(), false); });
    });
}

// Rivedi dubbi: il disegno che contiene il passo di un dubbio, composto da solo, in un lavoro breve (una compilazione).
// Una volta per codice: se non compila resta il codice.
void Workspace::renderDrawing(const QString &lesson, int line)
{
    if (!hasProject() || busy() || line <= 0)
        return;
    const QString key = lesson + '\n' + figures::drawingCode(m_project, lesson, line);
    if (m_figuresTried.contains(key))
        return;
    m_figuresTried.insert(key);
    holdNext({});                                      // la resa sta in build/
    startJob(QStringLiteral("Preparo la figura"), [this, lesson, line, project = m_project](JobControl *control) {
        control->check();
        figures::drawingAt(project, lesson, line, true);
        for (const review::Doubt &d : review::doubts(project, lesson))   // e le letture dei dubbi su quel disegno
            if (d.line > 0 && d.code && d.parts.isEmpty() && figures::drawingCode(project, lesson, d.line) == figures::drawingCode(project, lesson, line))
                for (const review::Reading &r : d.readings) {
                    control->check();
                    figures::drawingAt(project, lesson, d.line, true, d.latex, r.latex);
                }
        return std::function<void()>([this, lesson] {
            jobDone({}, {}, false);
            emit lessonTouched(lesson);
        });
    });
}

void Workspace::acceptFigure(const QString &id, bool accepted)
{
    if (!hasProject())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    figures::decide(m_project, id, accepted);
    checkpoint(accepted ? QStringLiteral("Figura accettata") : QStringLiteral("Figura riaperta"));
    refreshLesson(figures::lessonOf(m_project, id));
}

// Accetta (o riapre) tutte le figure di una lezione; con la lezione vuota, tutte quelle del progetto.
void Workspace::acceptAllFigures(const QString &lesson, bool accepted, bool authorOnly)
{
    if (!hasProject())
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    for (const figures::Figure &f : figures::all(m_project)) {
        const QString in = figures::lessonOf(m_project, f.id);
        if (!in.isEmpty() && (lesson.isEmpty() || in == lesson) && (f.decision == "accettata") != accepted
            && (!authorOnly || (figures::origin(m_project, f).isEmpty() && figures::fromAuthor(m_project, f.id, in))))
            figures::decide(m_project, f.id, accepted);
    }
    checkpoint(accepted ? (authorOnly ? QStringLiteral("Figure dell'autore accettate") : QStringLiteral("Figure accettate"))
                        : QStringLiteral("Figure riaperte"));
    refreshTree();
}

// Disegno o ritaglio, per una figura che viene da una fonte: si torna all'ultimo disegno senza rifarlo.
// una figura si può toccare senza altri lavori, o mentre si ridisegnano le altre
bool Workspace::figureFree(const QString &id) const
{
    if (!busy())
        return true;
    return drawingFigures() && !m_figureQueue.drawing(id);
}

void Workspace::useDrawing(const QString &id)
{
    if (!hasProject() || !figureFree(id))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    const QString error = figures::useDrawing(m_project, id);
    if (!error.isEmpty())
        return say(error);
    checkpoint(QStringLiteral("Figura: di nuovo il disegno"));
    m_selfUntil = QDateTime::currentMSecsSinceEpoch() + 600;
    refreshLesson(figures::lessonOf(m_project, id));
    emit lessonTouched(figures::lessonOf(m_project, id));
}

// Il ritaglio scelto a mano: riquadro e cancellino (in frazioni della pagina), poi si ritaglia di nuovo.
void Workspace::cropFigure(const QString &id, const QVariantList &box, const QVariantList &erase)
{
    if (!hasProject() || !figureFree(id))
        return;
    figures::Figure f = figures::find(m_project, id);
    if (f.id.isEmpty() || box.size() != 4)
        return;
    f.box.clear();
    for (const QVariant &v : box)
        f.box << v.toDouble();
    f.erase.clear();
    for (const QVariant &z : erase) {
        const QVariantList zone = z.toList();
        if (zone.size() == 4)
            f.erase << QList<double>{zone[0].toDouble(), zone[1].toDouble(), zone[2].toDouble(), zone[3].toDouble()};
    }
    f.boxChosen = true;
    figures::save(m_project, f);
    redoFigure(id, "ritaglia");
}

QVariantList Workspace::errorLessons() const
{
    QVariantList out;
    if (!hasProject())
        return out;
    for (const Lesson &lesson : m_project.lessons())
        if (m_states.value(lesson.file) == "bad")
            out << QVariantMap{{"file", lesson.file}, {"number", lesson.number},
                               {"errors", m_details.value(lesson.file).section(' ', 0, 0).toInt()}, {"detail", m_details.value(lesson.file)}};
    return out;
}

void Workspace::fixAll(const QString &only, bool errorsOnly)
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (limited(QStringLiteral("Sistemo errori e righe"), [this, only, errorsOnly] { fixAll(only, errorsOnly); }, "righe:" + only))
        return;
    // le lezioni con errori o righe fuori misura nell'ultima compilazione; quelle fatte si saltano
    QStringList lessons;
    for (const QString &file : m_project.inputs())
        if ((only.isEmpty() || file == only) && (m_states.value(file) == "bad" || (!errorsOnly && m_states.value(file) == "warn")) && !m_details.value(file).isEmpty())
            lessons << file;
    if (lessons.isEmpty())
        return say(QStringLiteral("Non c'è niente da sistemare."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    holdNext(lessons);
    startJob(QStringLiteral("Sistemo errori e righe"), [this, lessons, project = m_project, settings = m_settings](JobControl *control) {
        Model model(settings.quality, project.root(), control);
        int errors = 0, rows = 0, errorsLeft = 0, rowsLeft = 0;
        QStringList small;
        // più lezioni insieme (fix::lessons); l'avanzamento a ogni lezione finita
        std::atomic<int> finished{0};
        const QString failure = eachOne(control, 1, [&](qsizetype) { return QStringLiteral("%1 lezioni insieme").arg(lessons.size()); }, [&](qsizetype) {
            const QList<fix::Result> results = fix::lessons(project, settings, model, lessons, control, [&](int i, const fix::Result &) {
                control->progress(double(++finished) / double(lessons.size()), QFileInfo(lessons[i]).fileName());
            });
            for (const fix::Result &r : results) {
                errors += r.errorsBefore - r.errorsAfter;
                rows += r.rowsBefore - r.rowsAfter;
                errorsLeft += r.errorsAfter;
                rowsLeft += r.rowsAfter;
                small += r.small;
            }
        });
        const double cost = model.cost();
        return std::function<void()>([=, this] {
            QString text = QStringLiteral("Sistemati %1 e %2").arg(plural(errors, "errore", "errori"), plural(rows, "riga fuori misura", "righe fuori misura"));
            if (errorsLeft + rowsLeft > 0)
                text += QStringLiteral("; restano %1 e %2").arg(plural(errorsLeft, "errore", "errori"), plural(rowsLeft, "riga", "righe"));
            text += QStringLiteral(". Costo: %1 $.").arg(words::dollars(cost));
            if (!small.isEmpty())
                text += QStringLiteral(" Ridotti molto, con le scritte piccole: %1. Conviene ridisegnarli più stretti («Ridisegna» in Rivedi figure).").arg(small.join(", "));
            jobDone(QStringLiteral("Errori e righe sistemati"), failure + text);
            m_compiler.compileDocument();
        });
    });
}

void Workspace::paginate()
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    QStringList lessons;
    for (const QString &file : m_project.inputs())
        if (QFileInfo::exists(m_project.path(file)) && layout::needed(m_project, file))
            lessons << file;
    if (lessons.isEmpty())
        return say(QStringLiteral("Niente di nuovo da impaginare."));
    paginateLessons(lessons, QStringLiteral("Impagino"));
}

// «Impagina di nuovo» su una lezione cambiata dopo l'ultima impaginazione: dal punto cambiato in giù (ciò che sta sopra
// resta deciso).
void Workspace::paginateLesson(const QString &file)
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (!layout::needed(m_project, file))
        return say(QStringLiteral("Niente di nuovo da impaginare."));
    paginateLessons({file}, QStringLiteral("Impagino %1").arg(QFileInfo(file).fileName()));
}

void Workspace::repaginateLesson(const QString &file)
{
    if (!hasProject() || !QFileInfo::exists(m_project.path(file)))
        return;
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    layout::reset(m_project, file);
    checkpoint(QStringLiteral("Impaginazione tolta: %1").arg(QFileInfo(file).fileName()));   // ⌘Z rimette le mosse com'erano
    refreshTree();                                     // la revisione non mostra più le mosse tolte (e le loro pagine)
    emit filesChanged();
    paginateLessons({file}, QStringLiteral("Rifaccio l'impaginazione di %1").arg(QFileInfo(file).fileName()));
}

// Le pagine in piccolo del «dopo» sono sempre quelle della lezione com'è: se è cambiata (a mano, con la cronologia) si
// rifanno, compilando la lezione una volta. La lezione non si tocca. Una volta per testo: se non compila non si ritenta
// finché non cambia ancora.
void Workspace::refreshShots()
{
    if (!hasProject() || busy())
        return;
    QList<QPair<QString, QStringList>> work;
    for (const QString &file : m_project.inputs()) {
        if (!QFileInfo::exists(m_project.path(file)))
            continue;
        const QStringList blocks = layout::oldShots(m_project, file);
        const QByteArray hash = files::sha1(files::read(m_project.path(file)).toUtf8());
        if (blocks.isEmpty() || m_shotsTried.value(file) == hash)
            continue;
        m_shotsTried.insert(file, hash);
        work << qMakePair(file, blocks);
    }
    if (work.isEmpty())
        return;
    holdNext({});                                      // le pagine in piccolo stanno in build/: la lezione non si tocca
    startJob(QStringLiteral("Rifaccio le pagine in piccolo"), [this, work, project = m_project, style = m_style](JobControl *control) {
        const QString stopped = eachOne(control, work.size(), [&](qsizetype i) { return QFileInfo(work[i].first).fileName(); },
                                        [&](qsizetype i) { layout::retake(project, style, work[i].first, work[i].second, control); });
        return std::function<void()>([this, stopped] { jobDone({}, stopped.startsWith(QLatin1String("Lavoro fermato")) ? QString() : stopped.trimmed(), false); });
    });
}

void Workspace::paginateLessons(const QStringList &lessons, const QString &title)
{
    checkpoint(QStringLiteral("Modifiche a mano"));
    holdNext(lessons);
    startJob(title, [this, lessons, project = m_project, style = m_style](JobControl *control) {
        int done = 0, proposed = 0;
        QStringList failed;
        // più lezioni insieme, una per processore (layout::lessons); l'avanzamento a ogni lezione finita
        std::atomic<int> finished{0};
        const QString stopped = eachOne(control, 1, [&](qsizetype) { return QStringLiteral("%1 lezioni insieme").arg(lessons.size()); }, [&](qsizetype) {
            const QList<layout::Result> results = layout::lessons(project, style, lessons, control, [&](int i, const layout::Result &) {
                control->progress(double(++finished) / double(lessons.size()), QFileInfo(lessons[i]).fileName());
            });
            for (qsizetype i = 0; i < results.size(); ++i) {
                done += results[i].done;
                proposed += results[i].proposed;
                if (!results[i].failure.isEmpty())
                    failed << QFileInfo(lessons[i]).fileName();
            }
        });
        return std::function<void()>([=, this] {
            QString text = stopped + QStringLiteral("Impaginazione: %1, %2 da rivedere.").arg(plural(done, "mossa fatta", "mosse fatte")).arg(proposed);
            if (!failed.isEmpty())
                text += QStringLiteral(" Non impaginate perché hanno errori: %1.").arg(failed.join(", "));
            jobDone(QStringLiteral("Impaginazione"), text);
            if (done > 0)
                m_compiler.compileDocument();
        });
    });
}

namespace {
QVariantList shotList(const Project &project, const layout::Move &m, const QString &which)
{
    QVariantList out;
    for (const layout::Shot &shot : layout::shots(project, m.lesson, m.block, which)) {
        QVariantList rects;
        for (const QRectF &r : shot.rects)
            rects << QVariantMap{{"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()}};
        // l'ora del file: una pagina rifatta ha lo stesso nome, e la finestra deve accorgersi che è cambiata
        out << QVariantMap{{"path", shot.path}, {"rects", rects}, {"page", shot.page}};
    }
    return out;
}
}

namespace {
// Com'erano la lezione e le sue mosse prima di una modifica a mano applicata: «annulla la scelta» le rimette.
QString manualFile(const Project &project, const QString &lesson, const QString &block)
{
    return project.path(QStringLiteral("build/impaginazione/%1/%2-prima-della-modifica.json").arg(QFileInfo(lesson).completeBaseName(), block));
}
}

void Workspace::keepManual(const QString &lesson, const QString &block, const QString &text, const QString &entry)
{
    if (!hasProject())
        return;
    files::writeObject(manualFile(m_project, lesson, block), QJsonObject{{"testo", text}, {"mosse", entry}, {"applicata", layout::written(files::read(m_project.path(lesson)))}});
}

QVariantList Workspace::layoutItems(const QString &only) const
{
    QVariantList out;
    if (!hasProject())
        return out;
    const QStringList order = m_project.inputs();
    for (const Lesson &lesson : m_project.lessons()) {
        if (!only.isEmpty() && lesson.file != only)        // una lezione sola: dopo una decisione
            continue;
        const QList<layout::Move> moves = layout::moves(m_project, lesson.file);
        // una lezione che compila pulita e non è ancora impaginata (o è cambiata dopo) è da impaginare: lo si dice
        const bool todo = m_states.value(lesson.file) == "good" && layout::needed(m_project, lesson.file);
        if (moves.isEmpty() && !todo)
            continue;
        out << QVariantMap{{"type", "lesson"}, {"lesson", lesson.file},
                           {"title", numbered(order, lesson.file, lesson.title)}};
        if (todo)
            out << QVariantMap{{"type", "todo"}, {"lesson", lesson.file}, {"fresh", !layout::known(m_project, lesson.file)}};
        // la lezione è cambiata da quando è stata misurata: le mosse dal punto cambiato in giù guardavano una pagina che non
        // c'è più. Restano visibili, «da rifare», senza pagine in piccolo, finché la rimpaginazione non le rifà.
        QHash<QString, QString> nameOfBlock;           // il nome di ogni blocco, per la scheda (R11)
        for (const blocks::Block &b : blocks::parse(files::read(m_project.path(lesson.file)), m_style.units()))
            nameOfBlock.insert(b.id, layout::blockName(m_style, b.kind, b.title));
        const QStringList stale = layout::changedBlocks(m_project, lesson.file);
        const QStringList oldShots = layout::oldShots(m_project, lesson.file);   // le pagine del dopo non sono più vere
        QList<layout::Move> ordered;                   // in ordine di documento: l'ordine conta
        QList<layout::Move> staleMoves;
        for (const layout::Move &m : moves)
            (stale.contains(m.block) ? staleMoves : ordered) << m;
        std::stable_sort(ordered.begin(), ordered.end(), [](const layout::Move &a, const layout::Move &b) { return a.line < b.line; });
        std::stable_sort(staleMoves.begin(), staleMoves.end(), [](const layout::Move &a, const layout::Move &b) { return a.line < b.line; });
        // l'ordine: la mossa attuale è la prima ancora da rivedere; quelle prima sono chiuse (non si toccano più, se non
        // annullando le scelte a ritroso), quelle dopo aspettano
        const QStringList openStates{"fatta", "proposta", "segnalata", "a_mano", "agente"};
        qsizetype now = ordered.size();
        for (qsizetype i = ordered.size() - 1; i >= 0; --i)
            if (openStates.contains(ordered[i].state))
                now = i;
        qsizetype index = -1;
        for (const layout::Move &m : ordered) {
            ++index;
            const QString role = index < now ? QStringLiteral("chiusa") : index == now ? QStringLiteral("attuale") : QStringLiteral("attesa");
            const bool locked = role != "attuale";
            // «annulla la scelta»: sull'ultima mossa decisa, quella subito prima dell'attuale (o l'ultima se sono tutte decise)
            const QString undo = index == now - 1 ? m.block : QString();
            out << QVariantMap{{"type", "move"}, {"lesson", m.lesson}, {"block", m.block}, {"name", nameOfBlock.value(m.block)}, {"what", m.what}, {"state", m.state}, {"open", m.pending()}, {"locked", locked}, {"role", role}, {"undo", undo}, {"origin", m.origin}, {"same", m.same},
                               {"byHand", QFileInfo::exists(manualFile(m_project, m.lesson, m.block))},
                               {"hole", qRound(m.hole * 100)}, {"line", m.line},
                               {"before", shotList(m_project, m, "prima")}, {"after", oldShots.contains(m.block) ? QVariantList() : shotList(m_project, m, "dopo")},
                               {"oldShots", oldShots.contains(m.block)}};
        }
        for (const layout::Move &m : std::as_const(staleMoves))
            out << QVariantMap{{"type", "move"}, {"lesson", m.lesson}, {"block", m.block}, {"name", nameOfBlock.value(m.block)}, {"what", m.what}, {"state", m.state}, {"open", m.pending()}, {"locked", true}, {"role", "rifare"}, {"undo", QString()}, {"origin", m.origin}, {"same", false},
                               {"byHand", false}, {"hole", qRound(m.hole * 100)}, {"line", m.line}, {"before", QVariantList()}, {"after", QVariantList()}};
    }
    return out;
}

// L'ordine conta: le mosse non ancora decise che vengono dopo un blocco si tolgono e si ricalcolano.
void Workspace::redoFollowing(const QString &lesson, const QString &block, bool retake)
{
    // il seguito si rimpagina se aveva mosse non decise, o se la lezione è cambiata da quando è stata misurata (una
    // modifica a mano applicata): ciò che la modifica ha spostato più sotto va guardato di nuovo
    const bool following = layout::dropAfter(m_project, lesson, block, retake) > 0 || layout::needed(m_project, lesson);
    if (!following && !retake)
        return;
    refreshTree();
    emit filesChanged();
    if (jobRunning())
        return say(QStringLiteral("Il seguito della lezione va rimpaginato: «Impagina ciò che è nuovo» quando il lavoro in corso finisce."));
    holdNext(following ? QStringList{lesson} : QStringList{});
    startJob(following ? QStringLiteral("Rimpagino il seguito") : QStringLiteral("Rifaccio le pagine in piccolo"),
             [this, lesson, block, following, retake, project = m_project, style = m_style](JobControl *control) {
        layout::Result r;
        const QString stopped = eachOne(control, 1, [&](qsizetype) { return QFileInfo(lesson).fileName(); }, [&](qsizetype) {
            if (retake)                                // sistemata a mano: com'è venuta si vede dalla lezione com'è adesso
                layout::retake(project, style, lesson, block, control);
            if (following)
                r = layout::lesson(project, style, lesson, control);
        });
        return std::function<void()>([this, r, following, stopped] {
            const QString text = !stopped.isEmpty() ? stopped.trimmed() : !r.failure.isEmpty() ? r.failure
                                 : QStringLiteral("Seguito rimpaginato: %1 mosse fatte, %2 da rivedere.").arg(r.done).arg(r.proposed);
            jobDone(following ? QStringLiteral("Impaginazione del seguito") : QString(), following || !stopped.isEmpty() ? text : QString());
            m_compiler.compileDocument();
        });
    });
}

// Annulla la scelta su una mossa: torna com'era quando il programma l'ha lasciata, e ciò che segue si ricalcola.
void Workspace::reopenMove(const QString &lesson, const QString &block)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    const QString textBefore = files::read(m_project.path(lesson));
    // una mossa sistemata a mano: la lezione e le sue mosse tornano com'erano prima della modifica
    const QString kept = manualFile(m_project, lesson, block);
    const QJsonObject saved = files::readObject(kept);
    QFile::remove(kept);
    // solo se, a parte le mosse, la lezione è ancora quella della modifica: ciò che è stato scritto dopo non si butta
    if (saved.contains("testo") && saved.value("applicata").toString() != layout::written(textBefore)) {
        say(QStringLiteral("La lezione è cambiata dopo la modifica a mano: annullo la scelta, il testo resta com'è."));
    } else if (saved.contains("testo")) {
        files::write(m_project.path(lesson), saved.value("testo").toString());
        layout::setEntry(m_project, lesson, saved.value("mosse").toString());
        decided(lesson, QStringLiteral("Modifica a mano annullata"), {});
        say(QStringLiteral("Modifica a mano annullata: la lezione è tornata com'era."));
        if (!jobRunning())
            m_compiler.compileDocument();
        return;
    }
    decided(lesson, QStringLiteral("Scelta annullata"), layout::reopen(m_project, lesson, block));
    if (files::read(m_project.path(lesson)) != textBefore)
        redoFollowing(lesson, block);
}

void Workspace::decideMove(const QString &lesson, const QString &block, const QString &state, bool redo)
{
    // si decide anche mentre un lavoro gira, purché non stia lavorando proprio su questa lezione
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    QString what;
    for (const layout::Move &m : layout::moves(m_project, lesson))
        if (m.block == block)
            what = m.what;
    const QString textBefore = files::read(m_project.path(lesson));
    decided(lesson, state == "accettata" ? QStringLiteral("Mossa accettata") : state == "lasciata" ? QStringLiteral("Mossa lasciata com'era")
                    : state == "risolta" ? QStringLiteral("Impaginazione risolta") : QStringLiteral("Impaginazione: scelta cambiata"),
            layout::decide(m_project, lesson, block, state));
    // l'ordine conta: se la lezione è cambiata, le mosse non ancora decise che vengono dopo si ricalcolano
    if (redo && (state == "risolta" || files::read(m_project.path(lesson)) != textBefore))
        redoFollowing(lesson, block, state == "risolta");
    if (state == "agente")                             // se ne occupa un agente di Texfix, come un lavoro (non nella chat)
        layoutToAgent(lesson, block, what);
}

void Workspace::layoutToAgent(const QString &lesson, const QString &block, const QString &what)
{
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso: la mossa resta all'agente, rimandala quando ha finito."));
    const QString title = QStringLiteral("Impaginazione di %1 all'agente").arg(QFileInfo(lesson).completeBaseName());
    if (limited(title, [this, lesson, block, what] { layoutToAgent(lesson, block, what); }, "impagina-agente:" + lesson + block))
        return;
    const QString task = prompts::layoutTask(lesson, block, what);
    checkpoint(QStringLiteral("Modifiche a mano"));
    holdNext({lesson});
    startJob(title, [this, lesson, task, title, project = m_project, settings = m_settings, style = m_style](JobControl *control) {
        const worker::Result r = worker::run(project, settings, style, task, title, control);
        return std::function<void()>([this, r, lesson, title] {
            checkpoint(title);
            refreshTree();
            emit filesChanged();
            say(r.ok ? QStringLiteral("%1: fatto. %2").arg(title, r.text.section('\n', 0, 0))
                     : r.paused || r.limited ? QStringLiteral("%1: fermato.").arg(title)
                     : QStringLiteral("%1: non riuscito (%2).").arg(title, r.failure));
            if (r.ok)
                compileFile(lesson);
        });
    });
}

void Workspace::correctDoubt(const QString &lesson, const QString &id)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Dubbio da correggere a mano"), review::startCorrection(m_project, lesson, id));
}

void Workspace::confirmDoubt(const QString &lesson, const QString &id)
{
    if (refuseHeld(lesson))
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    decided(lesson, QStringLiteral("Dubbio confermato"), review::confirm(m_project, lesson, id));
}

void Workspace::addProjectRule(const QString &rule)
{
    if (rule.trimmed().isEmpty())
        return;
    setProjectRules(m_settings.profile.extra + QStringList{rule.trimmed()});
    say(QStringLiteral("Regola del progetto aggiunta."));
}

void Workspace::decideDoubts(const QString &lesson, const QStringList &ids)
{
    if (busy())
        return say(QStringLiteral("C'è già un lavoro in corso."));
    if (limited(QStringLiteral("Il modello decide i dubbi"), [this, lesson, ids] { decideDoubts(lesson, ids); }, "dubbi:" + lesson))
        return;
    // tutti: quelli ancora da decidere; se non ce n'è, quelli che ha deciso il modello e aspettano la conferma (si rifanno)
    QStringList todo = ids;
    const QList<review::Doubt> all = todo.isEmpty() ? review::doubts(m_project, lesson) : QList<review::Doubt>{};
    for (const review::Doubt &d : all)
        if (d.open && !d.pending)
            todo << d.id;
    if (todo.isEmpty())
        for (const review::Doubt &d : all)
            if (d.pending && d.how == "modello")
                todo << d.id;
    if (todo.isEmpty())
        return say(QStringLiteral("Non ci sono dubbi da far decidere."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    holdNext({lesson});
    startJob(QStringLiteral("Il modello decide i dubbi"), [this, lesson, todo, project = m_project, settings = m_settings](JobControl *control) {
        Model model(settings.quality, project.root(), control);
        int done = 0;
        QStringList failed;
        const QString stopped = eachOne(control, todo.size(), [&](qsizetype i) { return QStringLiteral("dubbio %1 di %2").arg(i + 1).arg(todo.size()); },
                                        [&](qsizetype i) {
            try {
                const QString error = review::decide(project, settings, model, lesson, todo[i]);   // una chiamata per dubbio
                error.isEmpty() ? void(++done) : void(failed << error);
            } catch (const std::exception &e) {
                rethrowStops();
                failed << QString::fromUtf8(e.what());
            }
        });
        const double cost = model.cost();
        QStringList unique = failed;                   // il perché, una volta sola
        unique.removeDuplicates();
        const QString reasons = unique.join(' ');
        return std::function<void()>([=, this] {
            jobDone(QStringLiteral("Dubbi decisi dal modello"),
                    stopped + QStringLiteral("Il modello ha deciso %1: aspettano la tua conferma. Costo: %2 $.%3")
                                  .arg(plural(done, "dubbio", "dubbi"), words::dollars(cost),
                                       failed.isEmpty() ? QString() : QStringLiteral(" Non decisi: %1. %2").arg(failed.size()).arg(reasons)));
        });
    });
}

QVariantMap Workspace::moveSpot(const QString &lesson, const QString &block) const
{
    int line = 0;
    QString sign;
    for (const layout::Move &m : layout::moves(m_project, lesson))
        if (m.block == block) {
            line = m.line;
            sign = m.sign.trimmed();
        }
    // la riga della mossa nella lezione, se c'è: attorno al blocco
    const QStringList lines = files::read(m_project.path(lesson)).split('\n');
    int end = line;
    while (end < lines.size() && !blocks::markerOf(lines[end]))
        ++end;
    for (int i = qMax(0, line - 11); i < end && i < lines.size(); ++i)
        if (!sign.isEmpty() && lines[i].trimmed() == sign)
            return {{"line", i + 1}, {"present", true}, {"movable", true}};
    return {{"line", qMax(1, line)}, {"present", false}, {"movable", !sign.isEmpty()}};
}

void Workspace::resetLayout()
{
    if (!hasProject())
        return;
    if (busy())
        return say(QStringLiteral("Aspetta la fine del lavoro in corso."));
    checkpoint(QStringLiteral("Modifiche a mano"));
    int n = 0, lessons = 0;
    for (const QString &file : m_project.inputs()) {
        n += layout::reset(m_project, file);
        ++lessons;
    }
    checkpoint(QStringLiteral("Impaginazioni eliminate"));
    refreshTree();
    emit filesChanged();
    say(QStringLiteral("Impaginazioni eliminate (%1): %2 da rifare con «Impagina ciò che è nuovo».").arg(n).arg(plural(lessons, "lezione", "lezioni")));
    m_compiler.compileDocument();
}

void Workspace::acceptRest(const QString &lesson)
{
    if (refuseHeld(lesson))
        return;
    if (!hasProject() || m_agentRunning)
        return;
    checkpoint(QStringLiteral("Modifiche a mano"));
    int n = 0;
    const QStringList stale = layout::changedBlocks(m_project, lesson);      // da rifare: non si accettano
    for (const layout::Move &m : layout::moves(m_project, lesson))
        if (m.state == "fatta" && !stale.contains(m.block) && layout::decide(m_project, lesson, m.block, "accettata").isEmpty())
            ++n;                                       // la riga c'è già: accettare non cambia la lezione
    checkpoint(QStringLiteral("Mosse accettate"));
    refreshTree();
    emit filesChanged();
    say(n == 1 ? QStringLiteral("Una mossa accettata.") : QStringLiteral("%1 mosse accettate.").arg(n));
}

QString Workspace::layoutEntry(const QString &lesson) const { return hasProject() ? layout::entryOf(m_project, lesson) : QString(); }

void Workspace::restoreManual(const QString &lesson, const QString &text, const QString &entry)
{
    if (!hasProject())
        return;
    files::write(m_project.path(lesson), text);
    layout::setEntry(m_project, lesson, entry);
    refreshTree();
    emit filesChanged();
}
