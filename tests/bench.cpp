// Le misure: quanto costa ciò che l'interfaccia rifà spesso, su un progetto finto ma grande (30 lezioni di 400 righe,
// con dubbi, aggiunte, figure e mosse). I tempi non devono peggiorare: `texfix_bench` li confronta con quelli di
// riferimento in tests/misure.txt ed esce con 1 se uno supera il doppio del riferimento più 5 ms.
//   build/Release/texfix_bench            misura e confronta
//   build/Release/texfix_bench --scrivi   misura e riscrive i tempi di riferimento
//   build/Release/texfix_bench --progetto CARTELLA   scrive lì il progetto finto ed esce (per provare le revisioni con i gesti)
//   build/Release/texfix_bench --impagina CARTELLA [LEZIONE…]   impagina da capo le lezioni di un progetto (una copia di prova!)
//                                                    e dice quanto ci mette: tempo, compilazioni, domande a SyncTeX
//   build/Release/texfix_bench --sistema CARTELLA [LEZIONE…]   «Risolvi tutto» sulle lezioni (una copia!), con il modello di
//                                                    TEXFIX_CLAUDE: tempo, compilazioni, costo, avvisi prima e dopo;
//                                                    i passi sull'errore standard, le chiamate in build/lavori/sistema
//   build/Release/texfix_bench --figure CARTELLA      rifà le rese di tutte le figure di un progetto (una copia!), come «Preparo le
//                                             figure», e dice quanto ci mette
#include "core/Blocks.h"
#include <QSet>
#include <atomic>
#include <QDir>
#include "core/Job.h"
#include "core/Figures.h"
#include "core/Files.h"
#include "core/Fix.h"
#include "core/History.h"
#include "core/Layout.h"
#include "core/Project.h"
#include "core/Review.h"
#include "core/Settings.h"
#include "core/Sources.h"
#include "core/Course.h"
#include "core/Compiler.h"
#include "core/SyncTex.h"
#include "core/Snippets.h"
#include "core/Style.h"
#include "core/StyleSwitch.h"
#include "core/TexLog.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>

#include <functional>

using namespace tx;

static double median(const std::function<void()> &work, int runs = 7)
{
    QList<double> times;
    for (int i = 0; i < runs; ++i) {
        QElapsedTimer timer;
        timer.start();
        work();
        times << timer.nsecsElapsed() / 1e6;
    }
    std::sort(times.begin(), times.end());
    return times[times.size() / 2];
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);
    // le risposte di SyncTeX dentro il motore contro quelle del programma, per ogni riga di alcune lezioni compilate
    if (const qsizetype at = app.arguments().indexOf("--confronta-synctex"); at > 0 && at + 1 < app.arguments().size()) {
        const Project p(app.arguments()[at + 1]);
        int lines = 0, differ = 0;
        QElapsedTimer inside, program;
        for (const QString &lesson : app.arguments().mid(at + 2)) {
            const QString pdf = Compiler::pdfOf(p, lesson);
            const int n = int(files::read(p.path(lesson)).count('\n')) + 1;
            for (int line = 1; line <= n; ++line) {
                inside.start();
                const QList<synctex::Spot> a = synctex::allToPdf(p.root(), pdf, lesson, line);
                const qint64 ta = inside.nsecsElapsed();
                program.start();
                const QList<synctex::Spot> b = synctex::programToPdf(p.root(), pdf, lesson, line);
                const qint64 tb = program.nsecsElapsed();
                static qint64 sa = 0, sb = 0;
                sa += ta;
                sb += tb;
                ++lines;
                bool same = a.size() == b.size();
                for (qsizetype k = 0; same && k < a.size(); ++k)
                    same = a[k].page == b[k].page && qAbs(a[k].x - b[k].x) < 0.01 && qAbs(a[k].y - b[k].y) < 0.01 && qAbs(a[k].height - b[k].height) < 0.01;
                if (!same && ++differ <= 5)
                    out << lesson << ":" << line << " dentro " << a.size() << " programma " << b.size() << "\n";
                if (line == n)
                    out << lesson << QStringLiteral(": dentro %1 ms, programma %2 ms in tutto\n").arg(sa / 1e6, 0, 'f', 1).arg(sb / 1e6, 0, 'f', 1);
            }
        }
        out << lines << " righe, " << differ << " diverse\n";
        return differ ? 1 : 0;
    }
    // i disegni composti cambiano solo i segni di SyncTeX dentro i disegni: per ogni riga di testo, ciò che c'era senza e
    // non c'è con deve stare dove sta un segno di una riga di un disegno (le scritte del disegno attribuite al testo)
    if (const qsizetype at = app.arguments().indexOf("--confronta-disegni"); at > 0 && at + 1 < app.arguments().size()) {
        const Project p(app.arguments()[at + 1]);
        QStringList lessons = app.arguments().mid(at + 2);
        if (lessons.isEmpty())
            for (const Lesson &l : p.lessons())
                lessons << l.file;
        int lines = 0, wrong = 0, spurious = 0;
        for (const QString &lesson : lessons) {
            const QStringList text = files::read(p.path(lesson)).split('\n');
            const QList<int> depth = snippets::drawingDepths(text);
            auto key = [](const synctex::Spot &s) { return QStringLiteral("%1 %2 %3").arg(s.page).arg(s.x, 0, 'f', 2).arg(s.y, 0, 'f', 2); };
            auto take = [&](bool drawings) {
                qputenv("TEXFIX_DISEGNI", drawings ? "si" : "no");
                const BuildResult built = Compiler::compileSync(p, lesson);
                const QString pdf = Compiler::pdfOf(p, lesson), keep = pdf + (drawings ? ".con.pdf" : ".senza.pdf");
                QFile::remove(keep);
                QFile::copy(pdf, keep);
                QFile::remove(keep.chopped(4) + ".synctex.gz");
                QFile::copy(pdf.chopped(4) + ".synctex.gz", keep.chopped(4) + ".synctex.gz");
                QList<QSet<QString>> out;
                for (int line = 1; line <= text.size(); ++line) {
                    QSet<QString> spots;
                    for (const synctex::Spot &s : synctex::allToPdf(p.root(), keep, lesson, line))
                        spots.insert(key(s));
                    out << spots;
                }
                return out;
            };
            const QList<QSet<QString>> without = take(false), with = take(true);
            QSet<QString> pictures;                    // i segni delle righe dei disegni, senza
            for (int i = 0; i < text.size(); ++i)
                if (depth[i] > 0 || depth[i + 1] > 0)
                    pictures += without[i];
            for (int i = 0; i < text.size(); ++i) {
                if (depth[i] > 0 || depth[i + 1] > 0)
                    continue;
                ++lines;
                const QSet<QString> gone = without[i] - with[i], added = with[i] - without[i];
                for (const QString &g : gone)
                    (pictures.contains(g) ? spurious : wrong) += 1;
                if (!added.isEmpty() || std::any_of(gone.cbegin(), gone.cend(), [&](const QString &g) { return !pictures.contains(g); })) {
                    if (wrong + added.size() <= 6 + 0)
                        out << lesson << ":" << i + 1 << " in più " << added.size() << ", tolti fuori dai disegni " << (gone - pictures).size() << "\n";
                    wrong += int(added.size());
                }
            }
        }
        qunsetenv("TEXFIX_DISEGNI");
        out << lines << " righe di testo; segni tolti perché stavano in un disegno: " << spurious << "; altre differenze: " << wrong << "\n";
        return wrong ? 1 : 0;
    }
    if (const qsizetype at = app.arguments().indexOf("--figure"); at > 0 && at + 1 < app.arguments().size()) {
        const Project p(app.arguments()[at + 1]);
        QList<figures::Figure> todo;
        for (const figures::Figure &f : figures::all(p))
            if (!figures::lessonOf(p, f.id).isEmpty())
                todo << f;
        QDir(p.path("build/lavori/figure")).removeRecursively();
        QElapsedTimer all;
        all.start();
        std::atomic<int> made{0};
        parallelFor(int(todo.size()), [&](int i) { made += figures::render(p, todo[i].id) ? 1 : 0; });
        out << QStringLiteral("%1 figure in %2 s, %3 rese\n").arg(todo.size()).arg(all.elapsed() / 1000.0, 0, 'f', 1).arg(made.load());
        return 0;
    }
    if (const qsizetype at = app.arguments().indexOf("--impagina"); at > 0 && at + 1 < app.arguments().size()) {
        const Project p(app.arguments()[at + 1]);
        if (!p.isValid())
            return 2;
        QStringList lessons = app.arguments().mid(at + 2);
        if (lessons.isEmpty())
            for (const Lesson &l : p.lessons())
                lessons << l.file;
        const Style style = styleswitch::current(p);
        QElapsedTimer all;
        all.start();
        const layout::Stats before = layout::stats();
        const QList<layout::Result> results = layout::lessons(p, style, lessons, nullptr);
        const layout::Stats after = layout::stats();
        int done = 0, proposed = 0;
        for (const layout::Result &r : results) {
            done += r.done;
            proposed += r.proposed;
        }
        out << QStringLiteral("%1 lezioni in %2 s: %3 mosse fatte, %4 da rivedere; %5 compilazioni (%6 rifatte davvero), %7 domande a SyncTeX\n")
                   .arg(lessons.size()).arg(all.elapsed() / 1000.0, 0, 'f', 1).arg(done).arg(proposed)
                   .arg(after.compiles - before.compiles).arg(after.realCompiles - before.realCompiles).arg(after.syncQueries - before.syncQueries);
        return 0;
    }
    if (const qsizetype at = app.arguments().indexOf("--sistema"); at > 0 && at + 1 < app.arguments().size()) {
        const Project p(app.arguments()[at + 1]);
        if (!p.isValid())
            return 2;
        const Settings settings = Settings::load(p);
        QStringList lessons = app.arguments().mid(at + 2);
        if (lessons.isEmpty())
            for (const Lesson &l : p.lessons())
                lessons << l.file;
        JobControl control;
        control.records = p.root() + "/build/lavori/sistema";
        QDir().mkpath(control.records);
        control.onLog = [](const QString &line) { QTextStream(stderr) << line << "\n"; };
        control.onEvent = [](const QJsonObject &e) {
            if (e.value("tipo").toString() == "passo" && e.contains("esito"))
                QTextStream(stderr) << "  " << e.value("cantiere").toString() << ": " << e.value("testo").toString() << ": " << e.value("esito").toString() << "\n";
        };
        Model model(settings.quality, p.root(), &control);
        QElapsedTimer all;
        all.start();
        const auto [asked, made] = Compiler::counts();
        const QList<fix::Result> results = fix::lessons(p, settings, model, lessons, &control);
        const auto [asked2, made2] = Compiler::counts();
        int rows = 0, left = 0, errors = 0, errorsLeft = 0;
        for (qsizetype i = 0; i < results.size(); ++i) {
            const fix::Result &r = results[i];
            rows += r.rowsBefore - r.rowsAfter;
            left += r.rowsAfter;
            errors += r.errorsBefore - r.errorsAfter;
            errorsLeft += r.errorsAfter;
            if (r.rowsBefore || r.errorsBefore)
                out << QStringLiteral("  %1: errori %2 → %3, righe %4 → %5 (senza modello %6, dal modello %7)\n")
                           .arg(lessons[i]).arg(r.errorsBefore).arg(r.errorsAfter).arg(r.rowsBefore).arg(r.rowsAfter).arg(r.byMoves).arg(r.byModel);
        }
        out << QStringLiteral("%1 lezioni in %2 s: sistemati %3 errori e %4 righe, restano %5 e %6; %7 compilazioni (%8 rifatte davvero); %9 $\n")
                   .arg(lessons.size()).arg(all.elapsed() / 1000.0, 0, 'f', 1).arg(errors).arg(rows).arg(errorsLeft).arg(left)
                   .arg(asked2 - asked).arg(made2 - made).arg(model.cost(), 0, 'f', 2);
        return 0;
    }
    QTemporaryDir dir;
    const qsizetype asked = app.arguments().indexOf("--progetto");
    const QString root = asked > 0 && asked + 1 < app.arguments().size() ? app.arguments()[asked + 1] : dir.filePath("prova");
    if (!Project::create(root).isEmpty())
        return 2;
    const Project p(root);
    const Style style = Style::classic();
    const blocks::Units units{style.boxes(), {"center", "figure"}};

    // il progetto finto
    QString inputs, log;
    QJsonArray figures;
    for (int n = 1; n <= 30; ++n) {
        QString tex = QStringLiteral("\\section{Lezione %1}\n\\lezione{%1}{01/10/2026}\n\n").arg(n);
        QJsonArray doubts;
        for (int k = 0; k < 40; ++k) {
            tex += QStringLiteral("\\subsection{Parte %1}\nSia $f_{%1}$ una funzione della lezione %2, con $x_{%1} \\in \\mathbb{R}$ e un po' di testo che riempie la riga.\n\n").arg(k).arg(n);
            tex += QStringLiteral("\\begin{theorem}[Enunciato %1]\n    Vale $a_{%1}^{%2} = b_{%1}$ per ogni indice.\n\n    Inoltre la somma converge.\n\\end{theorem}\n\n").arg(k).arg(n);
            if (k % 8 == 0)
                tex += QStringLiteral("\\begin{addedtext}\nUn'aggiunta numero %1 della lezione %2.\n\\end{addedtext}\n\n").arg(k).arg(n);
            if (k % 10 == 0) {
                tex += QStringLiteral("\\begin{center} %% img src%1-%2\n\\imgslot{src%1-%2}{0.6}{un grafico}\n\\end{center}\n\n").arg(n).arg(k / 10 + 1, 2, 10, QChar('0'));
                figures.append(QJsonObject{{"nome", QStringLiteral("src%1-%2").arg(n).arg(k / 10 + 1, 2, 10, QChar('0'))}, {"stato", k ? "disegnata" : "da_inserire"}});
            }
            if (k % 6 == 0)
                doubts.append(QJsonObject{{"id", QStringLiteral("src%1-d%2").arg(n).arg(k)}, {"what", "Quale indice?"},
                                          {"latex", QStringLiteral("a_{%1}^{%2} = b_{%1}").arg(k).arg(n)},
                                          {"readings", QJsonArray{QJsonObject{{"text", "b"}, {"latex", QStringLiteral("a_{%1}^{%2} = b_{%1}").arg(k).arg(n)}},
                                                                  QJsonObject{{"text", "c"}, {"latex", QStringLiteral("a_{%1}^{%2} = c_{%1}").arg(k).arg(n)}}}}});
            log += QStringLiteral("Overfull \\hbox (%1.5pt too wide) in paragraph at lines %2--%3\n[]\\OT1/cmr/m/n/10 testo della riga\n\n").arg(k).arg(k * 9 + 4).arg(k * 9 + 5);
        }
        files::write(p.path(QStringLiteral("src/src%1.tex").arg(n)), blocks::mark(tex, n, units));
        files::write(p.path(QStringLiteral("salvataggi/dubbi/src%1.json").arg(n)), QString::fromUtf8(QJsonDocument(QJsonObject{{"dubbi", doubts}}).toJson()));
        inputs += QStringLiteral("\\input{src/src%1.tex}\n").arg(n);
    }
    files::write(p.path("salvataggi/figure.json"), QString::fromUtf8(QJsonDocument(QJsonObject{{"figure", figures}}).toJson()));
    QString main = files::read(p.path("main.tex"));
    files::write(p.path("main.tex"), main.replace("\\end{document}", inputs + "\\end{document}"));
    if (asked > 0) {
        out << "progetto finto scritto in " << root << "\n";
        return 0;
    }
    const QString one = files::read(p.path("src/src7.tex"));
    const QStringList oneLines = one.split('\n');

    // ciò che si misura
    QList<std::pair<QString, double>> measures;
    auto measure = [&](const QString &name, const std::function<void()> &work) { measures << std::pair{name, median(work)}; };
    measure("lezioni del documento (numero, data, titolo)", [&] { p.lessons(); });
    measure("blocchi di una lezione", [&] { blocks::parse(one, units); });
    measure("dubbi e aggiunte di tutte le lezioni", [&] {
        for (const Lesson &l : p.lessons()) {
            review::doubts(p, l.file);
            review::declared(p, l.file);
        }
    });
    measure("figure da inserire di tutte le lezioni", [&] {
        for (const Lesson &l : p.lessons())
            figures::pending(p, l.file);
    });
    measure("Rivedi figure: didascalia, resa e originale di ogni figura", [&] {
        QHash<QString, figures::Figure> byId;            // come Workspace::figureItems: i segni di ogni lezione, una volta
        for (const figures::Figure &f : figures::all(p))
            byId.insert(f.id, f);
        static const QRegularExpression sign(R"(% img ([\w-]+))");
        for (const Lesson &l : p.lessons()) {
            const QString text = files::read(p.path(l.file));
            for (auto it = sign.globalMatch(text); it.hasNext();) {
                const auto found = byId.constFind(it.next().captured(1));
                if (found == byId.constEnd())
                    continue;
                const figures::Figure &f = *found;
                figures::caption(p, style, f.id, l.file);
                figures::origin(p, f);
                figures::rendered(p, f.id, l.file);
                figures::originalPath(p, f);
                figures::drawing(p, f.id);
            }
        }
    });
    measure("mosse di impaginazione di tutte le lezioni", [&] {
        for (const Lesson &l : p.lessons())
            layout::toReview(p, l.file);
    });
    measure("una decisione su un dubbio", [&] {
        review::choose(p, "src/src7.tex", "src7-d6", 1);
        review::reopen(p, "src/src7.tex", "src7-d6", true);
    });
    {
        // una decisione, la parte del programma: la scelta, due passi della cronologia, la riga della sua lezione (conti) e
        // le sue righe nella revisione (Workspace::decided con refreshLesson e la rilettura di una lezione sola)
        History history(root);
        measure("una decisione, dalla scelta alle righe della sua lezione", [&] {
            history.record("Modifiche a mano");
            review::choose(p, "src/src7.tex", "src7-d6", 1);
            history.record("Dubbio deciso");
            review::doubts(p, "src/src7.tex");
            review::declared(p, "src/src7.tex");
            figures::pending(p, "src/src7.tex");
            layout::toReview(p, "src/src7.tex");
            review::doubts(p, "src/src7.tex");
            review::reopen(p, "src/src7.tex", "src7-d6", true);
        });
    }
    // l'albero intero (Workspace::refreshTree, la parte del motore): di ogni lezione i pezzi e il riassunto (dubbi, aggiunte,
    // figure, mosse, lo stato a parole), e la mappa delle fonti con i testi già letti
    measure("l'albero intero: riassunto di ogni lezione e mappa delle fonti", [&] {
        const Settings settings = Settings::load(p);
        QHash<QString, QString> texts;
        for (const Lesson &l : p.lessons()) {
            const QString text = files::read(p.path(l.file));
            texts.insert(l.file, text);
            course::pieces(text);
            review::summarize(p, settings, l.file, text, "good", {});
        }
        sources::map(p, texts);
    });
    measure("avvisi di un log di 1200 righe fuori misura", [&] { texlog::parse(log); });
    measure("paragrafo di una riga", [&] { fix::paragraph(oneLines, 200, 200); });
    measure("prosa di una domanda per la resa", [&] { snippets::prose("Vale ω0 o V_CB al 50%? Con $x_1$ e tanto altro testo dopo."); });
    {
        History history(root);
        measure("un passo della cronologia dopo una modifica", [&] {
            files::write(p.path("src/src3.tex"), files::read(p.path("src/src3.tex")) + "x\n");
            history.record("modifica");
        });
    }

    // il confronto con i tempi di riferimento
    const QString reference = QStringLiteral(TEXFIX_SOURCE_DIR "/tests/misure.txt");
    if (app.arguments().contains("--scrivi")) {
        QString text;
        for (const auto &[name, ms] : measures)
            text += QStringLiteral("%1\t%2\n").arg(ms, 0, 'f', 2).arg(name);
        files::write(reference, text);
        out << "tempi di riferimento scritti in " << reference << "\n";
    }
    QHash<QString, double> known;
    for (const QString &line : files::read(reference).split('\n', Qt::SkipEmptyParts))
        known.insert(line.section('\t', 1), line.section('\t', 0, 0).toDouble());
    int worse = 0;
    for (const auto &[name, ms] : measures) {
        const bool has = known.contains(name), bad = has && ms > 2 * known.value(name) + 5;
        worse += bad;
        out << QStringLiteral("%1 ms").arg(ms, 9, 'f', 2) << "   " << (has ? QStringLiteral("(riferimento %1)").arg(known.value(name), 0, 'f', 2) : QStringLiteral("(nuova)"))
            << "   " << name << (bad ? "   ← PEGGIORATA" : "") << "\n";
    }
    out << (worse ? QStringLiteral("%1 misure peggiorate\n").arg(worse) : QStringLiteral("nessuna misura peggiorata\n"));
    return worse ? 1 : 0;
}
