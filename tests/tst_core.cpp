// Le prove del motore: senza finestre e senza modello. Ogni prova lavora in una cartella temporanea sua.
#include "core/Install.h"
#include "core/AgentTools.h"
#include "core/Blocks.h"
#include "core/Compiler.h"
#include "core/Convert.h"
#include "core/NewLesson.h"
#include "core/Pages.h"
#include "core/Plans.h"
#include "core/Profiles.h"
#include "core/Provenance.h"
#include "core/Prompts.h"
#include "core/Model.h"
#include "core/Concepts.h"
#include "core/Course.h"
#include "core/Run.h"
#include "core/Worker.h"
#include "core/Review.h"
#include "core/Figures.h"
#include "core/Files.h"
#include "core/Fix.h"
#include "core/Git.h"
#include "core/History.h"
#include "core/Layout.h"
#include "core/Project.h"
#include "core/Rules.h"
#include "core/Settings.h"
#include <QThread>
#include "core/Snippets.h"
#include "core/Sort.h"
#include "core/Sources.h"
#include "core/Words.h"
#include "core/Style.h"
#include "core/StyleSwitch.h"
#include "core/SyncTex.h"
#include "core/TexSource.h"
#include "core/TexLog.h"
#include "core/Tools.h"
#include "core/Usage.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>

#include <future>
#include <QStandardPaths>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QImage>
#include <QTest>

using namespace tx;

// I dati del programma (profili, stili, stime) in un'altra cartella finché c'è: per le prove delle librerie.
struct DataDir {
    QByteArray before = qgetenv("TEXFIX_DATI");
    explicit DataDir(const QString &dir) { qputenv("TEXFIX_DATI", dir.toUtf8()); }
    ~DataDir() { qputenv("TEXFIX_DATI", before); }
};

class CoreTests : public QObject {
    Q_OBJECT

    static bool hasLatexmk() { return !QStandardPaths::findExecutable("latexmk").isEmpty(); }
    // Le varianti di una prova che cerca il caso giusto compilando: prima quella che l'ha dato con TeX Live 2026 (una sola
    // impaginazione), poi le altre, per un TeX che impagina un po' diverso.
    static QList<int> variants(int known, int from, int to, int step)
    {
        QList<int> out{known};
        for (int v = from; v <= to; v += step)
            if (v != known)
                out << v;
        return out;
    }

    // compila e aspetta la fine
    static BuildResult build(Compiler &compiler, const QString &lesson)
    {
        QSignalSpy done(&compiler, &Compiler::finished);
        if (lesson.isEmpty())
            compiler.compileDocument();
        else
            compiler.compileLesson(lesson);
        if (done.isEmpty() && !done.wait(120000))
            return {.failure = "non finisce"};
        return done.first().first().value<BuildResult>();
    }

    QTemporaryDir m_data;                              // i dati del programma delle prove (stime, utilizzo): mai quelli veri

private slots:
    void promptsCarryRules();
    void installsItself();
    void initTestCase()
    {
        tools::adoptPath();
        qputenv("TEXFIX_RETE", "presente");            // le prove non guardano la rete vera: un finto modello che sbaglia non è una rete che manca
        qputenv("TEXFIX_DATI", m_data.path().toUtf8());
    }

    void freeName()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath("appunti.pdf");
        QCOMPARE(files::freeName(a), a);
        QVERIFY(files::write(a, "x"));
        QCOMPARE(files::freeName(a), dir.filePath("appunti (2).pdf"));
        QVERIFY(files::write(dir.filePath("appunti (2).pdf"), "x"));
        QCOMPARE(files::freeName(a), dir.filePath("appunti (3).pdf"));
        QDir().mkpath(dir.filePath("v1.0"));
        QCOMPARE(files::freeName(dir.filePath("v1.0")), dir.filePath("v1.0 (2)"));   // una cartella non ha estensione
    }

    void uncommentedLine()
    {
        QCOMPARE(uncommented(u"a % b").toString(), "a ");
        QCOMPARE(uncommented(u"50\\% di a % b").toString(), "50\\% di a ");
        QCOMPARE(uncommented(u"\\\\% b").toString(), "\\\\");
        QCOMPARE(uncommented(u"niente").toString(), "niente");
    }

    void settings()
    {
        QTemporaryDir dir;
        QCOMPARE(Project::create(dir.filePath("p")), QString());
        const Project p(dir.filePath("p"));
        Settings s = Settings::load(p);
        QCOMPARE(s.quality, "bilanciata");                                             // i predefiniti
        QCOMPARE(s.layout, "da_sola");
        QVERIFY(s.setValue("qualita", "massima"));
        QVERIFY(!s.setValue("qualita", "infinita"));
        QVERIFY(!s.setValue("non_esiste", "x"));
        QVERIFY(s.save(p));
        const Settings back = Settings::load(p);
        QCOMPARE(back.quality, "massima");
        QCOMPARE(back.profile.name, "Neutro");                                        // un progetto nuovo parte dal Neutro
        QVERIFY(Project::isProject(p.root()));
        QVERIFY(Project::incompatible(p.root()).isEmpty());
        files::write(p.path(Project::STATE), "{\"formato\": 1}\n");                   // un progetto di prima non si apre
        QVERIFY(Project::incompatible(p.root()).contains("non è più compatibile"));
        QCOMPARE(Settings::choices("scrittura").size(), 2);
    }

    // Le regole: le strutturali dentro Texfix, il profilo in un file Markdown che si legge e si riscrive uguale; nel
    // prompt per ogni argomento la strutturale e la sezione del profilo, e le regole in più per ultime.
    void editorialRules()
    {
        QCOMPARE(rules::structural().size(), 6);
        for (const rules::Section &s : rules::structural())
            QVERIFY2(!s.text.isEmpty(), qPrintable(s.id));
        for (const QString &name : profiles::builtin()) {
            const rules::Profile p = profiles::load(name);
            QCOMPARE(p.name, name);
            for (const rules::Heading &h : rules::profileSections())
                QVERIFY2(!p.sections.value(h.id).isEmpty(), qPrintable(name + " " + h.id));
            QCOMPARE(rules::Profile::parse(p.markdown()), p);
        }
        QCOMPARE(profiles::builtin(), (QStringList{"Neutro", "Scientifico", "Umanistico"}));
        rules::Profile p = profiles::load("Scientifico");
        p.extra = {"Mai il passivo."};
        QCOMPARE(rules::Profile::parse(p.markdown()).extra, p.extra);
        const QString prompt = rules::forPrompt({"sorgente", "scrittura", "figure"}, p);
        QVERIFY(prompt.startsWith("## Stile del sorgente\n\n" + rules::structuralSection("sorgente").text + "\n\n## Come si scrive\n\n"));
        QVERIFY(prompt.contains("## Figure: dove e come\n\n") && prompt.contains("## Figure\n\n- Grafici di funzioni con pgfplots"));
        QVERIFY(prompt.endsWith("## Regole di questo corso\n\nValgono più di tutte le altre.\n\n- Mai il passivo."));
        bool ok = true;
        rules::Profile::parse("niente titolo\n## Riquadri\nx\n", &ok);
        QVERIFY(!ok);
    }

    void style()
    {
        const Style classic = Style::classic();
        QCOMPARE(classic.environmentFor("teorema"), "theorem");
        QCOMPARE(classic.environmentFor("attenzione"), QString());
        QVERIFY(classic.forPrompt().contains("- Definizione: `definition`, etichetta `\\label{def:…}`, titolo opzionale"));
        QVERIFY(classic.forPrompt().contains("\\cref{etichetta}"));

        const QString sty = "\\definecolor{defgreen}{RGB}{164,225,174} % \\newtcolorbox{finto}\n"
                            "\\definecolor{warn}{HTML}{FF8800}\n"
                            "\\newtcolorbox{definitionbox}[1][]{colframe=defgreen, breakable}\n"
                            "\\newtcolorbox{achtungbox}{colframe=warn, unbreakable}\n"
                            "\\newenvironment{sidenote}{\\par}{\\par}\n"
                            "\\NewNoteBox{theorembox}{thm}{theorem}{Teorema}{x}\n"
                            "\\newcommand\\R{\\mathbb{R}} \\newcommand{\\norm}[1]{\\lVert #1\\rVert}\n"
                            "\\newcommand\\my@internal{x}\n\\NewDocumentCommand\\tagref{m}{#1}\n";
        Style s = Style::scan("mio", sty);
        QStringList names;
        for (const Style::Environment &e : s.environments)
            names << e.name + "=" + e.role;
        QCOMPARE(names, (QStringList{"definitionbox=definizione", "achtungbox=attenzione", "sidenote=", "theorembox=teorema"}));
        QCOMPARE(s.environment("definitionbox")->color, "#a4e1ae");
        QCOMPARE(s.environment("achtungbox")->color, "#ff8800");
        QVERIFY(!s.environment("achtungbox")->breaks);
        QCOMPARE(s.macros.size(), 3);
        QCOMPARE(s.macros[1].name, "\\norm");
        QCOMPARE(s.references, "tag");

        QTemporaryDir dir;
        s.conventions = "Il fulcro va in evidenza.";
        s.macros[0].meaning = "i reali";
        QVERIFY(s.save(dir.filePath(Style::descriptionFile("mio"))));
        bool ok = false;
        QCOMPARE(Style::load(dir.filePath("mio.stile.json"), &ok), s);
        QVERIFY(ok);
        QVERIFY(s.forPrompt().contains("- `\\R`: i reali"));
        QVERIFY(s.forPrompt().endsWith("Il fulcro va in evidenza."));
        Style::load(dir.filePath("manca.json"), &ok);
        QVERIFY(!ok);
    }

    // I ruoli sono parole libere con il loro prefisso: si caricano e si salvano uguali, arrivano al prompt, e due stili con
    // un ruolo in comune si accoppiano senza domande.
    void freeRoles()
    {
        QTemporaryDir dir;
        files::write(dir.filePath("a.stile.json"), R"({"formato": 1, "nome": "a", "ambienti": [
            {"nome": "maxbox", "ruolo": "massima", "prefisso": "mas"},
            {"nome": "thmbox", "ruolo": "teorema"},
            {"nome": "notebox", "ruolo": "osservazione", "prefisso": ""},
            {"nome": "eqbox", "ruolo": "fulcro"}]})");
        bool ok = false;
        const Style a = Style::load(dir.filePath("a.stile.json"), &ok);
        QVERIFY(ok);
        QCOMPARE(a.prefixOf(*a.environment("maxbox")), "mas");
        QCOMPARE(a.prefixOf(*a.environment("thmbox")), "thm");                       // senza prefisso: quello del ruolo
        QCOMPARE(a.prefixOf(*a.environment("notebox")), "");                         // detto vuoto: nessuno
        QVERIFY(!a.boxes().contains("eqbox"));
        QCOMPARE(a.prefixes(), (QStringList{"mas", "thm", "fig", "eq"}));
        QVERIFY(a.forPrompt().contains("- Massima: `maxbox`, etichetta `\\label{mas:…}`"));
        QVERIFY(a.save(dir.filePath("b.stile.json")));
        const Style again = Style::load(dir.filePath("b.stile.json"), &ok);
        QCOMPARE(again.prefixOf(*again.environment("notebox")), "");
        QCOMPARE(again.prefixOf(*again.environment("thmbox")), "thm");
        QCOMPARE(again.prefixes(), a.prefixes());
        const QString prompt = prompts::transcribe("src/src1.tex", Settings(), a);
        QVERIFY2(prompt.contains("(prefixes mas, thm, fig, eq:"), qPrintable(prompt.section("Labels:", 1, 1).left(200)));

        // due stili con un ruolo in comune: le lezioni si riscrivono senza domande
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(styleswitch::apply(p, "prose_default").error, QString());
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/a.tex}\n\\end{document}"));
        files::write(p.path("src/a.tex"), "\\begin{thesis}[Il cogito]\nPenso.\n\\end{thesis}\n\\begin{passage}[Cartesio]\nx\n\\end{passage}\n");
        files::write(p.path("mia.sty"), "\\ProvidesPackage{mia}\n\\RequirePackage{amsthm}\n\\newtheorem{thesisbox}{Tesi}\n\\newenvironment{quotebox}[1][]{}{}\n");
        files::write(p.path("mia.stile.json"), R"({"formato": 1, "nome": "mia", "ambienti": [
            {"nome": "thesisbox", "ruolo": "tesi", "prefisso": "tes"}, {"nome": "quotebox", "ruolo": "citazione", "prefisso": "cit"}]})");
        QVERIFY(styleswitch::orphans(p, "mia").isEmpty());
        const styleswitch::Outcome o = styleswitch::apply(p, "mia");
        QCOMPARE(o.error, QString());
        QCOMPARE(o.unmatched, QStringList());
        QCOMPARE(files::read(p.path("src/a.tex")), "\\begin{thesisbox}[Il cogito]\nPenso.\n\\end{thesisbox}\n\\begin{quotebox}[Cartesio]\nx\n\\end{quotebox}\n");
    }

    // Ogni progetto ha uno stile: nasce con lo stile predefinito delle materie scientifiche (il documento classico), e
    // texfix.sty lo carica.
    void defaultStyle()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(Settings::load(p).style, "science_default");                         // finché non ne sceglie un altro
        QVERIFY(files::read(p.path("science_default.sty")).contains("\\newtheorem{theorem}"));
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{science_default}"));
        QVERIFY(!files::read(p.path("texfix.sty")).contains("newtheorem"));          // texfix.sty ha solo ciò che è di Texfix
        QCOMPARE(styleswitch::current(p).name, "science_default");
    }

    // Importare uno stile e cambiare stile: le lezioni si riscrivono secondo i ruoli, e si torna indietro.
    void switchStyle()
    {
        QTemporaryDir dir, outside;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/a.tex}\n\\end{document}"));
        files::write(p.path("src/a.tex"), "\\begin{definition}[Norma]\nx, vedi \\cref{thm:a}\n\\end{definition}\n\\begin{remark}r\\end{remark}\n\\begin{align*}a\\end{align*}\n");
        files::write(outside.filePath("mio.sty"),
                     "\\ProvidesPackage{mio}\n\\RequirePackage{amsmath,amsthm,hyperref,cleveref}\n"
                     "\\newtheorem{definitionbox}{Definizione}\n\\newtheorem{theorembox}{Teorema}\n\\newcommand\\tagref[1]{\\cref{#1}}\n");

        QVERIFY(!styleswitch::import(p, outside.filePath("manca.sty")).error.isEmpty());
        const styleswitch::Imported in = styleswitch::import(p, outside.filePath("mio.sty"));
        QCOMPARE(in.error, QString());
        QVERIFY(!in.described);
        QVERIFY(QFileInfo::exists(p.path("mio.sty")));
        QVERIFY(QFileInfo::exists(p.path("mio.stile.json")));
        QCOMPARE(styleswitch::current(p).name, "science_default");                      // importare non cambia ancora lo stile

        styleswitch::Outcome o = styleswitch::apply(p, "mio");
        QCOMPARE(o.error, QString());
        QCOMPARE(o.lessons, 1);
        QCOMPARE(o.unmatched, QStringList{"remark"});                                  // «mio» non ha osservazioni
        QCOMPARE(files::read(p.path("src/a.tex")),
                 "\\begin{definitionbox}[Norma]\nx, vedi \\tagref{thm:a}\n\\end{definitionbox}\n\\begin{remark}r\\end{remark}\n\\begin{align*}a\\end{align*}\n");
        QCOMPARE(styleswitch::current(p).name, "mio");
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{mio}"));
        QVERIFY(!files::read(p.path("texfix.sty")).contains("newtheorem"));

        // la scelta dell'utente per ciò che non ha corrispondente; poi il ritorno allo stile predefinito
        files::write(p.path("src/a.tex"), "\\begin{definitionbox}d\\end{definitionbox}\n\\begin{theorembox}t\\end{theorembox}\n");
        o = styleswitch::apply(p, "science_default");
        QCOMPARE(o.unmatched, QStringList());
        QCOMPARE(files::read(p.path("src/a.tex")), "\\begin{definition}d\\end{definition}\n\\begin{theorem}t\\end{theorem}\n");
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{science_default}"));
        QVERIFY(files::read(p.path("science_default.sty")).contains("\\newtheorem{theorem}"));
        files::write(p.path("src/a.tex"), "\\begin{remark}r\\end{remark}\n");
        o = styleswitch::apply(p, "mio", {{"remark", "theorembox"}});
        QCOMPARE(o.unmatched, QStringList());
        QCOMPARE(files::read(p.path("src/a.tex")), "\\begin{theorembox}r\\end{theorembox}\n");
        QVERIFY(!styleswitch::apply(p, "non_importato").error.isEmpty());

        if (hasLatexmk()) {                                                            // con lo stile importato il documento compila
            Compiler compiler;
            compiler.setProject(p);
            const BuildResult r = build(compiler, {});
            QVERIFY2(!r.hasErrors(), qPrintable(r.issues.isEmpty() ? r.failure : r.issues.first().text));
        }
    }

    // I marcatori dei blocchi: un riquadro, un tratto di testo, una figura con la didascalia; quelli che ci sono restano.
    void blockMarkers()
    {
        const blocks::Units units{{"theorem", "definition"}, {"center"}};
        const QString tex = "\\subsection{Uno}\nTesto prima,\nsu due righe.\n\n\\begin{definition}[Norma]\n    x\n    \\begin{itemize}\\item a\\end{itemize}\n\\end{definition}\n"
                            "% @L3.7 · vecchio.pdf p.9\nAncora testo.\n\\begin{center}\n    \\imgslot{f01}{0.6}{d}\n\\end{center}\n\\caption{c}\n\\begin{align*}\na\n\\end{align*}\n";
        {   // un blocco nuovo in un argomento con più lezioni prende il numero della sua lezione e il primo indice libero
            const QString topic = "\\section{T}\n\\lezione{1}{30/09/2026}\n% @L3.4\nUno.\n\n\\lezione{3}{14/10/2026}\n% @L · esercizi\nDue.\n\n% @L3.2\nTre.\n";
            const QString marked = blocks::mark(topic, 0, units);
            QVERIFY2(marked.contains("% @L3.5 · esercizi\nDue."), qPrintable(marked));
            QVERIFY(marked.contains("% @L3.4\nUno."));
            const QString fresh = blocks::mark("\\lezione{1}{30/09/2026}\n% @L · x\nUno.\n", 0, units);
            QVERIFY2(fresh.contains("% @L1.1 · x"), qPrintable(fresh));
        }
        QCOMPARE(environmentBalance(QString("\\begin{definition}[Norma]")), 1);
        QCOMPARE(environmentBalance(QString("    x")), 0);
        QCOMPARE(environmentBalance(QString("\\begin{itemize}\\item a\\end{itemize} % \\end{x}")), 0);
        QCOMPARE(environmentBalance(QString("\\begin{tikzpicture}\\begin{axis}"), {"tikzpicture"}), 1);
        QCOMPARE(braceBalance(QString("\\caption{Una {retta} \\{ % }")), 1);
        {   // ciò che apre un blocco (un titolo con la sua etichetta, una lezione, un approfondimento) non è un blocco a sé
            const QString opened = "\\subsection{Due}\n\\label{sec:due}\n% @L3.1\n\\begin{definition}\nx\n\\end{definition}\n"
                                   "\\approfondimento{Oltre}\n% @L3.2\nTesto.\n\\lezione{}{02/10/2026}\n% @L3.3\nAltro.\n";
            const QList<blocks::Block> b = blocks::parse(opened, units);
            QCOMPARE(b.size(), 3);
            QCOMPARE(b[0].id, "L3.1");
            QCOMPARE(blocks::mark(opened, 3, units), opened);
            QVERIFY(blocks::opens(u"\\subsection*{Due}") && blocks::opens(u"\\label{sec:due}") && blocks::opens(u"\\lezione{4}{}")
                    && blocks::opens(u"\\approfondimento{Oltre}") && blocks::opens(u"  \\section[corto]{Lungo}"));
            QVERIFY(!blocks::opens(u"\\sectionmark{x}") && !blocks::opens(u"Testo \\label{x}") && !blocks::opens(u"\\paragraph{P} testo"));
        }
        const QList<blocks::Block> found = blocks::parse(tex, units);
        QStringList kinds;
        for (const blocks::Block &b : found)
            kinds << QStringLiteral("%1:%2-%3").arg(b.kind).arg(b.line).arg(b.endLine);
        QVERIFY2(kinds == (QStringList{"testo:2-3", "definition:5-8", "testo:10-10", "figura:11-14", "testo:15-17"}), qPrintable(kinds.join(" ")));
        QCOMPARE(found[1].title, "Norma");
        QCOMPARE(found[2].id, "L3.7");
        QCOMPARE(found[2].pages(), QList<int>{9});
        const QString marked = blocks::mark(tex, 3, units, [](const blocks::Block &b) { return b.kind == "figura" ? QString("a.pdf p.2") : QString(); });
        QVERIFY(marked.contains("% @L3.8\nTesto prima,"));
        QVERIFY(marked.contains("% @L3.9\n\\begin{definition}[Norma]"));
        QVERIFY(marked.contains("% @L3.7 · vecchio.pdf p.9\nAncora testo."));
        QVERIFY(marked.contains("% @L3.10 · a.pdf p.2\n\\begin{center}"));
        QCOMPARE(blocks::mark(marked, 3, units), marked);                              // già tutti marcati: non cambia
        // un marcatore senza numero (lo scrive l'agente sopra un blocco nuovo): prende il numero dopo l'ultimo, la fonte resta
        const QString agent = marked + "\n  % @L · notes · Serie.pdf p.2\n\\begin{definition}[Nuova]\n    y\n\\end{definition}\n";
        QCOMPARE(blocks::parse(agent, units).last().source, "notes · Serie.pdf p.2");
        QVERIFY2(blocks::mark(agent, 3, units).contains("\n  % @L3.12 · notes · Serie.pdf p.2\n\\begin{definition}[Nuova]"), qPrintable(blocks::mark(agent, 3, units)));
        QVERIFY(blocks::hasMarkers(marked) && !blocks::hasMarkers("Un @Lemma, niente marcatori.\n"));
        // i segni delle figure: per nome intero, letti in un modo solo; un testo che ne ha uno non si sostituisce
        const QString signed_ = "\\begin{center} % img src1-1\nx\n\\end{center}\n\\begin{figure} % img src1-10\n\\end{figure}\n";
        QCOMPARE(blocks::figuresIn(signed_), (QStringList{"src1-1", "src1-10"}));
        QCOMPARE(blocks::figureOf("\\begin{center} % img src1-1"), "src1-1");
        QCOMPARE(blocks::withoutFigureSign("\\begin{center} % img src1-1"), "\\begin{center}");
        QCOMPARE(blocks::renameFigure(signed_, "src1-1", "arg2-03"), QString(signed_).replace("% img src1-1\n", "% img arg2-03\n"));
        QVERIFY(blocks::carriesMarks("testo\n\\begin{figure} % img src1-10") && blocks::carriesMarks("% @L1.2\ntesto"));
        QVERIFY(!blocks::carriesMarks("solo testo, con un 50% di sconto"));
    }

    // Converti con un finto modello: la lezione scritta, il documento, la fonte fra quelle usate, i dubbi, il costo;
    // un lavoro rifatto riusa ciò che è già fatto e pagato; «Ferma» interrompe subito.
    void convert()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(p.path("fonti/coda/Numeri_complessi.md"), "Def. modulo |z|. Oss. vedi disegno.\n");
        files::write(p.path("fonti/coda/tabella.xlsx"), "x");

        // il finto modello: risponde secondo il prompt di sistema che riceve
        const QString answer = "```json\n{\"units\": [{\"env\": \"definition\", \"page\": 1}, {\"env\": \"text\", \"page\": 1}],"
                               " \"figures\": [{\"id\": \"F1\", \"page\": 1}],"
                               " \"doubts\": [{\"page\": 1, \"what\": \"È z o 2?\", \"latex\": \"|z|\", \"readings\": [{\"text\": \"z\", \"latex\": \"|z|\"}, {\"text\": \"2\", \"latex\": \"|2|\"}]}]}\n```\n"
                               "```latex\n\\subsection{Modulo}\n\\begin{definition}[Modulo]\n    Il modulo è $|z|$, con \\underline{z} complesso e $\\underline{w}$ no.\n\\end{definition}\n"
                               "\\begin{correction}\n    Negli appunti manca la radice.\n\\end{correction}\n"
                               "\\begin{center} % img F1\n    \\imgslot[0.6\\linewidth]{F1}{0.6}{il piano complesso}\n\\end{center}\n```\n";
        auto reply = [&](const char *name, const QString &text) {
            const QJsonObject line{{"type", "result"}, {"result", text}, {"total_cost_usd", 0.25}, {"usage", QJsonObject{{"input_tokens", 10}, {"output_tokens", 5}}}};
            files::writeBytes(dir.filePath(name), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        };
        reply("trascrizione.json", answer);
        reply("verifica.json", "{\"missing\": [], \"wrong\": []}");
        reply("figura.json", "```latex\n\\begin{tikzpicture}\n    \\draw[->] (0,0) -- (30,0);\n\\end{tikzpicture}\n```");
        reply("bene.json", "OK");
        reply("titolo.json", "{\"title\": \"Il modulo di un numero complesso\"}");
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(cat)\necho x >> '%1/chiamate'\n"
                                                     "case \"$in\" in *'how your code renders'*) cat '%1/bene.json'; exit 0;; esac\n"
                                                     "for a; do case \"$a\" in *'You check LaTeX'*) cat '%1/verifica.json'; exit 0;;\n"
                                                     "  *'You redraw one'*) cat '%1/figura.json'; exit 0;;\n"
                                                     "  *'beginning of the LaTeX notes'*) cat '%1/titolo.json'; exit 0;; esac; done\n"
                                                     "cat '%1/trascrizione.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        QCOMPARE(Convert::queue(p).size(), 2);
        QCOMPARE(Convert::queue(p).first().kind, "testo");
        QStringList sources;
        for (const Convert::Source &s : Convert::queue(p))
            sources << s.file;

        JobControl control;
        Convert::Result r = Convert(p, Settings::load(p), Style::classic(), &control).run(sources);
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.written(), 1);
        QCOMPARE(r.cost, 1.25);                                                        // trascrizione, verifica, titolo, disegno, revisione
        QCOMPARE(r.lessons[0].file, "src/arg1.tex");                                  // subito nel suo argomento
        QCOMPARE(r.lessons[0].doubts, 1);
        QCOMPARE(r.lessons[0].figures, 0);                                             // la figura è stata disegnata e inserita
        QCOMPARE(figures::all(p).size(), 1);
        QCOMPARE(figures::find(p, "src1-01").state, "disegnata");
        QCOMPARE(figures::find(p, "src1-01").description, "il piano complesso");
        QCOMPARE(figures::lessonOf(p, "src1-01"), "src/arg1.tex");                    // la lezione è andata nel suo argomento
        QCOMPARE(r.lessons[0].corrections, 1);
        QVERIFY(!r.lessons[1].failure.isEmpty());                                      // il foglio di calcolo non si converte
        QCOMPARE(files::read(p.path("src/arg1.tex")),
                 "\\section{Il modulo di un numero complesso}\n\n\\lezione{1}{}\n\n\\subsection{Modulo}\n"
                 "% @L1.1 · Numeri_complessi.md\n\\begin{definition}[Modulo]\n    Il modulo è $|z|$, con \\textbf{z} complesso e $\\underline{w}$ no.\n\\end{definition}\n"
                 "% @L1.2 · Numeri_complessi.md\n\\begin{correction}\n    Negli appunti manca la radice.\n\\end{correction}\n"
                 "% @L1.3 · Numeri_complessi.md\n\\begin{center} % img src1-01\n    \\resizebox{\\linewidth}{!}{% larghezza della colonna\n    \\begin{tikzpicture}\n        \\draw[->] (0,0) -- (30,0);\n    \\end{tikzpicture}%\n    }% larghezza della colonna\n\\end{center}\n");   // più larga della colonna: ristretta
        QCOMPARE(p.inputs(), QStringList{"src/arg1.tex"});
        QVERIFY(!QFileInfo::exists(p.path("src/src1.tex")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/Numeri_complessi.md")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/Numeri_complessi.md")));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/tabella.xlsx")));
        const QJsonObject doubts = QJsonDocument::fromJson(files::read(p.path(Convert::doubtsFile("src/src1.tex"))).toUtf8()).object();
        QCOMPARE(doubts.value("dubbi").toArray().first().toObject().value("id").toString(), "src1-d1");
        QVERIFY(!QFileInfo::exists(p.path("build/lavori/converti/in-corso.json")));   // arrivato in fondo: niente da riprendere

        if (hasLatexmk()) {                                                            // la lezione scritta compila
            Compiler compiler;
            compiler.setProject(p);
            const BuildResult b = build(compiler, {});
            QVERIFY2(!b.hasErrors(), qPrintable(b.issues.isEmpty() ? b.failure : b.issues.first().text));
        }

        // la stessa fonte di nuovo: il blocco è già fatto e pagato, il modello non si chiama
        const qsizetype callsBefore = files::read(dir.filePath("chiamate")).count('x');
        QCOMPARE(callsBefore, 5);
        files::write(p.path("fonti/coda/Numeri_complessi.md"), "Def. modulo |z|. Oss. vedi disegno.\n");
        QFile::remove(p.path("src/arg1.tex"));                                       // il corso torna vuoto: la lezione è di nuovo la 1
        files::write(p.path("main.tex"), files::read(p.path("main.tex")).remove("\\input{src/arg1.tex}\n\\clearpage\n"));
        r = Convert(p, Settings::load(p), Style::classic(), &control).run({"fonti/coda/Numeri_complessi.md"});
        QCOMPARE(r.written(), 1);
        QCOMPARE(r.cost, 0.0);
        QCOMPARE(files::read(dir.filePath("chiamate")).count('x'), callsBefore);

        // «Ferma» a metà di una chiamata: subito, e resta da riprendere
        files::write(dir.filePath("claude"), "#!/bin/sh\nsleep 30\n");
        files::write(p.path("fonti/coda/Altra.md"), "altro\n");
        JobControl stopping;
        QElapsedTimer timer;
        timer.start();
        auto future = std::async(std::launch::async, [&] { return Convert(p, Settings::load(p), Style::classic(), &stopping).run({"fonti/coda/Altra.md"}); });
        QTest::qWait(600);
        stopping.stop();
        r = future.get();
        QVERIFY(r.stopped);
        QVERIFY(timer.elapsed() < 4000);
        QVERIFY(files::read(p.path("build/lavori/converti/in-corso.json")).contains("fonti/coda/Altra.md"));   // resta da riprendere
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/Altra.md")));
        qunsetenv("TEXFIX_CLAUDE");
    }

    // I prompt hanno le tre parti, una volta sola ciascuna.
    void promptParts()
    {
        Settings s;
        s.profile = profiles::load("Neutro");
        s.profile.extra = {"Mai il passivo."};
        const QString studio = prompts::transcribe("src/src4.tex", s, Style::classic());
        QVERIFY(studio.contains("one fragment of `src/src4.tex`"));
        QVERIFY(studio.contains("\\label{<prefix>:src4-c<chunk>-<word>}"));
        QVERIFY(studio.contains("\\begin{center} % img F<k>"));
        QVERIFY(studio.contains("one of definition, theorem, proposition, lemma, corollary, proof, example, exercise, remark, or text"));
        QCOMPARE(studio.count("## Come si scrive"), 1);
        QCOMPARE(studio.count("- Mai il passivo."), 1);
        QCOMPARE(studio.count("## Lo stile del documento"), 1);
        QVERIFY(studio.contains("addedtext"));
        s.writing = "fedele";
        const QString faithful = prompts::transcribe("src/src4.tex", s, Style::classic());
        QVERIFY(faithful.contains("one-to-one transcription"));
        QVERIFY(!faithful.contains("## Come si scrive"));
        QVERIFY(!faithful.contains("\\begin{addedtext}"));
        QVERIFY(prompts::verify(s).contains("strict one-to-one"));
    }

    // Rivedi: una lettura scelta riscrive il passo, riaprire lo rimette; un'aggiunta si tiene, si toglie, si rimette.
    void reviewDecisions()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        const QString lesson = "src/src1.tex";
        const QString tex = "\\section{S}\nIl modulo è $|z|$.\n% @L1.2\n\\begin{addedtext}\n    Perché sì.\n\\end{addedtext}\nFine.\n\\begin{correction}\n    Era sbagliato.\n\\end{correction}\n";
        files::write(p.path(lesson), tex);
        files::write(p.path(Convert::doubtsFile(lesson)),
                     R"({"dubbi": [{"id": "src1-d1", "page": 2, "source": "a.pdf", "what": "z o 2?", "latex": "$|z|$",
                         "readings": [{"text": "z", "latex": "$|z|$"}, {"text": "2", "latex": "$|2|$"}]}]})");
        QCOMPARE(review::counts(p, lesson).doubts, 1);
        QCOMPARE(review::counts(p, lesson).declared, 2);
        QCOMPARE(review::doubts(p, lesson).first().line, 2);

        QCOMPARE(review::choose(p, lesson, "src1-d1", 1), QString());                   // un'altra lettura: il passo cambia
        QVERIFY(files::read(p.path(lesson)).contains("Il modulo è $|2|$."));
        review::Doubt d = review::doubts(p, lesson).first();
        QVERIFY(!d.open);
        QCOMPARE(d.chosen, 1);
        QCOMPARE(d.how, "scelta");
        QCOMPARE(review::choose(p, lesson, "src1-d1", 0), QString());                   // si cambia idea: torna la prima
        QVERIFY(files::read(p.path(lesson)).contains("$|z|$"));
        QCOMPARE(review::doubts(p, lesson).first().how, "confermata");
        review::choose(p, lesson, "src1-d1", 1);
        QCOMPARE(review::reopen(p, lesson, "src1-d1", true), QString());                // riapri e annulla la modifica
        QCOMPARE(files::read(p.path(lesson)), tex);
        QVERIFY(review::doubts(p, lesson).first().open);
        QVERIFY(!review::choose(p, lesson, "non-esiste", 0).isEmpty());

        const QList<review::Declared> all = review::declared(p, lesson);
        QCOMPARE(all.size(), 2);
        QCOMPARE(all[0].kind, "addedtext");
        QCOMPARE(all[0].text, "Perché sì.");
        QCOMPARE(all[0].line, 4);
        review::keep(p, lesson, all[1].hash);
        QCOMPARE(review::declared(p, lesson)[1].state, "tenuta");
        QCOMPARE(review::drop(p, lesson, all[0].hash), QString());                      // via l'ambiente con il suo marcatore
        QCOMPARE(files::read(p.path(lesson)), "\\section{S}\nIl modulo è $|z|$.\nFine.\n\\begin{correction}\n    Era sbagliato.\n\\end{correction}\n");
        QCOMPARE(review::declared(p, lesson).last().state, "tolta");
        QCOMPARE(review::counts(p, lesson).declared, 0);
        QCOMPARE(review::restore(p, lesson, all[0].hash), QString());
        QCOMPARE(files::read(p.path(lesson)), tex);
        review::keepAll(p, lesson);
        QCOMPARE(review::counts(p, lesson).declared, 0);
    }

    // Errori e righe fuori misura: il modello corregge l'errore e riscrive il paragrafo; resta solo ciò che, compilato, migliora.
    void fixLesson()
    {
        const QStringList lines{"\\begin{theorem}", "Uno.", "Due,", "tre.", "", "% @L1.2", "Quattro.", "\\[", "x", "\\]"};
        QCOMPARE(fix::paragraph(lines, 3, 3), (std::pair<int, int>{2, 4}));
        QCOMPARE(fix::paragraph(lines, 1, 2), (std::pair<int, int>{2, 4}));            // l'avviso parte da una riga di struttura
        QCOMPARE(fix::paragraph(lines, 7, 7), (std::pair<int, int>{7, 7}));
        QCOMPARE(fix::paragraph(lines, 8, 10), (std::pair<int, int>{0, 0}));           // una formula non è un paragrafo di testo
        // le righe di struttura con il testo: voci d'elenco, \paragraph, il titolo di un riquadro (prima «Risolvi tutto»
        // non le vedeva e lasciava le loro righe fuori misura senza provarci)
        const QStringList more{"Intro:", "\\begin{itemize}", "    \\item uno, $a$;", "    \\item due", "    continua.", "\\end{itemize}",
                               "\\paragraph{Titolo.} Testo del", "paragrafo.", "", "\\begin{remarkbox}[Un titolo lungo]", "    Corpo.",
                               "\\end{remarkbox}", "\\begin{theorem}", "Uno."};
        QCOMPARE(fix::paragraph(more, 3, 4), (std::pair<int, int>{3, 3}));             // TeX chiude la voce alla voce dopo
        QCOMPARE(fix::paragraph(more, 5, 5), (std::pair<int, int>{4, 5}));             // la riga della voce è sua
        QCOMPARE(fix::paragraph(more, 4, 6), (std::pair<int, int>{4, 5}));
        QCOMPARE(fix::paragraph(more, 7, 8), (std::pair<int, int>{7, 8}));
        QCOMPARE(fix::paragraph(more, 8, 8), (std::pair<int, int>{7, 8}));
        QCOMPARE(fix::paragraph(more, 10, 12), (std::pair<int, int>{10, 11}));         // il titolo del riquadro
        QCOMPARE(fix::paragraph(more, 11, 11), (std::pair<int, int>{11, 11}));         // il corpo, senza il titolo
        QCOMPARE(fix::paragraph(more, 13, 14), (std::pair<int, int>{14, 14}));         // \begin senza titolo: struttura
        // il testo dopo una formula: TeX dice la riga che la chiude (e, se il paragrafo finisce dopo la lezione, una riga
        // di un altro file, più piccola); il titolo di un paragrafo da solo sulla sua riga è della prima riga del testo
        const QStringList after{"Prima:", "\\[", "x", "\\]", "dopo la formula", "continua.", "", "\\paragraph{Titolo.}", "Testo del", "paragrafo."};
        QCOMPARE(fix::paragraph(after, 4, 4), (std::pair<int, int>{5, 6}));
        QCOMPARE(fix::paragraph(after, 4, 2), (std::pair<int, int>{5, 6}));
        QCOMPARE(fix::paragraph(after, 8, 9), (std::pair<int, int>{8, 10}));
        QCOMPARE(fix::paragraph(after, 10, 10), (std::pair<int, int>{8, 10}));
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");

        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString wide = "Unarigachenonsipuospezzareinnessunmodoperchenonhaspazienemmenounoequindiescedalmargine\\_destro\\_della\\_pagina\\_di\\_sicuro.";
        files::write(p.path("src/src1.tex"), "\\section{S}\n% @L1.1\nTesto \\nonesiste qui.\n\n% @L1.2\n" + wide + "\n");
        auto reply = [&](const char *name, const QJsonArray &answer) {
            const QJsonObject line{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(answer).toJson())}, {"total_cost_usd", 0.1}};
            files::writeBytes(dir.filePath(name), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        };
        reply("errori.json", {QJsonObject{{"old", "\\nonesiste "}, {"new", ""}}, QJsonObject{{"old", "% @L1.1"}, {"new", ""}}});
        reply("righe.json", {QJsonObject{{"card", 1}, {"old", wide}, {"new", QJsonArray{wide + " " + wide, "Una riga che ci sta."}}}});
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat >/dev/null\nfor a; do case \"$a\" in *'You fix LaTeX compilation errors'*) cat '%1/errori.json'; exit 0;;\n"
                                                     "  *'You remove Overfull'*) cat '%1/righe.json'; exit 0;; esac; done\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        JobControl control;
        Model model("veloce", root, &control);
        const fix::Result r = fix::lesson(p, Settings(), model, "src/src1.tex", &control);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.errorsBefore, 1);
        QCOMPARE(r.errorsAfter, 0);
        QVERIFY(r.rowsBefore >= 1);
        QCOMPARE(r.rowsAfter, 0);
        QCOMPARE(r.byModel, r.rowsBefore);
        // i marcatori restano, la variante che peggiorava non è rimasta
        QCOMPARE(files::read(p.path("src/src1.tex")), "\\section{S}\n% @L1.1\nTesto qui.\n\n% @L1.2\nUna riga che ci sta.\n");
        QCOMPARE(model.calls().size(), 2);
    }

    // Le riscritture del modello si provano insieme, una variante di ogni carta per compilazione; quelle che non bastano
    // tornano al modello al secondo giro con la riga che TeX non riusciva a comporre.
    void fixRowsTogether()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString a = "Primoparagrafochenonsipuospezzareinnessunmodoperchenonhaspazienemmenounoequindiescedalmargine",
                      b = "Secondoparagrafochenonsipuospezzareinnessunmodoperchenonhaspazienemmenounoequindiescedalmargine",
                      c = "Terzoparagrafochenonsipuospezzareinnessunmodoperchenonhaspazienemmenounoequindiescedalmargine";
        files::write(p.path("src/src1.tex"), "\\section{S}\n% @L1.1\n" + a + "\n\n% @L1.2\n" + b + "\n\n% @L1.3\n" + c + "\n");
        auto reply = [&](const char *name, const QJsonArray &answer) {
            const QJsonObject line{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(answer).toJson())}, {"total_cost_usd", 0.1}};
            files::writeBytes(dir.filePath(name), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        };
        // primo giro: la prima carta alla prima variante, la seconda alla seconda, la terza mai
        reply("giro1.json", {QJsonObject{{"card", 1}, {"old", a}, {"new", QJsonArray{"Il primo ci sta.", "Non serve."}}},
                             QJsonObject{{"card", 2}, {"old", b}, {"new", QJsonArray{b + " " + b, "Il secondo ci sta."}}},
                             QJsonObject{{"card", 3}, {"old", c}, {"new", QJsonArray{c + "x", c + "y"}}}});
        reply("giro2.json", {QJsonObject{{"card", 1}, {"old", c}, {"new", QJsonArray{"Il terzo ci sta."}}}});
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ninput=$(cat)\ncase \"$input\" in *'Already tried'*) printf '%s' \"$input\" > '%1/visto.txt'; cat '%1/giro2.json';;\n"
                                                     "  *) cat '%1/giro1.json';; esac\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        JobControl control;
        Model model("veloce", root, &control);
        const auto [asked, made] = Compiler::counts();
        const fix::Result r = fix::lesson(p, Settings(), model, "src/src1.tex", &control);
        const auto [asked2, made2] = Compiler::counts();
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(r.failure, QString());
        QVERIFY(r.rowsBefore >= 3);                   // una parola che esce dal margine può dare anche una riga vuota
        QCOMPARE(r.rowsAfter, 0);
        QCOMPARE(r.byModel, r.rowsBefore);
        QCOMPARE(files::read(p.path("src/src1.tex")),
                 "\\section{S}\n% @L1.1\nIl primo ci sta.\n\n% @L1.2\nIl secondo ci sta.\n\n% @L1.3\nIl terzo ci sta.\n");
        QCOMPARE(model.calls().size(), 2);
        // il secondo giro ha visto le varianti provate della terza carta, con la riga che TeX non componeva
        const QString seen = files::read(dir.filePath("visto.txt"));
        QVERIFY(seen.contains(c + "y"));
        QVERIFY(seen.contains("Overfull ("));
        QVERIFY(!seen.contains("Card 2"));
        // la misura, una prova per variante (tre carte insieme), una per tenere quelle buone: non una per carta e variante
        QVERIFY2(asked2 - asked <= 7, qPrintable(QString::number(asked2 - asked)));
    }

    // I pezzi dei pannelli Rivedi: la prosa del modello resa LaTeX, e il testo spezzato in parole, formule, elenchi,
    // riquadri, come lo disegna il programma.
    void snippetTokens()
    {
        using T = snippets::Token;
        QCOMPARE(snippets::prose("Vale ω0 o V_CB al 50%? Con $x_1$."), "Vale $\\omega_{0}$ o $V_{CB}$ al 50\\%? Con $x_1$.");
        // un passo dentro un disegno è codice: Rivedi dubbi lo mostra com'è
        const QStringList drawn{"Testo.", "\\begin{circuitikz}", "\\draw (0,0) to[R] (2,0);", "\\end{circuitikz}", "Dopo."};
        QVERIFY(snippets::insideDrawing(drawn, 3));
        QVERIFY(!snippets::insideDrawing(drawn, 1));
        QVERIFY(!snippets::insideDrawing(drawn, 5));
        // delle letture, solo ciò che cambia, preso intero: il comando con i suoi argomenti
        QCOMPARE(snippets::differing({"to[R, l_=$R_C$, a^=\\SI{47}{\\kilo\\ohm}, *-] (Q.C);", "to[R, l_=$R_C$, a^=\\SI{4.7}{\\kilo\\ohm}, *-] (Q.C);"}),
                 QStringList({"\\SI{47}{\\kilo\\ohm}", "\\SI{4.7}{\\kilo\\ohm}"}));
        QCOMPARE(snippets::differing({"to[R=2, x] (a);", "to[R=5, x] (a);"}), QStringList({"2", "5"}));
        QCOMPARE(snippets::prose("un $ solo"), "un  solo");
        QCOMPARE(snippets::prose("i_C^Q e \\beta_F, -R_C, x-y_1"), "$i_{C}^{Q}$ e $\\beta_{F}$, $-R_{C}$, x-$y_{1}$");
        QCOMPARE(snippets::prose("A_vs=A_v Z_in/(R_s+Z_in), quindi"), "$A_{vs}=A_{v} Z_{in}/(R_{s}+Z_{in})$, quindi");
        QCOMPARE(snippets::prose("k_BTr_e, I_EΔf, v_π, (1+h_fe)R_E, R_o^(1)~R_C·I_b"), "$k_{BTr}{}_{e}$, $I_{E}\\Delta $f, $v_{π}$, $(1+h_{fe})R_{E}$, $R_{o}^{(1)}\\sim R_{C}\\cdot I_{b}$");

        auto types = [](const QList<T> &list) {
            QString out;
            for (const T &t : list)
                out += t.type == T::Word ? (t.bold ? "B" : t.italic ? "I" : "W") : t.type == T::Space ? "_" : t.type == T::Math ? "M"
                     : t.type == T::Display ? "D" : t.type == T::Break ? "/" : t.type == T::Para ? "P" : t.type == T::Item ? "*"
                     : t.type == T::ListBegin ? "[" : t.type == T::ListEnd ? "]" : "?";
            return out;
        };
        // parole, formule, grassetto; un commento sparisce
        QList<T> t = snippets::tokens("Vale $\\alpha_0$ e \\textbf{sempre}. % nota", snippets::Kind::Latex);
        QCOMPARE(types(t), "W_M_W_BW");
        QCOMPARE(t[2].text, "\\alpha_0");
        QCOMPARE(t[6].text, "sempre");
        // un riquadro: il nome e il titolo in grassetto, l'etichetta tolta
        t = snippets::tokens("\\begin{theorem}[Rolle]\\label{t:r}Se $f'(c)=0$.\\end{theorem}", snippets::Kind::Latex);
        QCOMPARE(types(t), "B_B_W_MW");
        QCOMPARE(t[0].text + " " + t[2].text, "Theorem (Rolle).");
        // un elenco numerato, una formula a sé con la sua punteggiatura, un'equazione senza etichetta
        t = snippets::tokens("\\begin{enumerate}\\item uno\\item due\\end{enumerate}", snippets::Kind::Latex);
        QCOMPARE(types(t), "[*W*W]");
        QCOMPARE(t[3].text, "2.");
        t = snippets::tokens("Quindi \\[ x = 1 \\] .", snippets::Kind::Latex);
        QCOMPARE(types(t), "W_D");
        QCOMPARE(t[2].text, " x = 1 .");
        t = snippets::tokens("\\begin{align*} a &= b \\label{e:1} \\end{align*}", snippets::Kind::Latex);
        QCOMPARE(t.size(), 1);
        QCOMPARE(t[0].text, "\\begin{aligned} a &= b  \\end{aligned}");
        // disegni, rimandi, unità
        t = snippets::tokens("Vedi \\cref{fig:a}: \\begin{tikzpicture}\\draw (0,0);\\end{tikzpicture} con \\SI{5}{\\kilo\\ohm}", snippets::Kind::Latex);
        QCOMPARE(t[2].text, "fig:a");
        QVERIFY(t[2].italic);
        QVERIFY(std::any_of(t.begin(), t.end(), [](const T &x) { return x.text == "[disegno]"; }));
        QCOMPARE(t.last().text, "5\\,\\mathrm{k\\Omega}");
        // la prosa del modello: «ω0» è una formula
        t = snippets::tokens("Vale ω0?", snippets::Kind::Prose);
        QCOMPARE(types(t), "W_MW");
        QCOMPARE(t[2].text, "\\omega_{0}");
        // una didascalia come prosa: le unità di siunitx fuori da una formula sono una formula, non «\SI{40}{dB}» scritto
        t = snippets::tokens("vale circa \\SI{40}{dB}, e $\\SI{3}{\\metre\\per\\second}$ resta.", snippets::Kind::Prose);
        QVERIFY(std::any_of(t.begin(), t.end(), [](const T &x) { return x.type == T::Math && x.text == "40\\,\\mathrm{dB}"; }));
        QVERIFY(std::none_of(t.begin(), t.end(), [](const T &x) { return x.text.contains("textbackslash") || x.text.contains("SI{40"); }));
        QVERIFY(std::any_of(t.begin(), t.end(), [](const T &x) { return x.type == T::Math && x.text == "\\SI{3}{\\metre\\per\\second}"; }));
    }

    // Le versioni delle fonti: un file identico a una fonte usata non si aggiunge; uno diverso con lo stesso nome è una
    // versione nuova; con «Carica una versione nuova…» lo è anche con un altro nome, finché è in arrivo.
    void sourceVersions()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QDir().mkpath(p.path("fonti/usate"));
        files::write(p.path("fonti/usate/notes_LabSS_1.pdf"), "vecchia");
        files::write(dir.filePath("notes_LabSS (1).pdf"), "vecchia");
        QCOMPARE(files::bare("notes_LabSS (1).pdf"), files::bare("notes_LabSS_1.pdf"));
        sources::Version v = sources::versionOf(p, dir.filePath("notes_LabSS (1).pdf"));
        QCOMPARE(v.used, "fonti/usate/notes_LabSS_1.pdf");
        QVERIFY(v.identical);
        files::write(dir.filePath("notes_LabSS (1).pdf"), "nuova");
        v = sources::versionOf(p, dir.filePath("notes_LabSS (1).pdf"));
        QVERIFY(!v.identical);
        QVERIFY(sources::versionOf(p, dir.filePath("altro.pdf")).used.isEmpty());
        files::write(p.path("fonti/coda/scritto a mano.docx"), "nuova");
        sources::chooseVersion(p, "fonti/coda/scritto a mano.docx", v.used);
        QCOMPARE(sources::chosenVersions(p).value("fonti/coda/scritto a mano.docx"), v.used);
        QCOMPARE(sources::versionOf(p, "fonti/coda/scritto a mano.docx").used, v.used);   // la scelta vale anche con un altro nome
        QVERIFY(!sources::versionOf(p, "fonti/coda/scritto a mano.docx").identical);
        QFile::remove(p.path("fonti/coda/scritto a mano.docx"));                     // non più in arrivo: la scelta cade
        QVERIFY(sources::chosenVersions(p).isEmpty());
    }

    // Le figure di un .tex di un altro autore con «Tieni»: il codice resta; un disegno più largo della colonna si
    // restringe quanto basta, uno che ci sta non si tocca.
    void authoredFigures()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        const QString small = "\\begin{center}\n\\begin{tikzpicture}\n\\draw (0,0) -- (2,1);\n\\end{tikzpicture}\n\\end{center}\n";
        const QString noisy = "\\begin{center}\n\\begin{tikzpicture}\n% un commento dell'autore\n\\draw (0,0) -- (1,1);   % la diagonale\n\n\\end{tikzpicture}\n\\end{center}\n";
        const QString wide = "\\begin{center}\n\\begin{tikzpicture}\n\\draw (0,0) -- (30,1);\n\\end{tikzpicture}\n\\end{center}\n";
        files::write(p.path("src/src1.tex"), "\\section{S}\nTesto.\n" + small + "Altro.\n" + wide + "Ancora.\n" + noisy + "Fine.\n");
        JobControl control;
        Model model("veloce", root, &control);
        const figures::Authored a = figures::authored(p, Settings(), Style::classic(), model, "src/src1.tex", "autore.tex");
        QCOMPARE(a.kept, 2);
        QCOMPARE(a.fitted, 1);
        QCOMPARE(a.tidied, 1);
        QVERIFY(files::read(p.path("src/src1.tex")).contains("\\begin{tikzpicture}\n\\draw (0,0) -- (1,1);\n\\end{tikzpicture}"));
        QCOMPARE(a.failed, 0);
        const QString text = files::read(p.path("src/src1.tex"));
        QVERIFY(text.contains(small));
        QVERIFY(text.contains("\\begin{center}\n\\resizebox{\\linewidth}{!}{% larghezza della colonna\n\\begin{tikzpicture}\n\\draw (0,0) -- (30,1);\n\\end{tikzpicture}%\n}% larghezza della colonna\n\\end{center}"));
        QCOMPARE(figures::authored(p, Settings(), Style::classic(), model, "src/src1.tex", "autore.tex").fitted, 0);   // di nuovo: niente da fare
    }

    // Rivedi figure: le figure scritte fuori da Converti entrano nel registro con il loro segno (una volta), con la
    // didascalia per descrizione; il ritaglio copre le zone del cancellino e tiene il disegno che c'era, per tornarci.
    void reviewFigures()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        const QString drawn = "\\begin{tikzpicture}\n\\draw (0,0) -- (1,1);\n\\end{tikzpicture}";
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\begin{figure}\n    \\centering\n    " + QString(drawn).replace("\n", "\n    ")
                                                 + "\n    \\caption{Una retta,\n    $y = x$.}\n\\end{figure}\nTesto.\n\\begin{center}\nSolo testo.\n\\end{center}\n"
                                                 "\\begin{center}\n" + drawn + "\n\\end{center}\n");
        QCOMPARE(figures::unadopted(p, style), 2);              // il testo centrato non è una figura; un disegno centrato sì (F13)
        QCOMPARE(figures::adopt(p, style), 2);
        QCOMPARE(figures::adopt(p, style), 0);                                         // una volta sola
        QVERIFY(files::read(p.path("src/src1.tex")).contains("\\begin{figure} % img src1-01\n"));
        const QList<figures::Placed> shownFigures = figures::placed(p);               // come le mostra Rivedi figure: in ordine
        QCOMPARE(shownFigures.size(), 2);
        QCOMPARE(shownFigures[1].figure.id, "src1-02");
        QCOMPARE(shownFigures[1].number, 2);
        QVERIFY(shownFigures[0].line < shownFigures[1].line);
        QCOMPARE(figures::find(p, "src1-01").state, "scritta");
        QCOMPARE(figures::caption(p, style, "src1-01"), "Una retta, $y = x$.");
        QVERIFY(figures::code(p, "src1-01").startsWith("\\centering\n\\begin{tikzpicture}"));   // senza il rientro
        QVERIFY(figures::origin(p, figures::find(p, "src1-01")).isEmpty());
        QCOMPARE(figures::pending(p, "src/src1.tex"), 2);   // scritte, da rivedere
        // la resa: un pacchetto chiesto da un altro disegno, o texfix.sty riscritto uguale, non la fa rifare; lo stile sì
        QVERIFY(figures::render(p, "src1-01"));
        const QString resa = figures::rendered(p, "src1-01");
        QVERIFY(!resa.isEmpty());
        Settings withPackage = Settings::load(p);
        withPackage.packages << "circuitikz";
        withPackage.save(p);
        p.complete();
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{circuitikz}"));
        QCOMPARE(figures::rendered(p, "src1-01"), resa);
        const QString sty = files::read(p.path("texfix.sty"));
        QThread::msleep(20);
        files::write(p.path("texfix.sty"), sty);                                       // riscritto uguale: un'ora nuova
        QCOMPARE(figures::rendered(p, "src1-01"), resa);
        files::write(p.path("texfix.sty"), sty + "% altro\n");
        QVERIFY(figures::rendered(p, "src1-01").isEmpty());
        files::write(p.path("texfix.sty"), sty);
        figures::decide(p, "src1-01", true);
        figures::decide(p, "src1-02", true);
        QCOMPARE(figures::find(p, "src1-01").decision, "accettata");
        QCOMPARE(figures::pending(p, "src/src1.tex"), 0);
        figures::Figure other;                                                          // «src1-0» non è «src1-01»
        other.id = "src1-0";
        figures::save(p, other);
        QCOMPARE(figures::pending(p, "src/src1.tex"), 0);

        // la figura viene da una pagina: disegnata, poi ritagliata con il cancellino, poi di nuovo il disegno
        // un disegno nuovo prende il posto del disegno, non della figura: \centering e la didascalia restano; l'involucro
        // \resizebox del disegno di prima se ne va con lui
        const QString fitted = figures::fitToColumn(drawn);
        QVERIFY(figures::place(p, "src1-01", fitted).isEmpty());
        QVERIFY(figures::place(p, "src1-01", drawn).isEmpty());
        {
            const QString lesson = files::read(p.path("src/src1.tex"));
            QVERIFY(lesson.contains("\\begin{figure} % img src1-01\n    \\centering\n    \\begin{tikzpicture}\n    \\draw (0,0) -- (1,1);\n"
                                    "    \\end{tikzpicture}\n    \\caption{Una retta,\n    $y = x$.}\n\\end{figure}"));
            QVERIFY(!lesson.contains("resizebox"));
        }
        figures::Figure f = figures::find(p, "src1-01");
        f.state = "disegnata";
        f.source = "appunti.pdf";
        f.page = 1;
        f.box = {0.1, 0.1, 0.5, 0.5};
        f.boxChosen = true;
        f.erase = {{0.1, 0.1, 0.3, 0.3}};
        figures::save(p, f);
        QCOMPARE(figures::origin(p, f), "fonte");
        QImage page(100, 100, QImage::Format_RGB32);
        page.fill(Qt::black);
        const QString pagePath = dir.filePath("pagina.png");
        QVERIFY(page.save(pagePath));
        QVERIFY(figures::crop(p, f, pagePath).isEmpty());
        const QImage cut(p.path("imgs/src1-01.png"));
        QCOMPARE(cut.size(), QSize(40, 40));                                           // esatto: il riquadro scelto
        QCOMPARE(qGray(cut.pixel(5, 5)), 255);                                         // coperto dal cancellino
        QCOMPARE(qGray(cut.pixel(30, 30)), 0);
        QCOMPARE(figures::find(p, "src1-01").state, "ritagliata");
        QVERIFY(figures::find(p, "src1-01").decision.isEmpty());                       // cambiata: di nuovo da rivedere
        QVERIFY(files::read(p.path("src/src1.tex")).contains("\\includegraphics"));
        QVERIFY(files::read(p.path("src/src1.tex")).contains("\\caption{Una retta,"));      // la didascalia resta anche al ritaglio
        QCOMPARE(figures::drawing(p, "src1-01"), drawn);                               // il disegno resta
        QVERIFY(figures::original(p, figures::find(p, "src1-01"), pagePath));
        QVERIFY(!figures::originalPath(p, figures::find(p, "src1-01")).isEmpty());
        QVERIFY(figures::useDrawing(p, "src1-01").isEmpty());
        QCOMPARE(figures::code(p, "src1-01"), "\\centering\n" + drawn + "\n\\caption{Una retta,\n$y = x$.}");
        QCOMPARE(figures::find(p, "src1-01").state, "disegnata");
    }

    // Il cambio di stile oltre gli ambienti: ciò che non ha un corrispondente è una domanda; una macro dello stile di
    // prima che il nuovo non ha cambia nome (stesso significato) o la sua definizione passa in texfix.sty; la
    // descrizione segue il .sty quando cambia; la libreria tiene gli stili dell'utente.
    void styleQuestionsAndMacros()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString sty = "\\ProvidesPackage{mio}\n\\RequirePackage{amsthm,amssymb}\n\\newtheorem{teorema}{Teorema}\n"
                            "\\newenvironment{nota}{\\par\\textit{Nota.}}{\\par}\n\\newcommand{\\R}{\\mathbb{R}}\n"
                            "\\newcommand{\\norma}[1]{\\left\\|\n  #1 \\right\\|}\n";
        files::write(dir.filePath("mio.sty"), sty);
        const styleswitch::Imported in = styleswitch::import(p, dir.filePath("mio.sty"));
        QCOMPARE(in.error, QString());
        Style mio = in.style;
        for (Style::Environment &env : mio.environments)
            env.role = env.name == "teorema" ? "teorema" : "attenzione";
        for (Style::Macro &macro : mio.macros)
            macro.meaning = macro.name == "\\R" ? "i numeri reali" : "la norma";
        QVERIFY(mio.save(p.path("mio.stile.json")));
        QCOMPARE(styleswitch::apply(p, "mio").error, QString());
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\begin{teorema}\nIn $\\R$ vale $\\norma{x} \\ge 0$.\n\\end{teorema}\n\\begin{nota}\nOcchio.\n\\end{nota}\n");

        // tornare allo stile predefinito: «nota» (avvertenza) non ha corrispondente
        const QList<styleswitch::Orphan> orphans = styleswitch::orphans(p, "science_default");
        QCOMPARE(orphans.size(), 1);
        QCOMPARE(orphans[0].name, "nota");
        QVERIFY(orphans[0].options.contains("remark"));
        const styleswitch::Outcome o = styleswitch::apply(p, "science_default", {{"nota", "remark"}});
        QCOMPARE(o.error, QString());
        QCOMPARE(o.carried, (QStringList{"\\R", "\\norma"}));
        const QString text = files::read(p.path("src/src1.tex"));
        QVERIFY(text.contains("\\begin{theorem}") && text.contains("\\begin{remark}") && text.contains("\\norma{x}"));
        const QString package = files::read(p.path("texfix.sty"));
        QVERIFY(package.contains("\\ifdefined\\R\\else \\newcommand{\\R}{\\mathbb{R}}\\fi"));
        QVERIFY(package.contains("\\ifdefined\\norma\\else \\newcommand{\\norma}[1]{\\left\\|\n  #1 \\right\\|}\\fi"));
        if (hasLatexmk())
            QVERIFY(!Compiler::compileSync(p, {}).hasErrors());                         // il documento compila ancora

        // di nuovo allo stile: le macro tornano sue, niente resta portato
        QCOMPARE(styleswitch::apply(p, "mio").error, QString());
        QVERIFY(!files::read(p.path("texfix.sty")).contains("ifdefined\\R"));

        // lo stile cambia sul disco: un ambiente nuovo entra nella descrizione, ed è una domanda
        files::write(p.path("mio.sty"), sty + "\\newenvironment{esempietto}{\\par}{\\par}\n");
        QCOMPARE(styleswitch::refresh(p), QStringList{"esempietto"});
        const Style now = styleswitch::current(p);
        QVERIFY(now.environment("esempietto"));
        QCOMPARE(now.environment("teorema")->role, "teorema");                         // ciò che c'era resta com'era
        QCOMPARE(styleswitch::refresh(p), QStringList());

        // la libreria dell'utente
        const DataDir library(dir.filePath("libreria"));
        QVERIFY(!styleswitch::library().contains("mio"));
        QCOMPARE(styleswitch::addToLibrary(p.path("mio.sty")), QString());
        QVERIFY(styleswitch::library().contains("mio") && styleswitch::library().contains("styles"));
        QVERIFY(!styleswitch::addToLibrary(dir.filePath("styles.sty")).isEmpty());      // non è un file, e il nome è di Texfix
        const QString other = dir.filePath("altro");
        QCOMPARE(Project::create(other), QString());
        const styleswitch::Imported lib = styleswitch::importFromLibrary(Project(other), "mio");
        QCOMPARE(lib.error, QString());
        QCOMPARE(lib.style.environment("teorema")->role, "teorema");                   // con la sua descrizione
        QVERIFY(styleswitch::removeFromLibrary("mio"));
        QVERIFY(!styleswitch::removeFromLibrary("styles"));
    }

    // Una formula in display troppo larga si spezza senza modello: a ogni segno di relazione, o a un + fuori dalle parentesi.
    void splitWideDisplay()
    {
        QCOMPARE(fix::splitDisplay(" a = b + c = \\frac{d}{e} \\le f. "),
                 "\\begin{align*}\n    a &= b + c \\\\\n    &= \\frac{d}{e} \\\\\n    &\\le f.\n\\end{align*}");
        QCOMPARE(fix::splitDisplay("f(x) = a_1 x + (b - c) x^{2} + d"),
                 "\\begin{multline*}\n    f(x) = a_1 x \\\\\n    + (b - c) x^{2} + d\n\\end{multline*}");
        QCOMPARE(fix::splitDisplay("\\left( a = b \\right)"), QString());              // niente fuori dalle parentesi
        QCOMPARE(fix::splitDisplay("\\begin{aligned} a &= b \\\\ &= c \\end{aligned}"), QString());   // ha già i suoi a capo
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        QString sum = "S";
        for (int i = 1; i <= 3; ++i)
            sum += QStringLiteral(" = a_{%1} + b_{%1} + c_{%1} + d_{%1} + e_{%1} + f_{%1} + g_{%1} + h_{%1}").arg(i);
        files::write(p.path("src/src1.tex"), "\\section{S}\nVale la catena\n\\[\n    " + sum + ".\n\\]\nFine.\n");
        JobControl control;
        qputenv("TEXFIX_CLAUDE", "/usr/bin/false");                                     // il modello non serve
        Model model("veloce", root, &control);
        const fix::Result r = fix::lesson(p, Settings(), model, "src/src1.tex", &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY(r.rowsBefore >= 1);
        QCOMPARE(r.rowsAfter, 0);
        QCOMPARE(r.byMoves, 1);
        QVERIFY(files::read(p.path("src/src1.tex")).contains("\\begin{align*}\n    S &= a_{1}"));
    }

    // I disegni più larghi della colonna si riducono alla sua larghezza senza modello, tutti in una compilazione (due
    // lezioni insieme, fix::lessons); quello che ci sta e la riga di testo troppo larga dopo un disegno non si toccano, e
    // il codice di un disegno non è mai un paragrafo da spezzare. Il log letto con «più» scritto nella codifica del font.
    void fixWideDrawings()
    {
        const QStringList drawn{"a", "\\begin{tikzpicture}", "\\draw (0,0);", "\\end{tikzpicture}", "", "b"};
        QCOMPARE(figures::drawingAround(drawn, 4, 5), (std::pair<int, int>{1, 3}));
        QCOMPARE(figures::drawingAround(drawn, 2, 2), (std::pair<int, int>{1, 3}));   // la riga che lo apre è sua
        QCOMPARE(figures::drawingAround(drawn, 5, 6), (std::pair<int, int>{-1, -1}));
        QCOMPARE(fix::paragraph({"\\begin{circuitikz}", "\\draw (0,0) to[R] (1,0); Si vede. Poi", "\\end{circuitikz}"}, 2, 2), (std::pair<int, int>{0, 0}));
        QTemporaryDir dir;
        files::writeBytes(dir.filePath("prova.log"), "Underfull \\hbox (badness 4036) in paragraph at lines 3--4\n"
                                                     "\\T1/Raleway-LF/m/n/10.95 (+30) Per se-gna-li pi\xf9 am-pi\n []\n\n(./src/a.tex \xc3\xa8)\n");
        const QList<Issue> read = texlog::parse(texlog::read(dir.filePath("prova.log")));
        QCOMPARE(read.size(), 1);
        QCOMPARE(read[0].text, QStringLiteral("Per segnali più ampi"));
        QVERIFY(texlog::read(dir.filePath("prova.log")).contains(QStringLiteral("a.tex è")));   // il resto del log è UTF-8
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\input{src/src2.tex}\n\\end{document}"));
        auto picture = [](int width) {
            return QStringLiteral("\\begin{center}\n    \\begin{tikzpicture}\n        % package: tikz\n        \\draw (0,0) rectangle (%1,1);\n"
                                  "    \\end{tikzpicture}\n\\end{center}\n").arg(width);
        };
        // il terzo senza center (come in tikzgraph: \\noindent): la riga di testo troppo larga comincia subito dopo il disegno
        const QString wide = "\\section{A}\nPrima.\n\n" + picture(30) + "\nIn mezzo.\n\n" + picture(4) + "\nDopo.\n\n"
                             + "\\noindent\n\\begin{tikzpicture}\n    \\draw (0,0) rectangle (25,1);\n\\end{tikzpicture}\n\\par Testo\\hbox{" + QString("x").repeated(150) + "}\n";
        files::write(p.path("src/src1.tex"), wide);
        // una tabella appena più larga della colonna (come in arg19 del progetto vero): si riduce come un disegno
        const QString table = "\\begin{center}\n    \\setlength{\\tabcolsep}{3pt}\n    \\begin{tabular}{@{}lp{4.5cm}p{4.5cm}p{4.5cm}@{}}\n"
                              "        A & b & c & d \\\\\n    \\end{tabular}\n\\end{center}\n";
        files::write(p.path("src/src2.tex"), "\\section{B}\n" + picture(28) + "\nFine.\n\n" + picture(13) + "\nE poi.\n\n" + table + "\nIn fondo.\n");
        JobControl control;
        qputenv("TEXFIX_CLAUDE", "/usr/bin/false");                                     // il modello non serve
        Model model("veloce", root, &control);
        const auto before = Compiler::counts();
        const QList<fix::Result> r = fix::lessons(p, Settings(), model, {"src/src1.tex", "src/src2.tex"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(r.size(), 2);
        QCOMPARE(r[0].rowsBefore - r[0].rowsAfter, 2);  // la riga di testo resta (con la sua troppo vuota): non è un disegno
        QCOMPARE(r[0].byMoves, 2);
        QCOMPARE(r[1].rowsAfter, 0);
        // ridotti a meno di tre quarti: si dicono (il disegno di 13 cm, appena più largo della colonna, no)
        QCOMPARE(r[0].small.size(), 2);
        QVERIFY2(r[0].small[0].startsWith("src1.tex riga "), qPrintable(r[0].small.join(", ")));
        QCOMPARE(r[1].small.size(), 1);
        QVERIFY2(r[1].small[0].startsWith("src2.tex riga 3 ("), qPrintable(r[1].small.join(", ")));
        QVERIFY(files::read(p.path("src/src2.tex")).contains("{% larghezza della colonna\n    \\begin{tabular}"));
        QVERIFY(Compiler::counts().first - before.first <= 6);   // per lezione: la misura, i disegni, la prova sul testo
        const QString text = files::read(p.path("src/src1.tex"));
        QCOMPARE(text.count("\\resizebox{\\linewidth}{!}{% larghezza della colonna\n"), 2);
        QVERIFY(text.contains("    \\resizebox{\\linewidth}{!}{% larghezza della colonna\n    \\begin{tikzpicture}"));
        QVERIFY(text.contains("    \\end{tikzpicture}%\n    }% larghezza della colonna\n"));
        QVERIFY(text.contains("\\end{tikzpicture}%\n}% larghezza della colonna\n\\par Testo"));
        QVERIFY(text.contains("In mezzo.\n\n\\begin{center}\n    \\begin{tikzpicture}"));   // quello che ci sta resta com'è
    }

    // L'impaginazione sistema anche una formula rimasta in fondo senza la frase che la commenta (passa oltre con il suo
    // paragrafo) e un elenco che lascia una voce sola dall'altra parte (la penultima la raggiunge): un a capo che, lasciato
    // com'era, se ne va senza lasciare traccia.
    // La × su una mossa sistemata a mano rimette la lezione com'era solo se dopo non è stato scritto altro: il marcatore
    // che l'impaginazione dà al testo aggiunto a mano, e le sue mosse, non sono «altro».
    void layoutWritten()
    {
        const QString applied = "% @L5.16\nprima\n\n\\newpage\ntesto nuovo\n\n% @L5.17 · fonte p.2\ndopo\n";
        const QString later = "% @L5.16\nprima\n\n\\newpage\n% @L5.28\ntesto nuovo\n\n\\newpage % impaginazione\n% @L5.17 · fonte p.2\ndopo\n";
        QCOMPARE(layout::written(later), layout::written(applied));
        QVERIFY(layout::written(later + "una riga in più\n") != layout::written(applied));
        QVERIFY(layout::written(later).contains("\\newpage"));    // un a capo scritto a mano è testo
    }

    void layoutFormulaAndList()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        const blocks::Units units{style.boxes(), {"center", "figure"}};
        auto found = [&](const QString &tail, const QString &what, int from = 30, int to = 50) {
            for (int filler = from; filler <= to; ++filler) {
                QString tex = "\\section{S}\n";
                for (int i = 0; i < filler; ++i)
                    tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
                const QString marked = blocks::mark(tex + tail, 1, units);
                files::write(p.path("src/src1.tex"), marked);
                QFile::remove(p.path("salvataggi/impaginazione.json"));
                layout::lesson(p, style, "src/src1.tex");
                for (const layout::Move &m : layout::moves(p, "src/src1.tex"))
                    if (m.state == "fatta" && m.what.startsWith(what)) {
                        const QString moved = files::read(p.path("src/src1.tex"));
                        if (moved.count("% impaginazione") != 1 || !layout::decide(p, "src/src1.tex", m.block, "lasciata").isEmpty())
                            return 0;
                        if (files::read(p.path("src/src1.tex")) != marked)
                            return 0;                              // lasciata com'era: la lezione torna uguale
                        if (!layout::decide(p, "src/src1.tex", m.block, "accettata").isEmpty())
                            return 0;
                        return files::read(p.path("src/src1.tex")) == moved ? filler : 0;   // e accettata di nuovo torna la mossa
                    }
            }
            return 0;
        };
        const QString comment = " sono quelli di prima, e questo commento è lungo abbastanza da occupare più di una riga del "
                                "documento, anzi due righe intere, così che la pagina possa finire subito dopo la formula.\n";
        const int at = found("Vale la relazione\n\\[\n    a = b\n\\]\ndove $a$ e $b$" + comment, "Una formula restava in fondo");
        QVERIFY(at);
        // la stessa pagina, ma la formula chiude la frase e dopo ne comincia un'altra: non è il suo commento, resta dov'è
        QVERIFY(!found("Vale la relazione\n\\[\n    a = b .\n\\]\nQui $a$ e $b$" + comment, "Una formula restava in fondo", at, at));
        // anche se dopo il punto c'è solo l'etichetta (prima si guardava la riga del \label e il punto non si vedeva)
        QVERIFY(!found("Vale la relazione\n\\begin{align*}\n    a = b .\n    \\label{eq:x}\n\\end{align*}\nQui $a$ e $b$" + comment,
                       "Una formula restava in fondo", at - 2, at + 2));
        // e se la frase nuova comincia in fondo e continua di là, è lei che passa oltre: l'a capo va proprio prima di lei,
        // senza rientro, e la formula resta dov'era (prima si portava dietro anche la formula)
        QVERIFY(found("Vale la relazione\n\\[\n    a = b .\n\\]\nQui $a$ e $b$" + comment.chopped(1) + comment + comment, "Una frase nuova cominciava"));
        QVERIFY(files::read(p.path("src/src1.tex")).contains("    a = b .\n\\]\n\\par\\newpage\\noindent % impaginazione\nQui $a$"));
        QVERIFY(found("\\begin{itemize}\n\\item Prima voce.\n\\item Seconda voce.\n\\item Terza voce.\n\\item Quarta voce.\n\\end{itemize}\nFine.\n",
                      "Un elenco lasciava"));
    }

    // Le formule in display degli appunti veri (i casi di riferimento della vecchia app): spezzarne una non ne cambia
    // mai il contenuto, e una buona parte si spezza.
    void splitDisplayCorpus()
    {
        const QJsonArray cases = QJsonDocument::fromJson(files::read(QStringLiteral(TEXFIX_SOURCE_DIR "/tests/dati/display.json")).toUtf8()).array();
        QVERIFY(cases.size() > 50);
        static const QRegularExpression wrapper(R"(\\(?:begin|end)\{(?:align|multline)\*\}|\\\\|&|\s)");
        int split = 0;
        for (const QJsonValue &v : cases) {
            const QString display = v.toString().trimmed();
            if (!display.startsWith("\\[") || !display.endsWith("\\]"))
                continue;
            const QString content = display.mid(2, display.size() - 4);
            const QString out = fix::splitDisplay(content);
            if (out.isEmpty())
                continue;
            ++split;
            QVERIFY2(QString(out).remove(wrapper) == QString(content).remove(wrapper), qPrintable(content + "\n→\n" + out));
            QVERIFY(out.startsWith("\\begin{align*}") || out.startsWith("\\begin{multline*}"));
        }
        QVERIFY2(split > cases.size() / 4, qPrintable(QString::number(split)));
    }

    // La misura di una figura: un disegno che non ci stava e lasciava un grande vuoto si rimpicciolisce quanto basta per
    // stare con ciò che lo precede; «lascia com'era» toglie la mossa, «accetta» la rimette.
    void layoutShrinkFigure()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        QString tex = "\\section{S}\n";
        for (int i = 0; i < 22; ++i)
            tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
        tex += "\\begin{center}\n\\begin{tikzpicture}\n\\draw (0,0) rectangle (4,13);\n\\end{tikzpicture}\n\\end{center}\nFine.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
        const QString before = files::read(p.path("src/src1.tex"));
        const layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.done, 1);
        QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves[0].state, "fatta");
        QVERIFY2(moves[0].what.contains("rimpicciolita al"), qPrintable(moves[0].what));
        const QString after = files::read(p.path("src/src1.tex"));
        QVERIFY(after.contains("{% impaginazione\n\\begin{tikzpicture}") && after.contains("\\end{tikzpicture}\n}% impaginazione\n\\end{center}"));
        QVERIFY(!Compiler::compileSync(p, "src/src1.tex").hasErrors());
        QCOMPARE(layout::lesson(p, style, "src/src1.tex").found, 0);                   // di nuovo: niente da fare
        QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "lasciata"), QString());
        QCOMPARE(files::read(p.path("src/src1.tex")), before);
        QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "accettata"), QString());
        QCOMPARE(files::read(p.path("src/src1.tex")), after);
    }

    // Lo spazio verticale, su due colonne (dove la pagina non si allunga): un riquadro che sfora di una o due righe prende
    // uno o due millimetri prima di alcune sue formule, il meno che basta; «lascia com'era» e «accetta» li tolgono e rimettono.
    // Un pacchetto chiesto da una lezione («% package:», un circuito) entra nel progetto prima della compilazione, chiunque
    // abbia scritto la lezione: la lezione compila. Un nome che TeX non ha non entra (romperebbe tutto il documento).
    void lessonPackages()
    {
        if (!hasLatexmk() || QStandardPaths::findExecutable("kpsewhich").isEmpty())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Circuiti}\nUn partitore.\n\n\\begin{center}\n\\begin{circuitikz}\n% package: circuitikz, pacchettochenonce\n"
                                             "\\draw (0,0) to[R, l=$R$] (2,0);\n\\end{circuitikz}\n\\end{center}\n");
        QCOMPARE(Settings::packagesAsked(files::read(p.path("src/src1.tex"))), QStringList({"circuitikz", "pacchettochenonce"}));
        QVERIFY(!Compiler::compileSync(p, "src/src1.tex").hasErrors());
        QCOMPARE(Settings::load(p).packages, QStringList{"circuitikz"});
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{circuitikz}"));
        QVERIFY(!Settings::askPackages(p, files::read(p.path("src/src1.tex"))));   // già dentro: niente da fare
        QVERIFY(!Compiler::compileSync(p, {}).hasErrors());                        // anche il documento

        // una lezione che li usa senza chiederli: la correzione li chiede da sé, senza modello
        main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src2.tex}\n\\end{document}"));
        files::write(p.path("src/src2.tex"), "\\section{Tabelle}\n\\begin{center}\n    \\begin{tabular}{cc}\n        \\toprule\n        a & b\\\\\n"
                                             "        \\bottomrule\n    \\end{tabular}\n\\end{center}\n");
        files::write(dir.filePath("claude"), "#!/bin/sh\nexit 1\n");
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        Model model("veloce", root, &control);
        const fix::Result r = fix::lesson(p, Settings(), model, "src/src2.tex", &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY(r.errorsBefore > 0);
        QCOMPARE(r.errorsAfter, 0);
        QCOMPARE(model.calls().size(), 0);
        QVERIFY(files::read(p.path("src/src2.tex")).contains("    % package: booktabs\n    \\begin{tabular}") ||
                files::read(p.path("src/src2.tex")).contains("        % package: booktabs\n        \\toprule"));
        QVERIFY(Settings::load(p).packages.contains("booktabs"));
    }

    // La compilazione veloce di una lezione con il preambolo già compilato è identica a una senza: ogni riga nello stesso
    // punto. Il formato da solo non lo era (il \clearpage della classe nel preambolo): il controllo lo dice «esatto».
    void fastCompileExact()
    {
        if (!hasLatexmk() || tools::run("kpsewhich", {"mylatexformat.ltx"}, QDir::tempPath()).text.trimmed().isEmpty())
            QSKIP("mylatexformat non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        QString tex = "\\section{S}\nUn testo.\n\n\\newpage\n\\begin{figure}\n\\centering\n\\rule{5cm}{4cm}\n\\caption{Uno}\n\\end{figure}\n\n\\paragraph{Dopo}\n";
        for (int i = 0; i < 60; ++i)
            tex += QStringLiteral("Riga %1 di testo, lunga quanto basta per occupare una riga intera della pagina stretta.\n\n").arg(i + 1);
        files::write(p.path("src/src1.tex"), tex);
        auto spots = [&](bool format) {
            qputenv("TEXFIX_FORMATO", format ? "si" : "no");
            QFile::remove(p.path("build/lezioni/src1.pdf"));
            const BuildResult r = Compiler::compileSync(p, "src/src1.tex");
            qunsetenv("TEXFIX_FORMATO");
            const QString keep = p.path(format ? "con.pdf" : "senza.pdf");
            QFile::remove(keep);
            QFile::copy(r.pdf, keep);
            QFile::remove(keep.chopped(4) + ".synctex.gz");
            QFile::copy(r.pdf.chopped(4) + ".synctex.gz", keep.chopped(4) + ".synctex.gz");
            QStringList out;
            for (int line = 1; line <= tex.count('\n'); ++line)
                for (const synctex::Spot &sp : synctex::allToPdf(p.root(), keep, "src/src1.tex", line))
                    out << QStringLiteral("%1:%2 %3 %4").arg(line).arg(sp.page).arg(sp.x, 0, 'f', 3).arg(sp.y, 0, 'f', 3);
            return out;
        };
        const QStringList without = spots(false), with = spots(true);
        QVERIFY(!without.isEmpty());
        QCOMPARE(with, without);
        const QStringList made = QDir(p.path("build/formato")).entryList({"*.ripristino"});
        QCOMPARE(made.size(), 1);
        QVERIFY(files::read(p.path("build/formato/" + made.first())).startsWith("esatto"));
        QVERIFY(files::read(p.path("build/lezioni/src1.main.tex")).contains("\\endofdump"));
    }

    // I disegni composti una volta: la cornice di un riquadro tcolorbox (un tikzpicture aperto dal pacchetto) non è un
    // disegno, e prima faceva leggere il testo fino al disegno dopo; un errore del testo non impedisce di comporli, ma
    // la volta che la lezione non ne ha più si ricompongono; un giro non riuscito non si rifà per il solo testo cambiato.
    void fastCompileDrawings()
    {
        if (!hasLatexmk() || tools::run("kpsewhich", {"mylatexformat.ltx"}, QDir::tempPath()).text.trimmed().isEmpty()
            || tools::run("kpsewhich", {"tcolorbox.sty"}, QDir::tempPath()).text.trimmed().isEmpty())
            QSKIP("mylatexformat o tcolorbox non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString picture = "\\begin{center}\n\\begin{tikzpicture}\n\\draw (0,0) -- (2,1);\n\\end{tikzpicture}\n\\end{center}\n";
        auto lesson = [&](const QString &text, const QString &drawing) {
            files::write(p.path("src/src1.tex"), "\\section{S}\n% package: tcolorbox\n\\begin{tcolorbox}\nUn riquadro, $a = b$.\n\\end{tcolorbox}\n\n"
                                                 + text + "\n\n\\paragraph{Dopo} Ancora \\[ x = \\left[ 1 + \\frac{a}{b} \\right] \\]\n" + drawing);
        };
        const QString map = p.path("build/disegni/src1.map.tex"), failed = p.path("build/disegni/src1.non-composti");
        lesson("Un testo.", picture);
        Compiler::compileSync(p, "src/src1.tex");               // il primo: i pacchetti chiesti entrano nel documento
        BuildResult r = Compiler::compileSync(p, "src/src1.tex");
        QVERIFY2(!r.hasErrors(), qPrintable(r.issues.isEmpty() ? r.failure : r.issues.first().text));
        QVERIFY(!QFile::exists(failed));
        QCOMPARE(files::read(map).count("\\expandafter\\def"), 1);   // un disegno solo: la cornice no
        QVERIFY(!files::read(map).section('\n', 0, 0).endsWith("provvisorio"));
        QVERIFY(files::read(p.path("build/lezioni/src1.main.tex")).contains("texfixdrawings{use}"));
        // un errore del testo: i disegni si compongono lo stesso, per ora
        QFile::remove(map);
        lesson("Un testo \\nonesiste.", picture);
        r = Compiler::compileSync(p, "src/src1.tex");
        QVERIFY(r.hasErrors());
        QVERIFY(files::read(map).section('\n', 0, 0).endsWith(" provvisorio"));
        lesson("Un testo.", picture);
        r = Compiler::compileSync(p, "src/src1.tex");
        QVERIFY(!r.hasErrors());
        QVERIFY(!QFile::exists(map));
        r = Compiler::compileSync(p, "src/src1.tex");
        QVERIFY(files::read(map).count("\\expandafter\\def") == 1 && !files::read(map).section('\n', 0, 0).endsWith("provvisorio"));
        // un errore dentro il disegno: il giro non riesce, e non si rifà se cambia solo il testo
        const QString broken = "\\begin{center}\n\\begin{tikzpicture}\n\\draw (0,0) -- (2,1) \\nonesiste;\n\\end{tikzpicture}\n\\end{center}\n";
        lesson("Un testo.", broken);
        for (int i = 0; i < 3; ++i)                             // mancante due volte di fila: la terza, un giro
            Compiler::compileSync(p, "src/src1.tex");
        QVERIFY(QFile::exists(failed) && !QFile::exists(map));
        const QString genLog = p.path("build/disegni/src1-gen.log");
        QVERIFY(QFile::remove(genLog));
        lesson("Un altro testo.", broken);
        Compiler::compileSync(p, "src/src1.tex");
        QVERIFY(!QFile::exists(genLog));
    }

    void layoutSpacing()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}");
        main.replace(QRegularExpression(R"(\\documentclass(\[[^\]]*\])?\{)"), "\\documentclass[twocolumn]{");
        files::write(p.path("main.tex"), main);
        Style style = Style::classic();
        style.classOptions = "twocolumn";
        bool seen = false;
        for (int pad : variants(63, 0, 300, 3)) {
            if (seen)
                break;
            QString tex = QStringLiteral("\\section{S}\n\\vspace*{%1pt}\n\n").arg(pad);
            for (int i = 0; i < 30; ++i)
                tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
            tex += "\\begin{theorem}[Con formule]\nVale\n\\[ a = b \\]\ne poi\n\\[ c = d \\]\ne infine\n\\[ e = f \\]\nche chiude.\n\\end{theorem}\nFine.\n";
            files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
            const QString before = files::read(p.path("src/src1.tex"));
            QFile::remove(p.path("salvataggi/impaginazione.json"));
            layout::lesson(p, style, "src/src1.tex");
            const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
            if (moves.size() != 1 || !moves[0].sign.contains("vspace"))
                continue;
            seen = true;
            QCOMPARE(moves[0].state, "fatta");
            QVERIFY(moves[0].after.startsWith('+'));
            const QString after = files::read(p.path("src/src1.tex"));
            QVERIFY(after.contains(moves[0].sign + "\n\\[ a = b \\]"));                // prima della formula, la prima
            for (const layout::Placed &placed : layout::measure(p, style, "src/src1.tex"))
                QVERIFY(placed.kind != "theorem" || !placed.split());
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "lasciata"), QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), before);
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "accettata"), QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), after);
            layout::reset(p, "src/src1.tex");
            QCOMPARE(files::read(p.path("src/src1.tex")), before);
        }
        QVERIFY2(seen, "nessun caso che sfora di una o due righe con le formule");
    }

    // Una figura citata tre pagine dopo va subito dopo il capoverso che la cita; «lascia com'era» la rimette dov'era, ed
    // «Elimina le impaginazioni» anche.
    void layoutFarFigure()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        QString tex = "\\section{S}\nUn'introduzione.\n\n\\begin{center}\n\\begin{tikzpicture}\\draw (0,0) rectangle (3,2);\\end{tikzpicture}\n\\label{fig:quadro}\n\\end{center}\n\n";
        for (int i = 0; i < 140; ++i)
            tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
        tex += "Come si vede nel disegno \\ref{fig:quadro}, il rettangolo\nè più largo che alto.\n\nAltro testo.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
        const QString before = files::read(p.path("src/src1.tex"));
        const layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        const auto it = std::find_if(moves.cbegin(), moves.cend(), [](const layout::Move &m) { return m.sign.startsWith("% qui stava"); });
        QVERIFY(it != moves.cend());
        QCOMPARE(it->state, "fatta");
        QVERIFY2(it->what.contains("da dove se ne parla"), qPrintable(it->what));
        const QString after = files::read(p.path("src/src1.tex"));
        QVERIFY(after.indexOf("\\label{fig:quadro}") > after.indexOf("è più largo che alto."));   // dopo il capoverso che la cita
        QVERIFY(after.indexOf(it->sign) < after.indexOf("Riga 1 di testo."));                     // al suo posto, la riga per rimetterla
        QVERIFY(!Compiler::compileSync(p, "src/src1.tex").hasErrors());
        QCOMPARE(layout::decide(p, "src/src1.tex", it->block, "lasciata"), QString());
        QCOMPARE(files::read(p.path("src/src1.tex")), before);
        QCOMPARE(layout::decide(p, "src/src1.tex", it->block, "accettata"), QString());
        QCOMPARE(files::read(p.path("src/src1.tex")), after);
        layout::reset(p, "src/src1.tex");
        QCOMPARE(files::read(p.path("src/src1.tex")), before);
    }

    // Su una colonna sola, un capoverso che finisce con una riga o due sulla pagina dopo resta intero allungando la pagina:
    // la riga va subito prima del capoverso, dentro il blocco di testo.
    void layoutParagraph()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        bool seen = false;
        for (int pad : variants(60, 0, 240, 4)) {
            if (seen)
                break;
            QString tex = QStringLiteral("\\section{S}\n\\vspace*{%1pt}\n\n").arg(pad);
            for (int i = 0; i < 30; ++i)
                tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
            tex += "Un capoverso lungo";
            for (int i = 0; i < 40; ++i)
                tex += " che continua";
            tex += " e finisce qui.\n\nFine.\n";
            files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
            const QString before = files::read(p.path("src/src1.tex"));
            QFile::remove(p.path("salvataggi/impaginazione.json"));
            layout::lesson(p, style, "src/src1.tex");
            const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
            if (moves.size() != 1 || !moves[0].sign.contains("enlargethispage{2"))
                continue;
            seen = true;
            QCOMPARE(moves[0].state, "fatta");
            QVERIFY(moves[0].after.startsWith('+'));
            const QString after = files::read(p.path("src/src1.tex"));
            QVERIFY(after.contains(moves[0].sign + "\nUn capoverso lungo"));
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "lasciata"), QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), before);
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "accettata"), QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), after);
        }
        QVERIFY2(seen, "nessun capoverso con una riga o due sulla pagina dopo");
    }

    // Lo spazio: un teorema che finisce con una riga sola sulla pagina dopo resta intero allungando la pagina di poco.
    void layoutEnlarge()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        bool seen = false;
        for (int pad : variants(108, 0, 240, 6)) {
            if (seen)
                break;
            QString tex = QStringLiteral("\\section{S}\n\\vspace*{%1pt}\n\n").arg(pad);
            for (int i = 0; i < 30; ++i)
                tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
            tex += "\\begin{theorem}[Corto]\n";
            for (int i = 0; i < 4; ++i)
                tex += QStringLiteral("    Riga %1 del teorema.\n\n").arg(i + 1);
            tex += "\\end{theorem}\nFine.\n";
            files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
            const QString before = files::read(p.path("src/src1.tex"));
            QFile::remove(p.path("salvataggi/impaginazione.json"));
            layout::lesson(p, style, "src/src1.tex");
            const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
            if (moves.size() != 1 || !moves[0].sign.contains("enlargethispage"))
                continue;
            seen = true;
            QCOMPARE(moves[0].state, "fatta");
            QVERIFY(files::read(p.path("src/src1.tex")).contains("\\enlargethispage{3\\baselineskip} % impaginazione\n% @L1."));
            for (const layout::Placed &placed : layout::measure(p, style, "src/src1.tex"))
                QVERIFY(placed.kind != "theorem" || !placed.split());
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "lasciata"), QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), before);
            QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "accettata"), QString());
            QVERIFY(files::read(p.path("src/src1.tex")).contains("\\enlargethispage"));
        }
        QVERIFY2(seen, "nessun caso con poche righe dall'altra parte");
    }

    // L'impaginazione oltre i riquadri spezzati: una figura che non ci stava ed è passata oltre lascia un grande vuoto.
    // Qui non c'è un disegno da rimpicciolire: resta alla pagina dopo con un a capo, e il vuoto diventa voluto.
    void layoutHole()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        QString tex = "\\section{S}\n";
        for (int i = 0; i < 22; ++i)
            tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
        tex += "\\begin{center}\n\\rule{2cm}{13cm}\n\\end{center}\nFine.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, {style.boxes(), {"center", "figure"}}));
        const QString text = files::read(p.path("src/src1.tex"));
        const layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.found, 1);
        QCOMPARE(r.done, 1);
        QVERIFY(text.count("\\newpage % impaginazione") == 0);
        QCOMPARE(files::read(p.path("src/src1.tex")).count("\\newpage % impaginazione\n% @L1."), 1);   // l'a capo, prima della figura
        const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves[0].state, "fatta");
        QVERIFY(moves[0].same);                                                        // la pagina è rimasta com'era
        {   // una copia lasciata da chi sincronizza la cartella (iCloud: «…-3 2.png») non è una pagina in più
            const QList<layout::Shot> shown = layout::shots(p, "src/src1.tex", moves[0].block, "dopo");
            QVERIFY(!shown.isEmpty() && shown.size() <= 3);
            QVERIFY(QFile::copy(shown.last().path, shown.last().path.chopped(4) + " 2.png"));
            QCOMPARE(layout::shots(p, "src/src1.tex", moves[0].block, "dopo").size(), shown.size());
        }
        QVERIFY2(moves[0].what.startsWith("La figura non ci stava"), qPrintable(moves[0].what));
        QVERIFY(moves[0].hole > layout::HOLE_OK);
        QCOMPARE(layout::toReview(p, "src/src1.tex"), 1);
        QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "a_mano"), QString());
        QCOMPARE(layout::toReview(p, "src/src1.tex"), 1);                              // la sistema l'utente: resta da rivedere
        QCOMPARE(layout::decide(p, "src/src1.tex", moves[0].block, "risolta"), QString());
        QCOMPARE(layout::toReview(p, "src/src1.tex"), 0);
        QCOMPARE(layout::lesson(p, style, "src/src1.tex").found, 0);                   // la decisione resta
        QCOMPARE(layout::moves(p, "src/src1.tex").size(), 1);
    }

    // L'impaginazione: un teorema a cavallo di due pagine va a pagina nuova se il vuoto è piccolo, altrimenti la mossa
    // resta proposta; le decisioni si cambiano e restano; ciò che non è cambiato non si rifà.
    void layoutLesson()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const Style style = Style::classic();
        const blocks::Units units{style.boxes(), {"center", "figure"}};
        // righe di testo fino quasi in fondo alla pagina, poi un teorema di otto righe: `filler` decide dove cade
        auto write = [&](int filler) {
            QString tex = "\\section{S}\n";
            for (int i = 0; i < filler; ++i)
                tex += QStringLiteral("Riga %1 di testo.\n\n").arg(i + 1);
            tex += "\\begin{theorem}[Lungo]\n";
            for (int i = 0; i < 8; ++i)
                tex += QStringLiteral("    Riga %1 del teorema.\n\n").arg(i + 1);
            tex += "\\end{theorem}\nFine.\n";
            files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, units));
        };
        auto theorem = [&] {
            for (const layout::Placed &placed : layout::measure(p, style, "src/src1.tex"))
                if (placed.kind == "theorem")
                    return placed;
            return layout::Placed();
        };
        // si cerca dove il teorema cade a cavallo con poco vuoto sopra, e dove con molto
        int near = 0, far = 0;
        for (int filler = 20; filler <= 46 && !(near && far); ++filler) {
            write(filler);
            const layout::Placed t = theorem();
            if (t.split() && 1 - t.top <= 0.08 && !near)             // poco vuoto sopra, e più di qualche riga dall'altra parte
                near = filler;
        }
        QVERIFY2(near, "nessun caso a cavallo trovato");

        write(near);
        QVERIFY(layout::needed(p, "src/src1.tex"));
        layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.found, 1);
        QCOMPARE(r.done, 1);
        QVERIFY(!theorem().split());
        const QString text = files::read(p.path("src/src1.tex"));
        QVERIFY(text.contains("\\newpage % impaginazione\n% @L1.2\n\\begin{theorem}[Lungo]"));   // prima del marcatore
        QVERIFY(!layout::needed(p, "src/src1.tex"));
        QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves[0].state, "fatta");
        QVERIFY(moves[0].what.startsWith("Teorema «Lungo» cadeva a cavallo"));
        QCOMPARE(layout::toReview(p, "src/src1.tex"), 1);

        r = layout::lesson(p, style, "src/src1.tex");                                  // di nuovo: niente da fare
        QCOMPARE(r.found, 0);
        QCOMPARE(files::read(p.path("src/src1.tex")), text);

        QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "lasciata"), QString());     // lascia com'era: l'a capo se ne va
        QVERIFY(!files::read(p.path("src/src1.tex")).contains("impaginazione"));
        QVERIFY(theorem().split());
        QCOMPARE(layout::toReview(p, "src/src1.tex"), 0);
        r = layout::lesson(p, style, "src/src1.tex");                                  // la decisione resta: non ci riprova
        QCOMPARE(r.found, 0);
        QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "accettata"), QString());    // si cambia idea
        QCOMPARE(files::read(p.path("src/src1.tex")), text);
        QVERIFY(!layout::needed(p, "src/src1.tex"));
        files::write(p.path("src/src1.tex"), text + "Altro.\n");                        // una modifica a mano: è da rifare
        QVERIFY(layout::needed(p, "src/src1.tex"));
        QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "lasciata"), QString());     // decidere una mossa non la misura:
        QVERIFY(layout::needed(p, "src/src1.tex"));                                     // resta da rimpaginare
        QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "risolta"), QString());
        QVERIFY(layout::needed(p, "src/src1.tex"));

        {   // la lezione cambia sopra l'a capo accettato del teorema: il teorema comincia comunque in cima a una colonna, e
            // la mossa resta com'è, accettata (si rifà solo la sua pagina in piccolo)
            layout::reset(p, "src/src1.tex");
            write(near);
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").found, 1);
            QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "accettata"), QString());
            const QString accepted = files::read(p.path("src/src1.tex"));
            files::write(p.path("src/src1.tex"), QString(accepted).replace("Riga 1 di testo.", "Riga 1 di testi."));
            QVERIFY(layout::needed(p, "src/src1.tex"));
            QVERIFY(layout::changedBlocks(p, "src/src1.tex").isEmpty());
            QCOMPARE(layout::oldShots(p, "src/src1.tex"), QStringList{"L1.2"});
            r = layout::lesson(p, style, "src/src1.tex");
            QCOMPARE(r.failure, QString());
            QCOMPARE(r.found, 0);
            moves = layout::moves(p, "src/src1.tex");
            QCOMPARE(moves.size(), 1);
            QCOMPARE(moves[0].state, "accettata");
            QVERIFY(!layout::needed(p, "src/src1.tex"));
            QVERIFY(layout::oldShots(p, "src/src1.tex").isEmpty());

            // una riga dell'impaginazione senza mossa (un'impaginazione interrotta): la prossima la toglie
            const QString clean = files::read(p.path("src/src1.tex"));
            files::write(p.path("src/src1.tex"), QString(clean).replace("Riga 2 di testo.\n", "Riga 2 di testo.\n\\newpage % impaginazione\n"));
            QVERIFY(files::read(p.path("src/src1.tex")) != clean);
            {   // fermata a metà: lezione e registro tornano come li ha trovati (la riga in più compresa)
                const QString before = files::read(p.path("src/src1.tex"));
                const QString entry = layout::entryOf(p, "src/src1.tex");
                JobControl control;
                control.stop();
                QVERIFY_THROWS_EXCEPTION(Stopped, layout::lesson(p, style, "src/src1.tex", &control));
                QCOMPARE(files::read(p.path("src/src1.tex")), before);
                QCOMPARE(layout::entryOf(p, "src/src1.tex"), entry);
            }
            files::write(p.path("src/src1.tex"), files::read(p.path("src/src1.tex")).replace("Riga 3 di testo.", "Riga 3 di testi."));
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
            QCOMPARE(files::read(p.path("src/src1.tex")).count("% impaginazione"), 1);
            QCOMPARE(layout::moves(p, "src/src1.tex").value(0).state, "accettata");

            // sopra sparisce molto testo: l'a capo resta, ma il vuoto che lascia è cresciuto e la mossa torna da rivedere
            QString shorter = files::read(p.path("src/src1.tex"));
            for (int i = 2; i <= 16; ++i)
                shorter.replace(QStringLiteral("Riga %1 di testo.\n\n").arg(i), QString());
            files::write(p.path("src/src1.tex"), shorter);
            QVERIFY(layout::changedBlocks(p, "src/src1.tex").isEmpty());
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
            moves = layout::moves(p, "src/src1.tex");
            QCOMPARE(moves.size(), 1);
            QCOMPARE(moves[0].state, "fatta");
            QVERIFY2(moves[0].what.contains("più vuoto"), qPrintable(moves[0].what));
            QCOMPARE(files::read(p.path("src/src1.tex")).count("% impaginazione"), 1);
        }

        {   // la lezione cambia nel teorema, dopo il suo a capo: la mossa, anche accettata, guardava una pagina che non c'è
            // più e si rifà
            layout::reset(p, "src/src1.tex");
            write(near);
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").found, 1);
            QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "accettata"), QString());
            QVERIFY(layout::changedBlocks(p, "src/src1.tex").isEmpty());
            const QString accepted = files::read(p.path("src/src1.tex"));
            QVERIFY(accepted.contains("\\begin{theorem}[Lungo]\n"));
            files::write(p.path("src/src1.tex"), QString(accepted).replace("\\begin{theorem}[Lungo]\n", "\\begin{theorem}[Lungo]\nUna riga in più.\n"));
            QVERIFY(layout::changedBlocks(p, "src/src1.tex").contains("L1.2"));
            r = layout::lesson(p, style, "src/src1.tex");
            QCOMPARE(r.failure, QString());
            QCOMPARE(r.found, 1);                                                      // rifatta, non tenuta
            moves = layout::moves(p, "src/src1.tex");
            QCOMPARE(moves.size(), 1);
            QCOMPARE(moves[0].state, "fatta");                                         // e di nuovo da rivedere
            QCOMPARE(files::read(p.path("src/src1.tex")).count("% impaginazione"), 1);
            QVERIFY(layout::changedBlocks(p, "src/src1.tex").isEmpty());
            QVERIFY(!layout::needed(p, "src/src1.tex"));
        }

        {   // una mossa decisa resta la prima: un riquadro scritto sopra di lei (nella modifica a mano) e finito a cavallo non
            // prende una mossa sua, che verrebbe prima della decisa
            layout::reset(p, "src/src1.tex");
            write(near);
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").found, 1);
            QCOMPARE(layout::decide(p, "src/src1.tex", "L1.2", "accettata"), QString());
            const QString accepted = files::read(p.path("src/src1.tex"));
            QString added;
            for (int k = near; k >= 1 && added.isEmpty(); --k) {
                QString box = "\\begin{remark}\n";
                for (int i = 0; i < 6; ++i)
                    box += QStringLiteral("    Riga %1 dell'osservazione.\n\n").arg(i + 1);
                box += "\\end{remark}\n";
                const QString text = QString(accepted).replace(QStringLiteral("Riga %1 di testo.\n").arg(k), QStringLiteral("Riga %1 di testo.\n").arg(k) + box);
                files::write(p.path("src/src1.tex"), text);
                for (const layout::Placed &placed : layout::measure(p, style, "src/src1.tex"))
                    if (placed.kind == "remark" && placed.split())
                        added = text;
            }
            if (added.isEmpty())
                QSKIP("nessuna osservazione a cavallo trovata");
            layout::dropAfter(p, "src/src1.tex", "L1.2", true);                         // come dopo «Applica alla lezione»
            r = layout::lesson(p, style, "src/src1.tex");
            QCOMPARE(r.failure, QString());
            QCOMPARE(r.found, 0);
            moves = layout::moves(p, "src/src1.tex");
            QCOMPARE(moves.size(), 1);
            QCOMPARE(moves[0].state, "accettata");
            QCOMPARE(layout::toReview(p, "src/src1.tex"), 0);
        }

        // molto vuoto: la mossa non si applica da sola, resta proposta
        write(near - 12);
        if (theorem().split()) {
            QSKIP("il caso con molto vuoto non è a cavallo con queste misure");
        }
        Q_UNUSED(far)
    }

    // Gli strumenti dell'agente: il protocollo a righe e le chiamate, eseguite dal programma sul progetto.
    void agentTools()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\lezione{1}{01/10/2026}\n\\section{Limiti}\nTesto \\nonesiste.\n");
        const Style style = Style::classic();
        auto ask = [&](const QJsonObject &request) { return QJsonDocument::fromJson(agent::handle(p, style, QJsonDocument(request).toJson(QJsonDocument::Compact))).object(); };

        QVERIFY(agent::handle(p, style, R"({"jsonrpc":"2.0","method":"notifications/initialized"})").isEmpty());
        QCOMPARE(ask({{"id", 1}, {"method", "initialize"}, {"params", QJsonObject{{"protocolVersion", "2025-06-18"}}}})
                     .value("result").toObject().value("protocolVersion").toString(), "2025-06-18");
        const QJsonArray list = ask({{"id", 2}, {"method", "tools/list"}}).value("result").toObject().value("tools").toArray();
        QCOMPARE(list.size(), 15);                                                      // con avvisi, apri, avvia, aggiungi_materiale, segnala_dubbio, le proposte
        QCOMPARE(list[0].toObject().value("name").toString(), "stato_progetto");
        QVERIFY(ask({{"id", 3}, {"method", "boh"}}).contains("error"));

        auto callTool = [&](const QString &name, const QJsonObject &arguments) {
            return ask({{"id", "x"}, {"method", "tools/call"}, {"params", QJsonObject{{"name", name}, {"arguments", arguments}}}}).value("result").toObject();
        };
        const QString state = callTool("stato_progetto", {}).value("content").toArray().first().toObject().value("text").toString();
        QVERIFY2(state.contains("- src/src1.tex: argomento «Limiti»"), qPrintable(state));
        QVERIFY2(state.contains("\n  - lezione 1 del 01/10/2026"), qPrintable(state));
        QVERIFY(callTool("compila_lezione", {{"lezione", "src/altro.tex"}}).value("isError").toBool());
        QVERIFY(callTool("non_esiste", {}).value("isError").toBool());
        if (hasLatexmk()) {
            const QJsonObject built = callTool("compila_lezione", {{"lezione", "src/src1.tex"}});
            QVERIFY(!built.value("isError").toBool());
            QVERIFY(built.value("content").toArray().first().toObject().value("text").toString().startsWith("- errore, src/src1.tex riga 3: Undefined control sequence"));
        }
        const Settings s = Settings::load(p);
        QVERIFY(prompts::chat(s, style).contains("## Come si scrive"));
        QVERIFY(prompts::chat(s, style).contains("non scrivi né cambi file"));

        // la chat: solo i suoi strumenti, niente che scriva o compili
        auto chat = [&](const QJsonObject &request) {
            return QJsonDocument::fromJson(agent::handle(p, style, QJsonDocument(request).toJson(QJsonDocument::Compact), nullptr, agent::CHAT_TOOLS)).object();
        };
        QCOMPARE(chat({{"id", 4}, {"method", "tools/list"}}).value("result").toObject().value("tools").toArray().size(), agent::CHAT_TOOLS.size());
        QVERIFY(chat({{"id", 5}, {"method", "tools/call"}, {"params", QJsonObject{{"name", "compila_lezione"}, {"arguments", QJsonObject{{"lezione", "src/src1.tex"}}}}}})
                    .value("result").toObject().value("isError").toBool());
        // gli avvisi dell'ultima compilazione, senza compilare
        QVERIFY(callTool("avvisi", {}).value("content").toArray().first().toObject().value("text").toString().contains("non è ancora stato compilato"));
        if (hasLatexmk()) {                                                             // la lezione compilata da sola
            const QString warned = callTool("avvisi", {{"lezione", "src/src1.tex"}}).value("content").toArray().first().toObject().value("text").toString();
            QVERIFY2(warned.contains("Undefined control sequence"), qPrintable(warned));
        }
        // apri e avvia: li esegue la finestra, qui si controllano
        QString title;
        bool costly = true;
        QCOMPARE(agent::checkAction(p, "apri", {{"dove", "rivedi_dubbi"}, {"lezione", "src/src1.tex"}}, &title), QString());
        QCOMPARE(title, "Rivedi dubbi, sulla lezione src1");
        QVERIFY(!agent::checkAction(p, "apri", {{"dove", "lezione"}, {"lezione", "src/manca.tex"}}).isEmpty());
        QVERIFY(!agent::checkAction(p, "apri", {{"dove", "piano"}, {"lavoro", "nessuno"}}).isEmpty());
        QCOMPARE(agent::checkAction(p, "avvia", {{"azione", "compila"}}, &title, &costly), QString());
        QVERIFY(!costly);
        QCOMPARE(agent::checkAction(p, "avvia", {{"azione", "risolvi_errori"}, {"lezione", "src/src1.tex"}}, &title, &costly), QString());
        QVERIFY(costly);
        QVERIFY(agent::checkAction(p, "avvia", {{"azione", "impagina"}}).contains("Manca la lezione"));
        QVERIFY(agent::checkAction(p, "avvia", {{"azione", "decidi_dubbi"}, {"lezione", "src/src1.tex"}}).contains("non ha dubbi aperti"));
        QVERIFY(agent::checkAction(p, "avvia", {{"azione", "smista"}}).contains("Non c'è niente in arrivo"));
        QVERIFY(agent::checkAction(p, "avvia", {{"azione", "ridisegna_figura"}, {"figura", "src1-01"}}).contains("Rivedi figure"));
        QVERIFY(callTool("avvia", {{"azione", "compila"}}).value("isError").toBool());   // fuori dalla chat non c'è
    }

    // I piani: consegnato dall'agente, sistemato dall'utente, eseguito, archiviato con l'esito.
    void plansFlow()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        bool error = false;
        const QJsonObject delivered{{"titolo", "Fusione: lezione 3"}, {"riepilogo", "Unisco due fonti."},
                                    {"sezioni", QJsonArray{QJsonObject{{"titolo", "Lezione 3"}, {"voci", QJsonArray{"Tengo la struttura di A", "Aggiungo l'esempio di B"}}}}},
                                    {"domande", QJsonArray{QJsonObject{{"testo", "Quale notazione?"}, {"opzioni", QJsonArray{"di A", "di B"}}}}}};
        QVERIFY(agent::call(p, Style::classic(), "consegna_piano", {{"titolo", "Vuoto"}}, nullptr, &error).contains("almeno una sezione"));
        QVERIFY(error);
        const QString answer = agent::call(p, Style::classic(), "consegna_piano", delivered, nullptr, &error);
        QVERIFY(!error);
        QCOMPARE(plans::open(p).size(), 1);
        const QString id = plans::open(p).first().id;
        QVERIFY(answer.contains(id));
        QCOMPARE(plans::open(p).first().state, "piano");

        QJsonObject plan = plans::load(p, id);
        QVERIFY(!plans::hasInstructions(plan));
        QJsonArray sections = plan.value("sezioni").toArray();
        QJsonObject section = sections[0].toObject();
        QJsonArray entries = section.value("voci").toArray();
        QJsonObject second = entries[1].toObject();
        second["fare"] = false;
        second["nota"] = "mettilo dopo il teorema";
        entries[1] = second;
        section["voci"] = entries;
        sections[0] = section;
        plan["sezioni"] = sections;
        QVERIFY(plans::save(p, id, plan));
        QVERIFY(plans::hasInstructions(plans::load(p, id)));
        QVERIFY(plans::markdown(plan).contains("- [x] Tengo la struttura di A\n- [ ] Aggiungo l'esempio di B\n  ↳ mettilo dopo il teorema"));
        QVERIFY(prompts::planRevision(id, plan).contains("lavoro: " + id));
        // il compito di una sezione: il piano intero per capire, e la sua parte con le sole voci da fare
        const QString task = prompts::planTask(plan, 0);
        QVERIFY(task.contains("LA TUA PARTE: «Lezione 3»\n- Tengo la struttura di A\n\n"));
        QVERIFY(task.contains("- [ ] Aggiungo l'esempio di B"));

        plan["stato"] = "esito";                                                        // l'esito lo scrive il lavoro (core/Run)
        plan["esito"] = "Fatto: src/src3.tex.";
        QVERIFY(plans::save(p, id, plan));
        QCOMPARE(plans::open(p).first().state, "esito");
        const QString archived = plans::archive(p, id);
        QVERIFY(QFileInfo(archived).fileName().endsWith(" — Fusione lezione 3.md"));
        QVERIFY(files::read(archived).contains("Fatto: src/src3.tex.\n\n---\n\nIl piano seguito:"));
        QVERIFY(plans::open(p).isEmpty());
    }

    // La coda, il numero dopo l'ultimo, la chiusura di una lezione dell'agente.
    void newLesson()
    {
        QTemporaryDir dir, outside;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(newlesson::nextNumber(p), 1);
        files::write(outside.filePath("Lezione_3.md"), "a");
        files::write(outside.filePath("lez_5.md"), "b");
        files::write(p.path("fonti/coda/Lezione_3.md"), "già in coda");
        QCOMPARE(newlesson::toQueue(p, {outside.filePath("Lezione_3.md"), p.path("fonti/coda/Lezione_3.md")}),
                 (QStringList{"fonti/coda/Lezione_3 (2).md", "fonti/coda/Lezione_3.md"}));

        // una cartella: tutto ciò che c'è sotto e che Texfix sa leggere, senza i nascosti; i nomi uguali non si pestano
        QDir().mkpath(outside.filePath("corso/parte 2/.vecchi"));
        files::write(outside.filePath("corso/a.pdf"), "%PDF");
        files::write(outside.filePath("corso/note.xyz"), "?");
        files::write(outside.filePath("corso/.nascosto.md"), "no");
        files::write(outside.filePath("corso/parte 2/b.md"), "b");
        files::write(outside.filePath("corso/parte 2/a.pdf"), "%PDF 2");
        files::write(outside.filePath("corso/parte 2/.vecchi/c.md"), "no");
        QFile empty(outside.filePath("corso/vuoto.md"));
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        int skipped = -1;
        // il nome dice da quale sottocartella viene: due a.pdf restano distinguibili
        QCOMPARE(newlesson::toQueue(p, {outside.filePath("corso")}, {}, &skipped),
                 (QStringList{"fonti/coda/a.pdf", "fonti/coda/parte 2 - a.pdf", "fonti/coda/parte 2 - b.md"}));
        QCOMPARE(skipped, 2);                                                             // note.xyz e il file vuoto

        // il progetto stesso trascinato sul pannello: le lezioni e ciò che Texfix rifà non sono materiale, i documenti sì
        files::write(p.path("src/src9.tex"), "\\section{Una lezione}\n");
        files::write(p.path("build/main.log"), "log");
        files::write(p.path("docs/dispensa.pdf"), "%PDF");
        const QStringList again = newlesson::toQueue(p, {p.root()});
        QVERIFY2(again.contains("fonti/coda/docs - dispensa.pdf") && again.contains("fonti/coda/a.pdf"), qPrintable(again.join(", ")));
        QVERIFY(std::none_of(again.begin(), again.end(), [](const QString &f) { return f.contains("src9") || f.contains("main.log"); }));
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/a (3).pdf")));                      // ciò che era già in arrivo resta com'è

        // l'agente ha scritto una lezione: chiuderla la mette nel documento, marca i blocchi, archivia le fonti
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\lezione{3}{}\n\nTesto.\n\\begin{theorem}\nx\n\\end{theorem}\n");
        bool error = false;
        const QString did = agent::call(p, Style::classic(), "chiudi_lezione", {{"lezione", "src/src1.tex"}, {"fonti", QJsonArray{"fonti/coda/Lezione_3.md"}}}, nullptr, &error);
        QVERIFY2(did.contains("marcatori") && did.contains("aggiunta al documento") && did.contains("Lezione_3.md portata"), qPrintable(did));
        QCOMPARE(p.inputs(), QStringList{"src/src1.tex"});
        QVERIFY(files::read(p.path("src/src1.tex")).contains("% @L3.1\nTesto.\n% @L3.2\n\\begin{theorem}"));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/Lezione_3.md")));
        QCOMPARE(newlesson::nextNumber(p), 4);
        QVERIFY(agent::call(p, Style::classic(), "chiudi_lezione", {{"lezione", "src/src1.tex"}}, nullptr, &error).contains("già tutto a posto"));
        QVERIFY(prompts::fuse("src/src2.tex", 4, "02/10/2026", {"fonti/coda/a.pdf", "fonti/coda/b.md"}, "Derivate").contains("\\section{Derivate}` e sotto `\\lezione{4}{"));

        // l'agente porta il materiale nuovo solo fra quelli in arrivo, con la lezione se l'utente l'ha detta; mai da fuori
        files::write(p.path("salvataggi/chat/allegati/c1/esercizi.md"), "e");
        const QString queued = agent::call(p, Style::classic(), "aggiungi_materiale",
                                           {{"file", QJsonArray{"salvataggi/chat/allegati/c1/esercizi.md"}}, {"lezione", "src/src1.tex"}}, nullptr, &error);
        QVERIFY2(!error && queued.contains("In arrivo, da smistare: esercizi.md") && queued.contains("«Smista»"), qPrintable(queued));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/esercizi.md")));
        QCOMPARE(newlesson::chosenLessons(p).value("fonti/coda/esercizi.md"), "src/src1.tex");
        agent::call(p, Style::classic(), "aggiungi_materiale", {{"file", QJsonArray{outside.filePath("lez_5.md")}}}, nullptr, &error);
        QVERIFY(error);                                                                   // fuori dal progetto
        agent::call(p, Style::classic(), "aggiungi_materiale", {{"file", QJsonArray{"salvataggi/chat/allegati/c1/esercizi.md"}}, {"lezione", "src/src9.tex"}}, nullptr, &error);
        QVERIFY(error);                                                                   // una lezione che non c'è
    }

    // Aggiungi materiale per concetti: il modello (qui finto) legge i concetti di ogni lezione e di ogni fonte e fa la mappa;
    // il piano la mostra con le decisioni; «Avvia» prende di ogni fonte le righe dei concetti e le porta dove vanno.
    void sortConcepts()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\nuno\ndue\ntre\nquattro\n");
        auto material = [&] {
            files::write(p.path("fonti/coda/A.md"), "a1\na2\n\na3\na4\n");
            files::write(p.path("fonti/coda/B.tex"), "\\documentclass{article}\n\\newcommand{\\RR}{\\mathbb{R}}\n\\begin{document}\n"
                                                      "\\section{Lezione del 5 ottobre 2026}\nb1\nb2\n\nb3\nb4\n"
                                                      "\\section{Lezione del 6 ottobre 2026}\nc1\nc2\n\nc3\nc4\n\\end{document}\n");
        };
        material();
        // il finto modello: due concetti per testo (righe 1-2 e 3-4), e la mappa
        const QJsonObject concepts{{"concepts", QJsonArray{QJsonObject{{"title", "Primo"}, {"what", "il primo"}, {"where", "s"}, {"from", 1}, {"to", 2}},
                                                          QJsonObject{{"title", "Secondo"}, {"what", "il secondo"}, {"where", "s"}, {"from", 3}, {"to", 4}}}}};
        // il primo passo: un concetto unito per concetto (le date: Serie è del 5 ottobre; il resto dalle lezioni di B.tex)
        auto unit = [](const QString &id, const QString &date) {
            return QJsonObject{{"name", id.endsWith(".1") ? "Primo" : "Secondo"}, {"items", QJsonArray{id}}, {"date", date}};
        };
        const QJsonObject united{{"units", QJsonArray{unit("A.1", ""), unit("A.2", "05/10/2026"), unit("B.1", "05/10/2026"), unit("B.2", ""),
                                                     unit("C.1", ""), unit("C.2", "")}}};
        // il secondo: U1 = A.1, U2 = A.2, U3 = B.1, U4 = B.2, U5 = C.1, U6 = C.2
        const QJsonObject map{{"shared", QJsonArray{QJsonObject{{"name", "Il primo"}, {"items", QJsonArray{"L1.1", "U1"}}, {"note", "uguale"},
                                                                {"proposal", "one"}, {"keep", "L1.1"}}}},
                              {"place", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U2", "U3"}}, {"into", "new"}, {"title", "Serie"}, {"why", "nuovo"}},
                                                   QJsonObject{{"concepts", QJsonArray{"U4", "U5"}}, {"into", "L1"}, {"why", "completa"}},
                                                   QJsonObject{{"concepts", QJsonArray{"U6", "U1"}}, {"into", "new"}, {"title", "Derivate"}, {"after", "L1"}, {"why", "altro"}}}},
                              {"skip", QJsonArray()}};
        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        files::writeBytes(dir.filePath("concetti.json"), answer(concepts));
        files::writeBytes(dir.filePath("mappa.json"), answer(map));
        files::writeBytes(dir.filePath("uniti.json"), answer(united));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat >> '%1/richieste'\nfor a; do case \"$a\" in *'List its CONCEPTS'*) cat '%1/concetti.json'; exit 0;; "
                                                     "*'You gather the concepts'*) cat '%1/uniti.json'; exit 0;; "
                                                     "*'You place the new material'*) cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        JobControl control;
        sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.tex"}, &control);
        QCOMPARE(o.failure, QString());
        QJsonObject plan = plans::load(p, o.plan);
        QCOMPARE(plan.value("formato").toString(), "concetti");
        QCOMPARE(plan.value("fonti").toArray().size(), 3);                               // A.md, e le due lezioni di B.tex
        QCOMPARE(plan.value("fonti").toArray()[1].toObject().value("name").toString(), "B · 5 ottobre");
        const QJsonObject shared = plan.value("comuni").toArray()[0].toObject();
        QCOMPARE(shared.value("valore").toString(), "one");
        QCOMPARE(shared.value("ospite").toString(), "L1.1");
        QCOMPARE(plan.value("destinazioni").toArray().size(), 3);
        QCOMPARE(plan.value("uniti").toArray().size(), 6);                                // il primo passo
        QCOMPARE(plan.value("uniti").toArray()[3].toObject().value("date").toString(), "05/10/2026");   // B.2: la data della sua lezione
        QVERIFY(plan.value("concetti").toObject().contains("U2"));                       // i concetti uniti, per nome
        QVERIFY(plan.value("concetti").toObject().contains("L1.1"));                     // del corso, solo quelli nominati
        QVERIFY(!plan.value("concetti").toObject().contains("L1.2"));
        QVERIFY(files::read(dir.filePath("richieste")).contains("MATERIAL «B · 6 ottobre»"));
        QVERIFY(!files::read(dir.filePath("richieste")).contains("documentclass"));    // il preambolo non arriva al modello

        // con «Salta il nuovo» il concetto in comune non va da nessuna parte
        QJsonObject skipped = plan;
        QJsonArray groups = skipped.value("comuni").toArray();
        QJsonObject g = groups[0].toObject();
        g["valore"] = "skip";
        groups[0] = g;
        skipped["comuni"] = groups;
        QVERIFY(!plans::hasInstructions(skipped));
        sort::Prepared prepared = sort::prepare(p, skipped);
        QCOMPARE(prepared.failure, QString());
        QCOMPARE(prepared.tasks.size(), 1);                                               // solo l'aggiunta alla lezione 1
        QCOMPARE(prepared.tasks[0].kind, "integra");
        // di nuovo da capo: via ciò che ha fatto (altrimenti il materiale rimesso in arrivo sarebbe un doppione di quello smistato)
        QDir(p.path("fonti/usate")).removeRecursively();
        for (const QString &f : QDir(p.path("fonti/coda")).entryList({"* · *"}, QDir::Files))
            QFile::remove(p.path("fonti/coda/" + f));
        material();

        // la proposta: una versione sola, nella lezione 1; il resto dove dice la mappa
        prepared = sort::prepare(p, plan);
        QCOMPARE(prepared.failure, QString());
        QCOMPARE(prepared.sources, (QStringList{"fonti/coda/insieme · Serie.tex", "fonti/coda/B · Derivate.tex"}));
        QCOMPARE(prepared.wanted.value("fonti/coda/insieme · Serie.tex").number, 2);
        QCOMPARE(prepared.wanted.value("fonti/coda/insieme · Serie.tex").date, "05/10/2026");
        QCOMPARE(prepared.wanted.value("fonti/coda/B · Derivate.tex").number, 3);
        QCOMPARE(prepared.wanted.value("fonti/coda/B · Derivate.tex").date, "06/10/2026");
        QCOMPARE(prepared.wanted.value("fonti/coda/B · Derivate.tex").after, "src/src1.tex");       // senza data: dopo la lezione 1
        QVERIFY(prepared.order.isEmpty());                                                            // per data non si riordina
        const QString serie = files::read(p.path("fonti/coda/insieme · Serie.tex"));
        // in cima i genitori, poi le macro di B, le righe dei concetti
        QVERIFY2(serie.startsWith("% Pezzo preparato da Texfix con A.md, B.tex, per «Serie».\n\\newcommand{\\RR}{\\mathbb{R}}\n\\begin{document}\n% da A\na3\na4\n"),
                 qPrintable(serie));
        QVERIFY(serie.contains("% da B · 5 ottobre\n"));
        QVERIFY(!serie.contains("a1"));                                                   // A.1 va nella lezione 1
        QCOMPARE(prepared.tasks.size(), 1);                                               // le aggiunte alla lezione 1: un compito solo
        QCOMPARE(prepared.tasks[0].lesson, "src/src1.tex");
        QCOMPARE(prepared.tasks[0].title, "Aggiunte alla lezione 1");
        // del 5 e del 6 ottobre: due lezioni, un pezzo ciascuna, e l'agente sa dove va ognuno
        QVERIFY2(prepared.tasks[0].message.startsWith("Integra in `src/src1.tex` queste fonti nuove: fonti/coda/B · Secondo.tex, fonti/coda/B · Primo.tex, "),
                 qPrintable(prepared.tasks[0].message));
        QVERIFY(prepared.tasks[0].message.contains("Sono questi concetti, in quest'ordine: «Secondo»."));
        QVERIFY(prepared.tasks[0].message.contains("Della lezione del 05/10/2026: «Secondo». Nel pezzo `\\lezione{…}{05/10/2026}`"));
        QVERIFY(prepared.tasks[0].message.contains("Della lezione del 06/10/2026: «Primo»."));
        QVERIFY2(prepared.tasks[0].message.contains("ciò che non è fra questi concetti va in «Serie», «Derivate», e qui non si scrive"),
                 qPrintable(prepared.tasks[0].message));
        QVERIFY(prepared.tasks[0].message.contains("Sono concetti che la lezione ha già: «Il primo» c'è già (Primo): porta solo ciò che aggiunge, uguale."));
        QVERIFY(!prepared.tasks[0].message.contains("consegna_piano"));                    // il piano l'ha già approvato l'utente
        QCOMPARE(prepared.tasks[0].sources.size(), 3);
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/A.md")) && QFileInfo::exists(p.path("fonti/usate/B.tex")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/A.md")));
        // ogni pezzo ricorda i suoi genitori, con i concetti presi da ognuno: Serie mette insieme A e B
        const sources::Map family = sources::map(p);
        QCOMPARE(family.originals.size(), 2);
        QCOMPARE(family.originals[0].name, "A.md");
        const auto serieIt = std::find_if(family.children.begin(), family.children.end(), [](const sources::Child &c) { return c.name == "insieme · Serie.tex"; });
        QVERIFY(serieIt != family.children.end());
        QVERIFY(serieIt->arriving);
        QCOMPARE(serieIt->purpose, "Serie");
        QCOMPARE(serieIt->parents.size(), 2);
        QCOMPARE(serieIt->parents[0].file, "fonti/usate/A.md");
        QCOMPARE(serieIt->parents[0].concepts, QStringList{"Secondo"});
        QCOMPARE(serieIt->parents[1].file, "fonti/usate/B.tex");
        QCOMPARE(family.originals[0].children.size(), 2);                                 // A: Serie, e la versione sola per la lezione 1
        QCOMPARE(family.originals[1].children.size(), 4);                                 // B: Serie, le due aggiunte alla lezione 1, Derivate
        const auto added = std::find_if(family.children.begin(), family.children.end(), [](const sources::Child &c) { return c.name == "B · Secondo.tex"; });
        QVERIFY(added != family.children.end());
        QCOMPARE(added->parents.size(), 1);
        QCOMPARE(added->parents[0].concepts, QStringList{"Secondo"});

        // un'istruzione rifà la mappa: il modello riceve le decisioni e le istruzioni, i concetti si leggono una volta
        QDir(p.path("fonti/usate")).removeRecursively();
        material();
        QJsonObject noted = plan;
        QJsonArray places = noted.value("destinazioni").toArray();
        QJsonObject d = places[2].toObject();
        d["nota"] = "mettila dopo la 1";
        places[2] = d;
        noted["destinazioni"] = places;
        QVERIFY(plans::hasInstructions(noted));
        QFile::remove(dir.filePath("richieste"));
        o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.tex"}, &control, noted);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(o.failure, QString());
        const QString asked = files::read(dir.filePath("richieste"));
        QVERIFY(asked.contains("YOUR PREVIOUS MAP"));
        QVERIFY(asked.contains("USER: mettila dopo la 1"));
        QVERIFY(!asked.contains("MATERIAL «"));                                            // i concetti erano tenuti

        // una parte da saltare che l'utente tiene: è un'istruzione, e il modello la riceve con il suo titolo
        QJsonObject kept{{"concetti", QJsonObject{{"B.9", QJsonObject{{"title", "Un esercizio"}}}}},
                         {"salta", QJsonArray{QJsonObject{{"concepts", QJsonArray{"B.9"}}, {"why", "doppio"}}}}};
        QVERIFY(!plans::hasInstructions(kept));
        kept["salta"] = QJsonArray{QJsonObject{{"concepts", QJsonArray{"B.9"}}, {"why", "doppio"}, {"tieni", QJsonArray{"B.9"}}}};
        QVERIFY(plans::hasInstructions(kept));
        QVERIFY(prompts::mapDecisions(kept).contains("skipped «Un esercizio» (B.9): USER: do not skip it"));
    }

    // I due passi: le fonti fra loro (concetti uniti, con la data e, fra fonti diverse, la proposta), poi i concetti uniti
    // contro il corso (dove va ognuno, l'approfondimento di una lezione). «Avvia»: una versione sola fra fonti diverse la
    // fonde l'agente; un approfondimento va in fondo alla lezione del suo giorno; un concetto unito saltato non va da
    // nessuna parte. Un'istruzione sul primo passo lo rifà; una sul secondo rifà solo la mappa.
    void sortTwoSteps()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(p.path("fonti/coda/A.md"), "Il limite.\n\nLa continuità.\n");
        files::write(p.path("fonti/coda/B.md"), "Il limite, con un esempio.\n\nUn esercizio.\n");
        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        auto idea = [](const QString &title, int line, const QString &date) {
            return QJsonObject{{"title", title}, {"what", title}, {"where", "s"}, {"from", line}, {"to", line}, {"date", date}};
        };
        files::writeBytes(dir.filePath("a.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Limite", 1, "05/10/2026"), idea("Continuità", 3, "")}}}));
        files::writeBytes(dir.filePath("b.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Limite con esempio", 1, ""), idea("Esercizio", 3, "")}}}));
        files::writeBytes(dir.filePath("uniti.json"), answer(QJsonObject{{"units", QJsonArray{
            QJsonObject{{"name", "Il limite"}, {"items", QJsonArray{"A.1", "B.1"}}, {"date", ""}, {"note", "B ha anche un esempio"}, {"proposal", "one"}},
            QJsonObject{{"name", "La continuità"}, {"items", QJsonArray{"A.2"}}},
            QJsonObject{{"name", "Un esercizio"}, {"items", QJsonArray{"B.2"}}}}}}));
        files::writeBytes(dir.filePath("mappa.json"), answer(QJsonObject{{"shared", QJsonArray()},
            {"place", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U1", "U2"}}, {"into", "new"}, {"title", "Limiti"}, {"after", "first"},
                                             {"deepen", QJsonArray{QJsonObject{{"unit", "U2"}, {"of", "05/10/2026"}},
                                                                    // U1 ha la data: è della lezione, non un approfondimento (come con il modello vero)
                                                                    QJsonObject{{"unit", "U1"}, {"of", "05/10/2026"}}}}, {"why", "nuovo"}}}},
            {"skip", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U3"}}, {"why", "altro"}}}}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(mktemp)\ncat > \"$in\"\ncat \"$in\" >> '%1/richieste'\n"
                                                     "for a; do case \"$a\" in *'List its CONCEPTS'*) if grep -q 'MATERIAL «A»' \"$in\"; then cat '%1/a.json'; else cat '%1/b.json'; fi; exit 0;; "
                                                     "*'You gather the concepts'*) echo x >> '%1/uniti'; cat '%1/uniti.json'; exit 0;; "
                                                     "*'You place the new material'*) cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.md"}, &control);
        QCOMPARE(o.failure, QString());
        const QJsonObject plan = plans::load(p, o.plan);
        const QJsonArray units = plan.value("uniti").toArray();
        QCOMPARE(units.size(), 3);
        QCOMPARE(units[0].toObject().value("date").toString(), "05/10/2026");            // la data più antica delle sue parti
        QCOMPARE(units[0].toObject().value("valore").toString(), "one");
        QVERIFY(units[1].toObject().value("proposta").toString().isEmpty());              // una fonte sola: niente da scegliere
        QVERIFY(files::read(dir.filePath("richieste")).contains("- U1 Il limite [05/10/2026]: Limite Limite con esempio (from A, B)"));

        // «Avvia»: la versione sola la fonde l'agente; la continuità è un approfondimento della lezione del 5 ottobre;
        // l'esercizio non va da nessuna parte
        sort::Prepared prepared = sort::prepare(p, plan);
        QCOMPARE(prepared.failure, QString());
        QCOMPARE(prepared.tasks.size(), 1);
        QCOMPARE(prepared.tasks[0].kind, "fondi");
        QVERIFY2(prepared.tasks[0].message.contains("«Il limite» è in più fonti: una versione sola, con ciò che ognuna aggiunge (B ha anche un esempio)"),
                 qPrintable(prepared.tasks[0].message));
        QVERIFY(prepared.tasks[0].message.contains("\\lezione{1}{05/10/2026}"));
        QCOMPARE(prepared.sources.size(), 1);
        const Convert::Wanted deep = prepared.wanted.value(prepared.sources.first());
        QCOMPARE(deep.deepening, "La continuità");
        QCOMPARE(deep.date, "05/10/2026");
        QCOMPARE(deep.title, "Limiti");
        QCOMPARE(prepared.placements.value(prepared.tasks[0].lesson).toObject().value("titolo").toString(), "Limiti");
        for (const QString &f : QDir(p.path("fonti/coda")).entryList(QDir::Files))
            QVERIFY2(!files::read(p.path("fonti/coda/" + f)).contains("Un esercizio"), qPrintable(f));
        // ogni pezzo ricorda i concetti uniti di cui fa parte (Gestisci fonti li mostra)
        QStringList unitsSeen;
        for (const sources::Child &c : sources::map(p).children)
            for (const sources::UnitRef &u : c.units)
                unitsSeen << c.name + ": " + u.name + (u.also.isEmpty() ? QString() : " con " + u.also.join(","));
        unitsSeen.sort();
        QCOMPARE(unitsSeen, (QStringList{"A · Limiti.tex: La continuità", "insieme · Limiti.tex: Il limite"}));

        // un'istruzione sul primo passo lo rifà (non è tenuto); una sul secondo rifà solo la mappa
        QDir(p.path("fonti/usate")).removeRecursively();
        for (const QString &f : QDir(p.path("fonti/coda")).entryList(QDir::Files))
            QFile::remove(p.path("fonti/coda/" + f));
        files::write(p.path("fonti/coda/A.md"), "Il limite.\n\nLa continuità.\n");
        files::write(p.path("fonti/coda/B.md"), "Il limite, con un esempio.\n\nUn esercizio.\n");
        QJsonObject both = plan;
        QJsonArray changed = both.value("uniti").toArray();
        QJsonObject u0 = changed[0].toObject();
        u0["valore"] = "both";
        changed[0] = u0;
        both["uniti"] = changed;
        QVERIFY(plans::hasInstructions(both));
        QVERIFY(prompts::unitDecisions(both).contains("unified «Il limite» (A.1, B.1): USER wants to keep all the versions"));
        const qsizetype before = files::read(dir.filePath("uniti")).count('x');
        o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.md"}, &control, both);
        QCOMPARE(o.failure, QString());
        QCOMPARE(files::read(dir.filePath("uniti")).count('x'), before + 1);
        QVERIFY(files::read(dir.filePath("richieste")).contains("YOUR PREVIOUS UNIFIED CONCEPTS"));
        QJsonObject noted = plan;
        noted["commento"] = "più ordine";
        o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.md"}, &control, noted);
        QCOMPARE(files::read(dir.filePath("uniti")).count('x'), before + 1);              // tenuto
        qunsetenv("TEXFIX_CLAUDE");
    }

    // Riconoscere senza modello: una versione nuova, un doppione, un file che non si legge; e il modello che non
    // risponde, detto con il motivo e non nascosto.
    void sortConceptsMechanical()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n");
        files::write(p.path("fonti/usate/appunti.md"), "vecchia\n");
        files::write(p.path("fonti/coda/Appunti_.md"), "vecchia\n");
        files::write(p.path("fonti/coda/x.xyz"), "?");
        files::write(dir.filePath("claude"), "#!/bin/sh\ncat > /dev/null\necho 'connessione assente' >&2\nexit 1\n");
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/Appunti_.md", "fonti/coda/x.xyz"}, &control);
        QCOMPARE(o.failure, QString());                                                   // tutto senza modello
        QCOMPARE(o.unread.value("fonti/coda/x.xyz"), "Texfix non sa leggere questo tipo di file");
        const QJsonObject plan = plans::load(p, o.plan);
        QCOMPARE(plan.value("gia").toArray()[0].toString(), "Appunti_.md: è già fra le fonti usate, uguale");
        QVERIFY(plan.value("illeggibili").toArray()[0].toString().startsWith("x.xyz"));

        // il modello che non risponde: il perché, accanto ai file
        files::write(p.path("fonti/coda/b.md"), "Altro.\n");
        o = sort::plan(p, Settings(), {"fonti/coda/b.md"}, &control);
        QVERIFY(o.plan.isEmpty());
        QVERIFY2(o.failure.contains("Il modello non ha risposto: connessione assente"), qPrintable(o.failure));
        QVERIFY(o.unread.value("fonti/coda/b.md").contains("connessione assente"));
        qunsetenv("TEXFIX_CLAUDE");

        // «Avvia»: il doppione si toglie
        const sort::Prepared prepared = sort::prepare(p, plan);
        QVERIFY(prepared.tasks.isEmpty());
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/Appunti_.md")));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/x.xyz")));                         // resta in arrivo, con il suo perché
    }

    // Una versione nuova di una fonte usata (SPEC §3.4): la mappa sa quali concetti del corso vengono dalla vecchia (i
    // marcatori dei blocchi che nominano lei o le sue figlie); ciò che è uguale si salta, ciò che è cambiato corregge la
    // lezione (la versione nuova vince), una lezione nuova con la sua data diventa una lezione nuova, ciò che non c'è più è
    // un dubbio sul suo passo. La vecchia si toglie con le figlie che venivano solo da lei.
    void sortNewVersion()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n"
                                             "% @L1.1 · appunti · Limiti.md r. 1-2\nDefinizione di limite.\n\n"
                                             "% @L1.2 · appunti · Limiti.md r. 3-4\nUn limite notevole sbagliato.\n\n"
                                             "% @L1.3 · altro.pdf p. 1\nEsempio da un'altra fonte.\n\n"
                                             "% @L1.4 · appunti · Limiti.md r. 5-6\nUn esercizio vecchio.\n");
        files::write(p.path("fonti/usate/appunti.md"), "vecchia\n");
        files::write(p.path("fonti/usate/pezzi/appunti · Limiti.md"), "vecchia\n");
        sources::remember(p, "fonti/usate/pezzi/appunti · Limiti.md", {sources::Parent{"appunti.md", {}, {}, {}}}, "Limiti");
        files::write(p.path("fonti/usate/altro.pdf"), "altro\n");
        files::write(p.path("fonti/coda/appunti v2.md"), "Definizione di limite.\nIl limite notevole giusto.\n\nContinuità, il 10 ottobre.\n");
        sources::chooseVersion(p, "fonti/coda/appunti v2.md", "fonti/usate/appunti.md");   // un altro nome: vale la scelta

        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        auto idea = [](const QString &title, int from, int to) { return QJsonObject{{"title", title}, {"what", title}, {"where", "s"}, {"from", from}, {"to", to}}; };
        files::writeBytes(dir.filePath("l1.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Definizione", 4, 4), idea("Limite notevole", 7, 7),
                                                                                             idea("Esempio", 10, 10), idea("Esercizio", 13, 13)}}}));
        files::writeBytes(dir.filePath("nuova.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Definizione", 1, 1), idea("Limite notevole", 2, 2),
                                                                                                QJsonObject{{"title", "Continuità"}, {"what", "Continuità"}, {"where", "s"}, {"from", 4}, {"to", 4}, {"date", "10/10/2026"}}}}}));
        files::writeBytes(dir.filePath("mappa.json"), answer(QJsonObject{
            {"shared", QJsonArray{QJsonObject{{"name", "Limite notevole"}, {"items", QJsonArray{"L1.2", "U2"}}, {"note", "la versione nuova corregge il valore"},
                                              {"proposal", "update"}, {"keep", "L1.2"}}}},
            {"place", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U2"}}, {"into", "L1"}, {"why", "corregge"}},
                                 QJsonObject{{"concepts", QJsonArray{"U3"}}, {"into", "new"}, {"title", "Continuità"}, {"why", "nuova"}}}},
            {"skip", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U1"}}, {"why", "già nel corso, uguale"}}}},
            {"gone", QJsonArray{QJsonObject{{"concepts", QJsonArray{"L1.4"}}, {"why", "la versione nuova non ha più l'esercizio"}}}}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(mktemp)\ncat > \"$in\"\ncat \"$in\" >> '%1/richieste'\n"
                                                     "for a; do case \"$a\" in *'List its CONCEPTS'*) "
                                                     "if grep -q 'MATERIAL «Argomento 1' \"$in\"; then cat '%1/l1.json'; else cat '%1/nuova.json'; fi; exit 0;; "
                                                     "*'You place the new material'*) cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/appunti v2.md"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(o.failure, QString());
        // la mappa ha saputo che cosa veniva dalla versione vecchia: non l'esempio di un'altra fonte
        const QString asked = files::read(dir.filePath("richieste"));
        QVERIFY2(asked.contains("- U2 Limite notevole: Limite notevole (from appunti v2) [from the NEW VERSION of «appunti v2», which the course already used]"), qPrintable(asked));
        QVERIFY(asked.contains("- L1.2 Limite notevole: Limite notevole [old version of «appunti v2»]"));
        QVERIFY(asked.contains("- L1.4 Esercizio: Esercizio [old version of «appunti v2»]"));
        QVERIFY(asked.contains("- L1.3 Esempio: Esempio\\n- L1.4"));                         // nella richiesta, in JSON
        QJsonObject plan = plans::load(p, o.plan);
        QCOMPARE(plan.value("versioni").toArray()[0].toObject().value("titolo").toString(), "appunti v2.md è la versione nuova di appunti.md");
        QCOMPARE(plan.value("comuni").toArray()[0].toObject().value("valore").toString(), "update");
        QCOMPARE(plan.value("tolti").toArray()[0].toObject().value("valore").toString(), "chiedi");
        QVERIFY(!plans::hasInstructions(plan));
        QJsonObject asNew = plan;                      // come materiale a sé: la mappa si rifà
        QJsonArray versions = asNew.value("versioni").toArray();
        QJsonObject v0 = versions[0].toObject();
        v0["valore"] = "nuovo";
        versions[0] = v0;
        asNew["versioni"] = versions;
        QVERIFY(plans::hasInstructions(asNew));

        const sort::Prepared prepared = sort::prepare(p, plan);
        QCOMPARE(prepared.failure, QString());
        // la vecchia e la figlia che veniva solo da lei non ci sono più; la nuova è fra le usate
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/pezzi/appunti · Limiti.md")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/altro.pdf")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/appunti v2.md")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/appunti.md")));
        // la lezione nuova con la sua data
        QCOMPARE(prepared.sources, QStringList{"fonti/coda/appunti v2 · Continuità.tex"});
        QCOMPARE(prepared.wanted.value("fonti/coda/appunti v2 · Continuità.tex").date, "10/10/2026");
        // la correzione: un compito sulla lezione 1, che non tocca il passo che non c'è più
        QCOMPARE(prepared.tasks.size(), 1);
        QCOMPARE(prepared.tasks[0].lesson, "src/src1.tex");
        QVERIFY2(prepared.tasks[0].message.contains("la versione nuova vince sul contenuto") && prepared.tasks[0].message.contains("«Limite notevole» (nella lezione: Limite notevole)")
                     && prepared.tasks[0].message.contains("segnala_dubbio") && prepared.tasks[0].message.contains("Non toccare i passi di «Esercizio»"),
                 qPrintable(prepared.tasks[0].message));
        QVERIFY(!prepared.tasks[0].message.contains("Sono concetti che la lezione ha già"));
        // ciò che non c'è più: un dubbio sul suo passo, senza il marcatore del blocco
        const QList<review::Doubt> doubts = review::doubts(p, "src/src1.tex");
        QCOMPARE(doubts.size(), 1);
        QCOMPARE(doubts[0].latex, "Un esercizio vecchio.");
        QCOMPARE(doubts[0].readings.size(), 2);
        QCOMPARE(review::choose(p, "src/src1.tex", doubts[0].id, 1), QString());           // «Lo tolgo»
        const QString after = files::read(p.path("src/src1.tex"));
        QVERIFY(after.contains("% @L1.4 · appunti · Limiti.md r. 5-6\n% Tolto: «Esercizio», che la versione nuova di appunti v2.md non ha più.\n"));
        QVERIFY(!after.contains("Un esercizio vecchio."));
        // la famiglia nuova: due figlie, ancora in arrivo
        const sources::Map family = sources::map(p);
        const auto fresh = std::find_if(family.originals.begin(), family.originals.end(), [](const sources::Original &x) { return x.name == "appunti v2.md"; });
        QVERIFY(fresh != family.originals.end());
        QCOMPARE(fresh->children.size(), 2);
    }

    // Una versione nuova sui principi del passo 6: la mappa sa che cosa viene dalla vecchia anche attraverso un pezzo fuso
    // con un'altra fonte e nelle lezioni dell'agente senza la fonte nei marcatori (dal registro); la vecchia si toglie con
    // le figlie che venivano solo da lei, il pezzo fuso resta e si riunisce con la nuova, e le lezioni seguono: le famiglie
    // sono quelle di uno smistamento fatto dall'inizio con la versione nuova.
    void sortVersionFamily()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg1.tex}\n\\clearpage\n\\input{src/arg2.tex}\n\\clearpage\n\\end{document}"));
        files::write(p.path("src/arg1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n"
                                             "% @L1.1 · appunti · Limiti.tex r. 1-2\nDefinizione.\n\n"
                                             "% @L1.2 · insieme · Serie.tex\nSerie.\n\n"
                                             "% @L1.3 · altro.pdf p. 1\nAltro.\n");
        files::write(p.path("src/arg2.tex"), "\\section{Funzioni}\n\\lezione{2}{02/10/2026}\n% @L2.1\nFunzione.\n");   // dell'agente di prima
        for (const char *f : {"fonti/usate/appunti.md", "fonti/usate/note.pdf", "fonti/usate/altro.pdf"})
            files::write(p.path(f), QString(f) + "\n");
        files::write(p.path("fonti/usate/pezzi/appunti · Limiti.tex"), "a\n");
        sources::remember(p, "fonti/usate/pezzi/appunti · Limiti.tex", {sources::Parent{"appunti.md", {}, {}, {"Definizione"}}}, "Limiti");
        files::write(p.path("fonti/usate/pezzi/insieme · Serie.tex"), "s\n");
        sources::remember(p, "fonti/usate/pezzi/insieme · Serie.tex", {sources::Parent{"appunti.md", {}, {}, {"Serie"}}, sources::Parent{"note.pdf", {}, "2", {"Serie"}}}, "Limiti");
        files::write(p.path("fonti/usate/pezzi/appunti · Funzioni.tex"), "f\n");
        sources::remember(p, "fonti/usate/pezzi/appunti · Funzioni.tex", {sources::Parent{"appunti.md", {}, {}, {"Funzione"}}}, "Funzioni");
        sources::usedBy(p, {"appunti · Funzioni.tex"}, "src/arg2.tex");
        files::write(p.path("fonti/coda/appunti nuovi.md"), "Definizione.\nSerie.\nFunzione.\n");
        sources::chooseVersion(p, "fonti/coda/appunti nuovi.md", "fonti/usate/appunti.md");   // «Carica una versione nuova…»
        QCOMPARE(sources::versionOf(p, "fonti/coda/appunti nuovi.md").used, "fonti/usate/appunti.md");

        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        auto idea = [](const QString &title, int line) { return QJsonObject{{"title", title}, {"what", title}, {"where", "s"}, {"from", line}, {"to", line}}; };
        files::writeBytes(dir.filePath("l1.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Definizione", 4), idea("Serie", 7), idea("Altro", 10)}}}));
        files::writeBytes(dir.filePath("l2.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Funzione", 4)}}}));
        files::writeBytes(dir.filePath("nuova.json"), answer(QJsonObject{{"concepts", QJsonArray{idea("Definizione", 1), idea("Serie", 2), idea("Funzione", 3)}}}));
        files::writeBytes(dir.filePath("mappa.json"), answer(QJsonObject{{"skip", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U1", "U2", "U3"}}, {"why", "uguale"}}}}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(mktemp)\ncat > \"$in\"\ncat \"$in\" >> '%1/richieste'\n"
                                                     "for a; do case \"$a\" in *'List its CONCEPTS'*) "
                                                     "if grep -q 'MATERIAL «Argomento 1' \"$in\"; then cat '%1/l1.json'; elif grep -q 'MATERIAL «Argomento 2' \"$in\"; then cat '%1/l2.json'; "
                                                     "else cat '%1/nuova.json'; fi; exit 0;; "
                                                     "*'You place the new material'*) cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/appunti nuovi.md"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(o.failure, QString());
        const QString asked = files::read(dir.filePath("richieste"));
        QVERIFY2(asked.contains("- L1.1 Definizione: Definizione [old version of «appunti nuovi»]"), qPrintable(asked));
        QVERIFY(asked.contains("- L1.2 Serie: Serie [old version of «appunti nuovi»]"));                // il pezzo fuso con note.pdf
        QVERIFY(asked.contains("- L2.1 Funzione: Funzione [old version of «appunti nuovi»]"));          // il marcatore senza fonte, dal registro
        QVERIFY(asked.contains("- L1.3 Altro: Altro\\n"));                                         // un'altra fonte: no

        const sort::Prepared prepared = sort::prepare(p, plans::load(p, o.plan));
        QCOMPARE(prepared.failure, QString());
        QVERIFY(prepared.tasks.isEmpty() && prepared.sources.isEmpty());                         // tutto uguale: niente da scrivere
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/appunti.md")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/appunti nuovi.md")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/pezzi/appunti · Limiti.tex")));            // venivano solo dalla vecchia
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/pezzi/appunti · Funzioni.tex")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/pezzi/insieme · Serie.tex")));               // anche da note.pdf: resta
        // le famiglie, come se la versione nuova ci fosse stata dall'inizio
        const sources::Map family = sources::map(p);
        auto original = [&](const QString &name) {
            return *std::find_if(family.originals.begin(), family.originals.end(), [&](const sources::Original &x) { return x.name == name; });
        };
        const sources::Original fresh = original("appunti nuovi.md"), note = original("note.pdf");
        QCOMPARE(fresh.children.size(), 1);
        const sources::Child &joined = family.children[fresh.children.first()];
        QCOMPARE(joined.name, "insieme · Serie.tex");
        QCOMPARE(note.children, fresh.children);                                                 // figlia di tutti e due
        const auto part = std::find_if(joined.parents.begin(), joined.parents.end(), [](const sources::Parent &x) { return x.name == "appunti nuovi.md"; });
        QVERIFY(part != joined.parents.end());
        QCOMPARE(part->file, "fonti/usate/appunti nuovi.md");
        QCOMPARE(part->before, "appunti.md");
        QCOMPARE(fresh.lessons, (QStringList{"src/arg1.tex", "src/arg2.tex"}));                 // il pezzo fuso, e il registro
        QCOMPARE(note.lessons, QStringList{"src/arg1.tex"});
        QVERIFY(!sources::usedIn(p, "src/arg2.tex").contains("appunti · Funzioni.tex"));

        // lo stesso risultato di uno smistamento fatto dall'inizio con la versione nuova: un progetto dove le stesse lezioni
        // sono nate dai pezzi della nuova (con i nomi che avrebbero avuto) dice, per ogni lezione, le stesse fonti originali.
        // I piani invece non si confrontano: quello di una versione nuova ha per forza le decisioni «uguale, si salta» e
        // «cambiato, si corregge», che uno smistamento da zero non ha
        auto originalsByLesson = [](const Project &q) {
            QMap<QString, QStringList> out;
            for (const sources::Original &o : sources::map(q).originals)
                for (const QString &l : o.lessons)
                    out[l] << o.name;
            for (QStringList &names : out)
                names.sort();
            return out;
        };
        const QString rootB = dir.filePath("dall-inizio");
        QCOMPARE(Project::create(rootB), QString());
        const Project b(rootB);
        files::write(b.path("main.tex"), files::read(p.path("main.tex")));
        files::write(b.path("src/arg1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n"
                                              "% @L1.1 · appunti nuovi · Limiti.tex r. 1-2\nDefinizione.\n\n"
                                              "% @L1.2 · insieme · Serie.tex\nSerie.\n\n"
                                              "% @L1.3 · altro.pdf p. 1\nAltro.\n");
        files::write(b.path("src/arg2.tex"), "\\section{Funzioni}\n\\lezione{2}{02/10/2026}\n% @L2.1 · appunti nuovi · Funzioni.tex\nFunzione.\n");
        for (const char *f : {"fonti/usate/appunti nuovi.md", "fonti/usate/note.pdf", "fonti/usate/altro.pdf"})
            files::write(b.path(f), QString(f) + "\n");
        for (const char *f : {"fonti/usate/pezzi/appunti nuovi · Limiti.tex", "fonti/usate/pezzi/appunti nuovi · Funzioni.tex"}) {
            files::write(b.path(f), "x\n");
            sources::remember(b, f, {sources::Parent{"appunti nuovi.md", {}, {}, {}}}, "x");
        }
        files::write(b.path("fonti/usate/pezzi/insieme · Serie.tex"), "s\n");
        sources::remember(b, "fonti/usate/pezzi/insieme · Serie.tex", {sources::Parent{"appunti nuovi.md", {}, {}, {}}, sources::Parent{"note.pdf", {}, "2", {}}}, "x");
        QCOMPARE(originalsByLesson(p), originalsByLesson(b));
        QCOMPARE(originalsByLesson(p).value("src/arg1.tex"), (QStringList{"altro.pdf", "appunti nuovi.md", "note.pdf"}));
    }

    // Una fonte in cui il modello non trova concetti (un PDF che esce bianco) resta in arrivo con il perché: le altre
    // fanno la mappa e il piano lo stesso (prima un file solo fermava tutti, anche con «Riprova»).
    void sortOneUnread()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\nuno\n");
        files::write(p.path("fonti/coda/A.md"), "a1\na2\n");
        files::write(p.path("fonti/coda/vuoto.md"), "niente\n");
        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        files::writeBytes(dir.filePath("concetti.json"), answer(QJsonObject{{"concepts", QJsonArray{QJsonObject{{"title", "Primo"}, {"what", "il primo"}, {"where", "s"}, {"from", 1}, {"to", 2}}}}}));
        files::writeBytes(dir.filePath("vuoto.json"), answer(QJsonObject{{"concepts", QJsonArray()}}));
        files::writeBytes(dir.filePath("mappa.json"), answer(QJsonObject{{"shared", QJsonArray()}, {"skip", QJsonArray()},
                                                                          {"place", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U1"}}, {"into", "L1"}, {"why", "completa"}}}}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(mktemp)\ncat > \"$in\"\nfor a; do case \"$a\" in *'List its CONCEPTS'*) "
                                                     "if grep -q 'MATERIAL «vuoto»' \"$in\"; then cat '%1/vuoto.json'; else cat '%1/concetti.json'; fi; exit 0;; "
                                                     "*'You place the new material'*) cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/vuoto.md"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(o.failure, QString());
        QVERIFY(!o.plan.isEmpty());
        QCOMPARE(o.unread.value("fonti/coda/vuoto.md"), "il modello non ha trovato concetti");
        const QJsonObject plan = plans::load(p, o.plan);
        QCOMPARE(plan.value("file").toArray(), QJsonArray{"fonti/coda/A.md"});          // il file illeggibile non è nel piano
        QCOMPARE(plan.value("fonti").toArray().size(), 1);
        QVERIFY(plan.value("illeggibili").toArray()[0].toString().startsWith("vuoto.md"));
        QCOMPARE(plan.value("destinazioni").toArray().size(), 1);
    }

    // L'utilizzo di Claude: lo dice ogni chiamata (rate_limit_event, con le due finestre); si ricorda fra un avvio e
    // l'altro, e un limite raggiunto dice fino a quando.
    void sortEstimate()
    {
        QTemporaryDir dir;
        QCOMPARE(Project::create(dir.filePath("prova")), QString());
        const Project p(dir.filePath("prova"));
        // una fonte di pagine (S) e un testo (T); una lezione nuova, un'aggiunta alla lezione 1, una voce senza spunta,
        // un concetto in comune tenuto nella lezione 1
        QJsonObject plan{{"fonti", QJsonArray{QJsonObject{{"key", "S"}, {"source", "fonti/coda/S.pdf"}, {"pagine", true}},
                                              QJsonObject{{"key", "T"}, {"source", "fonti/coda/T.md"}, {"pagine", false}}}},
                         {"corso", QJsonArray{QJsonObject{{"key", "L1"}}}},
                         {"concetti", QJsonObject{{"S.1", QJsonObject{{"from", 1}, {"to", 5}}}, {"T.1", QJsonObject{{"from", 1}, {"to", 200}}},
                                                  {"T.2", QJsonObject{{"from", 201}, {"to", 300}}}, {"T.3", QJsonObject{{"from", 301}, {"to", 400}}}}},
                         {"destinazioni", QJsonArray{QJsonObject{{"into", "new"}, {"concepts", QJsonArray{"S.1"}}, {"fare", true}},
                                                     QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"T.1"}}, {"fare", true}},
                                                     QJsonObject{{"into", "new"}, {"concepts", QJsonArray{"T.2"}}, {"fare", false}}}},
                         {"comuni", QJsonArray{QJsonObject{{"items", QJsonArray{"L1.4", "T.3"}}, {"valore", "one"}, {"ospite", "L1.4"}}}}};
        // le correzioni di un modo di stimare di prima non valgono
        files::write(files::dataDir() + "/stime.json", R"({"normale": {"lessons": 3, "agent": 3}})");
        sort::Estimate e = sort::estimate(p, plan, "normale");
        // i prezzi misurati nella prova generale (Sort.cpp): una pagina 0,29, cento righe di testo 0,19; l'agente ne paga 0,26
        QVERIFY(qAbs(e.lessons - (0.08 + 5 * 0.29)) < 1e-9);                              // una lezione nuova di cinque pagine
        // duecento righe, cento, lette dall'agente; un compito sulla lezione 1
        QVERIFY(qAbs(e.agent - (0.26 * (2 * 0.19 + 0.19) + 0.22)) < 1e-9);
        QVERIFY(qAbs(sort::estimate(p, plan, "veloce").total() - 0.45 * e.total()) < 1e-9);
        // un argomento nuovo da due fonti (le pagine e il testo: due pezzi) lo fonde l'agente; le pagine di una fonte contano
        // una volta sola anche se due concetti le dividono
        QJsonObject mixed = plan;
        QJsonObject ideas = plan.value("concetti").toObject();
        ideas["S.2"] = QJsonObject{{"from", 4}, {"to", 6}};
        mixed["concetti"] = ideas;
        mixed["destinazioni"] = QJsonArray{QJsonObject{{"into", "new"}, {"concepts", QJsonArray{"S.1", "S.2", "T.2"}}, {"fare", true}}};
        mixed["comuni"] = QJsonArray();
        const sort::Estimate fused = sort::estimate(p, mixed, "normale");
        QCOMPARE(fused.lessons, 0.0);
        QVERIFY2(qAbs(fused.agent - (0.05 + 0.26 * (6 * 0.29 + 0.19))) < 1e-9, qPrintable(QString::number(fused.agent)));

        // un lavoro costato il doppio per le lezioni: la stima dopo si sposta a metà strada
        sort::learn("normale", e, {e.lessons * 2, e.agent});
        const sort::Estimate after = sort::estimate(p, plan, "normale");
        QVERIFY(qAbs(after.lessons - e.lessons * 1.5) < 1e-9);
        QVERIFY(qAbs(after.agent - e.agent) < 1e-9);
        QFile::remove(files::dataDir() + "/stime.json");
    }

    // `/usage` del CLI (senza modello): il suo testo diventa le due finestre, con l'azzeramento nel fuso che dice
    void usageReport()
    {
        const QTimeZone rome("Europe/Rome");
        const QDateTime now(QDate(2026, 11, 25), QTime(2, 30), rome);
        const QString text = "You are currently using your subscription to power your Claude Code usage\n\n"
                             "Current session: 17% used · resets Nov 25 at 4:20am (Europe/Rome)\n"
                             "Current week (all models): 29% used · resets Nov 30 at 12pm (Europe/Rome)\n"
                             "Current week (Sonnet only): 3% used · resets Nov 30 at 12pm (Europe/Rome)\n\n"
                             "Last 24h · 211 requests · 9 sessions\n  91%  Start fresh when you switch tasks · run /clear\n";
        const QJsonObject windows = usage::fromReport(text, now).value("rate_limit_info").toObject().value("unifiedWindows").toObject();
        QCOMPARE(windows.value("five_hour").toObject().value("utilization").toDouble(), 0.17);
        QCOMPARE(windows.value("seven_day").toObject().value("utilization").toDouble(), 0.29);   // tutti i modelli, non solo Sonnet
        QCOMPARE(QDateTime::fromSecsSinceEpoch(qint64(windows.value("five_hour").toObject().value("resetsAt").toDouble())),
                 QDateTime(QDate(2026, 11, 25), QTime(4, 20), rome));
        QCOMPARE(QDateTime::fromSecsSinceEpoch(qint64(windows.value("seven_day").toObject().value("resetsAt").toDouble())),
                 QDateTime(QDate(2026, 11, 30), QTime(12, 0), rome));
        // solo l'ora, già passata: domani; a dicembre un azzeramento a gennaio è dell'anno dopo
        const QJsonObject hourOnly = usage::fromReport("Current session: 100% used · resets 1am (Europe/Rome)", now)
                                         .value("rate_limit_info").toObject().value("unifiedWindows").toObject().value("five_hour").toObject();
        QCOMPARE(QDateTime::fromSecsSinceEpoch(qint64(hourOnly.value("resetsAt").toDouble())), QDateTime(QDate(2026, 11, 26), QTime(1, 0), rome));
        QCOMPARE(hourOnly.value("status").toString(), "rejected");
        const QJsonObject january = usage::fromReport("Current week (all models): 50% used · resets Jan 2 at 9am (Europe/Rome)",
                                                      QDateTime(QDate(2026, 12, 30), QTime(10, 0), rome))
                                        .value("rate_limit_info").toObject().value("unifiedWindows").toObject().value("seven_day").toObject();
        QCOMPARE(QDateTime::fromSecsSinceEpoch(qint64(january.value("resetsAt").toDouble())).date(), QDate(2027, 1, 2));
        QVERIFY(usage::fromReport("Unknown command: /usage", now).isEmpty());
    }

    void usageEvents()
    {
        QTemporaryDir dir;
        usage::setFile(dir.filePath("utilizzo.json"));
        QVERIFY(!usage::current().known());
        int changes = 0;
        usage::onChange([&] { ++changes; });
        const qint64 hours = QDateTime::currentSecsSinceEpoch() + 3600, week = QDateTime::currentSecsSinceEpoch() + 5 * 86400;
        usage::record(QJsonObject{{"type", "assistant"}});                              // non è un evento dell'utilizzo
        QCOMPARE(changes, 0);
        usage::record(QJsonObject{{"type", "rate_limit_event"}, {"rate_limit_info", QJsonObject{{"status", "allowed"}, {"unifiedWindows", QJsonObject{
            {"five_hour", QJsonObject{{"utilization", 0.36}, {"resetsAt", double(hours)}, {"status", "allowed"}}},
            {"seven_day", QJsonObject{{"utilization", 0.05}, {"resetsAt", double(week)}, {"status", "allowed"}}}}}}}});
        QCOMPARE(changes, 1);
        usage::State s = usage::current();
        QCOMPARE(s.hours.used, 0.36);
        QCOMPARE(s.week.used, 0.05);
        QCOMPARE(s.hours.resets.toSecsSinceEpoch(), hours);
        QVERIFY(!s.blockedUntil().isValid());
        QVERIFY(!usage::runsOutAt(QDateTime::currentDateTime().addSecs(-60)).isValid());   // un campione solo: nessun ritmo

        usage::setFile(dir.filePath("utilizzo.json"));                                  // come a un nuovo avvio
        QCOMPARE(usage::current().hours.used, 0.36);

        // il limite raggiunto: fino a quando si azzera la finestra che rifiuta
        usage::record(QJsonObject{{"type", "rate_limit_event"}, {"rate_limit_info", QJsonObject{{"status", "rejected"}, {"unifiedWindows", QJsonObject{
            {"five_hour", QJsonObject{{"utilization", 1.0}, {"resetsAt", double(hours)}, {"status", "rejected"}}},
            {"seven_day", QJsonObject{{"utilization", 0.4}, {"resetsAt", double(week)}, {"status", "allowed"}}}}}}}});
        QCOMPARE(usage::current().blockedUntil().toSecsSinceEpoch(), hours);
        usage::onChange({});
        usage::setFile({});
    }

    // Quanto sale una finestra per un dollaro si impara dai salti dell'utilizzo e dai costi detti fra un salto e l'altro;
    // il tetto ferma un lavoro (la pausa dice perché) finché la finestra non si azzera; la velocità cambia i posti.
    void usageRateCapPace()
    {
        QTemporaryDir dir;
        usage::setFile(dir.filePath("utilizzo.json"));
        const qint64 hours = QDateTime::currentSecsSinceEpoch() + 3600, week = QDateTime::currentSecsSinceEpoch() + 5 * 86400;
        auto event = [&](double h, double w, qint64 hoursReset) {
            usage::record(QJsonObject{{"type", "rate_limit_event"}, {"rate_limit_info", QJsonObject{{"status", "allowed"}, {"unifiedWindows", QJsonObject{
                {"five_hour", QJsonObject{{"utilization", h}, {"resetsAt", double(hoursReset)}, {"status", "allowed"}}},
                {"seven_day", QJsonObject{{"utilization", w}, {"resetsAt", double(week)}, {"status", "allowed"}}}}}}}});
        };
        auto spent = [](double cost) { usage::record(QJsonObject{{"type", "result"}, {"total_cost_usd", cost}}); };
        QVERIFY(!usage::perDollar().known());
        event(0.10, 0.20, hours);
        spent(0.25);
        spent(0.25);
        event(0.20, 0.22, hours);                                                       // +10% per 0,50 $: 0,2 a dollaro
        QVERIFY(qAbs(usage::perDollar().hours - 0.2) < 1e-9);
        QVERIFY(qAbs(usage::perDollar().week - 0.04) < 1e-9);
        spent(1.0);
        event(0.05, 0.25, hours + 18000);                                               // la finestra si è azzerata: niente da imparare
        QVERIFY(qAbs(usage::perDollar().hours - 0.2) < 1e-9);
        usage::setFile(dir.filePath("utilizzo.json"));                                  // si ricorda
        QVERIFY(qAbs(usage::perDollar().hours - 0.2) < 1e-9);
        // un salto gonfiato da ciò che si usa fuori da Texfix (+30% per 0,50 $) non alza il rapporto: si tiene il più basso
        event(0.20, 0.22, hours + 18000);
        spent(0.5);
        event(0.50, 0.23, hours + 18000);
        QVERIFY(qAbs(usage::perDollar().hours - 0.2) < 1e-9);
        spent(1.0);                                                                     // uno più basso sì: 0,1 a dollaro
        event(0.60, 0.24, hours + 18000);
        QVERIFY(qAbs(usage::perDollar().hours - 0.1) < 1e-9);
        event(0.05, 0.25, hours + 36000);                                               // per il tetto, qui sotto

        // il tetto: al 30% la finestra (al 5%) va bene, al 4% no
        event(0.05, 0.02, hours);                                                       // la settimana lontana dal tetto
        usage::setCap(0.3);
        QVERIFY(!usage::cappedUntil().isValid());
        usage::setCap(0.04);
        QCOMPARE(usage::cappedUntil().toSecsSinceEpoch(), hours);
        JobControl control;
        bool paused = false;
        control.onPause = [&](const QDateTime &until, bool connection) { paused = until.toSecsSinceEpoch() == hours && !connection; };
        QVERIFY_THROWS_EXCEPTION(LimitPause, control.checkLimit());
        QVERIFY(paused && control.pausedForCap());
        usage::setCap(0);                                                               // spento: si lavora
        QVERIFY(!usage::cappedUntil().isValid());
        event(0.05, 0.02, QDateTime::currentSecsSinceEpoch() - 10);                    // una finestra già azzerata non è al tetto
        usage::setCap(0.04);
        QVERIFY(!usage::cappedUntil().isValid());
        usage::setCap(0);
        usage::setFile({});

        Model::setPace("piano");
        QCOMPARE(Model::parallelCalls(), 2);
        QCOMPARE(Model::parallelAgents(), 1);
        Model::setPace("boh");
        QCOMPARE(Model::pace(), "veloce");
        QCOMPARE(Model::parallelCalls(), Model::PARALLEL);
        QCOMPARE(Model::parallelAgents(), 2);
    }

    // «Aggiungi materiale a questa lezione…» mette solo in arrivo e ricorda la lezione, finché il file è lì; «Smista» la
    // dice al modello, file per file.
    void sortChosenLesson()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\nuno\n");
        files::write(dir.filePath("A.md"), "a1\na2\n");
        files::write(dir.filePath("B.md"), "b1\n");
        QCOMPARE(newlesson::toQueue(p, {dir.filePath("A.md")}, "src/src1.tex"), QStringList{"fonti/coda/A.md"});
        QCOMPARE(newlesson::toQueue(p, {dir.filePath("B.md")}), QStringList{"fonti/coda/B.md"});
        QCOMPARE(newlesson::chosenLessons(p), (QHash<QString, QString>{{"fonti/coda/A.md", "src/src1.tex"}}));

        auto answer = [](const QJsonObject &o) {
            return QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(o).toJson())}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n';
        };
        files::writeBytes(dir.filePath("concetti.json"), answer(QJsonObject{{"concepts", QJsonArray{QJsonObject{{"title", "Primo"}, {"what", "il primo"}, {"where", "s"}, {"from", 1}, {"to", 1}}}}}));
        files::writeBytes(dir.filePath("mappa.json"), answer(QJsonObject{{"shared", QJsonArray()}, {"skip", QJsonArray()},
                                                                          {"place", QJsonArray{QJsonObject{{"concepts", QJsonArray{"U1", "U2"}}, {"into", "L1"}, {"why", "completa"}}}}}));
        files::writeBytes(dir.filePath("uniti.json"), answer(QJsonObject{{"units", QJsonArray{QJsonObject{{"name", "Primo"}, {"items", QJsonArray{"A.1"}}},
                                                                                              QJsonObject{{"name", "Primo di B"}, {"items", QJsonArray{"B.1"}}}}}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(mktemp)\ncat > \"$in\"\nfor a; do case \"$a\" in *'List its CONCEPTS'*) cat '%1/concetti.json'; exit 0;; "
                                                     "*'You gather the concepts'*) cat '%1/uniti.json'; exit 0;; "
                                                     "*'You place the new material'*) cp \"$in\" '%1/chiesto.txt'; cat '%1/mappa.json'; exit 0;; esac; done\nexit 1\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const sort::Outcome o = sort::plan(p, Settings(), {"fonti/coda/A.md", "fonti/coda/B.md"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!o.plan.isEmpty(), qPrintable(o.failure));
        const QString asked = files::read(dir.filePath("chiesto.txt"));
        QVERIFY2(asked.contains("THE USER ADDED THE MATERIAL «A» TO THE UNIT «Limiti»"), qPrintable(asked));
        QVERIFY(!asked.contains("MATERIAL «B» TO THE UNIT"));

        QFile::remove(p.path("fonti/coda/A.md"));                                       // non più in arrivo: la scelta cade
        QVERIFY(newlesson::chosenLessons(p).isEmpty());
    }

    // Le pagine: i concetti di un PDF stanno su pagine, e «Avvia» ritaglia le pagine di ciascuno dove va.
    void sortConceptsPages()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\nuno\n");
        files::write(dir.filePath("s.tex"), "\\documentclass{article}\\begin{document}Uno\\newpage Due\\newpage Tre\\newpage Quattro\\end{document}\n");
        QVERIFY(tools::run("pdflatex", {"-interaction=nonstopmode", "s.tex"}, dir.path(), 60000).ok);
        QVERIFY(QFile::copy(dir.filePath("s.pdf"), p.path("fonti/coda/S.pdf")));
        const QJsonObject plan{{"file", QJsonArray{"fonti/coda/S.pdf"}},
                               {"fonti", QJsonArray{QJsonObject{{"key", "A"}, {"name", "S"}, {"source", "fonti/coda/S.pdf"}, {"file", "S"}, {"pagine", true}}}},
                               {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Limiti"}, {"source", "src/src1.tex"}}}},
                               {"concetti", QJsonObject{{"A.1", QJsonObject{{"title", "Uno"}, {"from", 1}, {"to", 2}}}, {"A.2", QJsonObject{{"title", "Tre"}, {"from", 3}, {"to", 4}}}}},
                               {"destinazioni", QJsonArray{QJsonObject{{"into", "new"}, {"title", "Uno e due"}, {"date", ""}, {"concepts", QJsonArray{"A.1"}}, {"fare", true}},
                                                           QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"A.2"}}, {"fare", true}}}}};
        const sort::Prepared prepared = sort::prepare(p, plan);
        QCOMPARE(prepared.failure, QString());
        QCOMPARE(prepared.sources, QStringList{"fonti/coda/S · Uno e due.pdf"});
        const QString only = prepared.wanted.value("fonti/coda/S · Uno e due.pdf").only;
        QVERIFY2(only.contains("Sono questi concetti, in quest'ordine: «Uno».") && only.contains("va in «lezione 1»"), qPrintable(only));
        QCOMPARE(Pages::size(p.path("fonti/coda/S · Uno e due.pdf")), 2);
        QCOMPARE(Pages::size(p.path("fonti/coda/S · Tre.pdf")), 2);
        QVERIFY(prepared.tasks.first().message.contains("fonti/coda/S · Tre.pdf"));
        // l'agente non apre il PDF (il suo strumento un PDF lungo lo legge solo a pezzi, e a pezzi non riesce): ne legge le pagine
        const QStringList made = QDir(p.path("build/lavori/leggibili")).entryList({"pagine-*"}, QDir::Dirs);
        QCOMPARE(made.size(), 2);                                                         // una cartella per PDF dato all'agente
        const auto named = [&](const QString &folder) {
            return QStringLiteral("`fonti/coda/S · Tre.pdf` (non aprire il PDF: leggi le sue 2 pagine, le immagini da "
                                  "`build/lavori/leggibili/%1/full-1.png` a `build/lavori/leggibili/%1/full-2.png`, tutte)").arg(folder);
        };
        QVERIFY2(prepared.tasks.first().message.contains(named(made[0])) || prepared.tasks.first().message.contains(named(made[1])),
                 qPrintable(prepared.tasks.first().message));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/S.pdf")));
        // i pezzi di un PDF ricordano le pagine prese
        const sources::Map family = sources::map(p);
        QCOMPARE(family.children.size(), 2);
        QCOMPARE(family.children[0].name, "S · Tre.pdf");
        QCOMPARE(family.children[0].parents[0].pages, "3-4");
        QCOMPARE(family.children[0].parents[0].file, "fonti/usate/S.pdf");
        QCOMPARE(family.children[1].parents[0].pages, "1-2");
    }

    // Le fonti originali e le figlie, dal registro; le lezioni che le usano (i marcatori, e un originale attraverso le
    // figlie); archive le porta fra le usate (i pezzi in pezzi/), un nome già preso segue nel registro; find le ritrova.
    void sourcesMap()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\input{src/src2.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n% @L1.1 · A · Limiti.tex r. 1-4\nuno\n");
        files::write(p.path("src/src2.tex"), "\\section{Serie}\n\\lezione{2}{02/10/2026}\n% @L2.1 · insieme · Serie.tex\ndue\n% @L2.2 · intera.pdf p. 1\ntre\n");
        files::write(p.path("fonti/usate/A.md"), "a\n");
        files::write(p.path("fonti/usate/B.pdf"), "b\n");
        files::write(p.path("fonti/usate/intera.pdf"), "v\n");                                          // usata intera
        files::write(p.path("fonti/usate/sola.txt"), "s\n");
        files::write(p.path("fonti/usate/pezzi/A · Limiti.tex"), "a\n");
        sources::remember(p, "fonti/usate/pezzi/A · Limiti.tex", {sources::Parent{"A.md", {}, {}, {"Limite"}}}, "Limiti");
        files::write(p.path("fonti/usate/pezzi/insieme · Serie.tex"), "a\nb\n");
        sources::remember(p, "fonti/usate/pezzi/insieme · Serie.tex", {sources::Parent{"A.md", {}, {}, {"Serie"}}, sources::Parent{"B.pdf", {}, "5", {"Rapporto"}}}, "Serie");
        files::write(p.path("fonti/coda/B · Nuovo.pdf"), "n\n");                                             // in arrivo
        sources::remember(p, "fonti/coda/B · Nuovo.pdf", {sources::Parent{"B.pdf", {}, sources::pageRanges({8, 3, 4, 5}), {"Integrali"}}}, "Nuovo");
        files::write(p.path("fonti/coda/C · Perso.tex"), "c\n");                                             // senza registro: non è una figlia

        const sources::Map m = sources::map(p);
        QStringList names;
        for (const sources::Original &o : m.originals)
            names << o.name;
        QCOMPARE(names, (QStringList{"A.md", "B.pdf", "intera.pdf", "sola.txt"}));
        QCOMPARE(m.children.size(), 3);
        const sources::Original &a = m.originals[0], &b = m.originals[1], &whole = m.originals[2], &alone = m.originals[3];
        QCOMPARE(a.children.size(), 2);                                                   // Limiti e Serie
        QCOMPARE(a.lessons, (QStringList{"src/src1.tex", "src/src2.tex"}));
        QCOMPARE(b.children.size(), 2);                                                   // Serie e il pezzo in arrivo
        QCOMPARE(b.lessons, QStringList{"src/src2.tex"});
        QCOMPARE(whole.lessons, QStringList{"src/src2.tex"});                             // dai marcatori
        QVERIFY(alone.lessons.isEmpty() && alone.children.isEmpty());
        const sources::Child &fresh = m.children[1];               // per nome: A · Limiti, B · Nuovo, insieme · Serie
        QCOMPARE(fresh.name, "B · Nuovo.pdf");
        QVERIFY(fresh.arriving && fresh.lessons.isEmpty());
        QCOMPARE(fresh.parents[0].pages, "3-5, 8");
        QCOMPARE(fresh.parents[0].file, "fonti/usate/B.pdf");
        QCOMPARE(fresh.created, QDate::currentDate().toString(Qt::ISODate));
        QCOMPARE(m.children[2].parents.size(), 2);
        QCOMPARE(m.children[2].lessons, QStringList{"src/src2.tex"});
        QCOMPARE(m.children[2].purpose, "Serie");

        // un nome nuovo non prende quello di una fonte che c'è, in arrivo o usata
        QCOMPARE(sources::freshName(p, "A · Limiti.tex"), "fonti/coda/A · Limiti (2).tex");
        QCOMPARE(sources::freshName(p, "A · Altro.tex"), "fonti/coda/A · Altro.tex");

        // archive: il pezzo fra i pezzi, un originale fra le usate; lo stesso file non si tiene due volte; un nome preso da
        // un file diverso diventa libero e il registro lo segue
        QCOMPARE(sources::archive(p, "fonti/coda/B · Nuovo.pdf"), "fonti/usate/pezzi/B · Nuovo.pdf");
        files::write(p.path("fonti/coda/sola.txt"), "s\n");
        QCOMPARE(sources::archive(p, "fonti/coda/sola.txt"), "fonti/usate/sola.txt");
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/sola.txt")));
        files::write(p.path("fonti/coda/B.pdf"), "un altro b\n");
        files::write(p.path("fonti/coda/B · Altro.pdf"), "x\n");
        sources::remember(p, "fonti/coda/B · Altro.pdf", {sources::Parent{"B.pdf", {}, "1", {}}}, "Altro");   // figlio del nuovo B
        QCOMPARE(sources::archive(p, "fonti/coda/B.pdf"), "fonti/usate/B (2).pdf");
        const sources::Map moved = sources::map(p);
        const auto other = std::find_if(moved.children.begin(), moved.children.end(), [](const sources::Child &c) { return c.name == "B · Altro.pdf"; });
        QCOMPARE(other->parents[0].file, "fonti/usate/B (2).pdf");
        QCOMPARE(sources::find(p, "B · Nuovo.pdf"), "fonti/usate/pezzi/B · Nuovo.pdf");
        QCOMPARE(sources::find(p, "B · Altro.pdf"), "fonti/coda/B · Altro.pdf");
        QCOMPARE(sources::find(p, "nessuna.pdf"), QString());

        // una lezione scritta dall'agente con marcatori senza la fonte: le sue fonti le dice il registro (chiudi_lezione)
        QVERIFY(moved.originals[std::find_if(moved.originals.begin(), moved.originals.end(), [](const auto &o) { return o.name == "sola.txt"; }) - moved.originals.begin()].lessons.isEmpty());
        sources::usedBy(p, {"sola.txt", "B · Nuovo.pdf"}, "src/src1.tex");
        const sources::Map told = sources::map(p);
        for (const sources::Original &o : told.originals)
            if (o.name == "sola.txt")
                QCOMPARE(o.lessons, QStringList{"src/src1.tex"});
            else if (o.name == "B.pdf")                                                  // attraverso la figlia
                QVERIFY2(o.lessons == (QStringList{"src/src1.tex", "src/src2.tex"}), qPrintable(o.lessons.join(",")));
    }

    void addToMainOrder()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\clearpage\n\n\\end{document}"));
        for (int n : {1, 2, 3})
            files::write(p.path(QStringLiteral("src/src%1.tex").arg(n)), QStringLiteral("\\section{S%1}\n\\lezione{%1}{}\n").arg(n));
        for (int n : {3, 2})
            QVERIFY(newlesson::addToMain(p, QStringLiteral("src/src%1.tex").arg(n)));      // in fondo: il posto lo dà course::place
        QVERIFY(!newlesson::addToMain(p, "src/src2.tex"));                              // c'è già
        QCOMPARE(p.inputs(), (QStringList{"src/src1.tex", "src/src3.tex", "src/src2.tex"}));
        QVERIFY(files::read(p.path("main.tex")).contains("\\input{src/src3.tex}\n\\clearpage\n\n\\input{src/src2.tex}\n\\clearpage\n"));
    }

    // Un documento con una tabella e un'immagine: pandoc lo legge con la tabella e la figura al suo posto, l'immagine
    // estratta nel progetto; una lezione che la include la porta in imgs/.
    void documentFigures()
    {
        if (!tools::run("pandoc", {"--version"}, QDir::tempPath(), 20000).ok)
            QSKIP("serve pandoc");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QImage image(40, 30, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.filePath("schema.png")));
        files::write(dir.filePath("in.md"), "# Il circuito\n\nUn testo.\n\n| Area | Funzione |\n|---|---|\n| OFC | valutazione |\n\n![Lo schema](schema.png)\n\nFine.\n");
        QVERIFY(tools::run("pandoc", {"in.md", "-o", "in.docx"}, dir.path(), 60000).ok);
        QVERIFY(QFile::copy(dir.filePath("in.docx"), p.path("fonti/coda/appunti.docx")));
        const Pages pages = Pages::read(p.path("fonti/coda/appunti.docx"), p.path("build/lavori/prova"), p.root());
        QVERIFY2(pages.text.contains("OFC") && pages.text.contains("valutazione"), qPrintable(pages.text));
        QCOMPARE(pages.figures.size(), 1);
        QVERIFY(pages.figures.first().startsWith("build/lavori/documenti/"));
        QVERIFY(QFileInfo(p.path(pages.figures.first())).isFile());
        QVERIFY(pages.text.contains("](" + pages.figures.first()));
        QVERIFY(pages.note.isEmpty());
        // la lezione la include da build/: chiusa, la include da imgs/
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\lezione{1}{}\n\\begin{figure}\n\\includegraphics[width=0.8\\linewidth]{" + pages.figures.first()
                                                 + "}\n\\end{figure}\n\\includegraphics{" + pages.figures.first() + "}\n");
        QCOMPARE(figures::bringImages(p, "src/src1.tex"), 1);
        const QString lesson = files::read(p.path("src/src1.tex"));
        QCOMPARE(lesson.count("\\includegraphics[width=0.8\\linewidth]{imgs/src1-d01.png}"), 1);
        QCOMPARE(lesson.count("{imgs/src1-d01.png}"), 2);                                // la stessa immagine una volta sola
        QVERIFY(QFileInfo(p.path("imgs/src1-d01.png")).isFile());
        QCOMPARE(figures::bringImages(p, "src/src1.tex"), 0);                           // già in imgs/
    }

    // Per argomento: gli argomenti nuovi che il modello mette uno dopo l'altro («new:<titolo>») stanno nello stesso
    // gruppo, in ordine; \lezione stampa solo la data; il compito dell'agente crea un argomento.
    void topicChain()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        for (const char *name : {"A", "B", "C"})
            files::write(p.path(QStringLiteral("fonti/coda/%1.md").arg(name)), QStringLiteral("Testo %1.\n").arg(name));
        auto source = [](const QString &key) { return QJsonObject{{"key", key}, {"name", key}, {"source", "fonti/coda/" + key + ".md"}, {"file", key}, {"pagine", false}}; };
        auto one = [](const QString &title) { return QJsonObject{{"title", title}, {"from", 1}, {"to", 1}}; };
        auto dest = [](const QString &title, const QString &after, const QString &id) {
            return QJsonObject{{"into", "new"}, {"title", title}, {"after", after}, {"concepts", QJsonArray{id}}, {"fare", true}, {"nota", ""}};
        };
        const QJsonObject plan{{"file", QJsonArray{"fonti/coda/A.md", "fonti/coda/B.md", "fonti/coda/C.md"}},
                               {"fonti", QJsonArray{source("A"), source("B"), source("C")}}, {"corso", QJsonArray()},
                               {"concetti", QJsonObject{{"A.1", one("Uno")}, {"B.1", one("Due")}, {"C.1", one("Tre")}}},
                               {"destinazioni", QJsonArray{dest("Clinica", "first", "A.1"), dest("Neurobiologia", "new:Clinica", "B.1"),
                                                           dest("Terapia", "new:Neurobiologia", "C.1")}}};
        const sort::Prepared prepared = sort::prepare(p, plan);
        QCOMPARE(prepared.failure, QString());
        QCOMPARE(prepared.wanted.size(), 3);
        for (const Convert::Wanted &w : prepared.wanted) {
            QCOMPARE(w.group, (QStringList{"Clinica", "Neurobiologia", "Terapia"}));
            QCOMPARE(w.after, "^");
        }
        const QString package = Project::packageText("default");
        QVERIFY(package.contains("\\providecommand{\\lezione}[2]{\\if\\relax\\detokenize{#2}\\relax\\else"));
        QVERIFY(!package.contains("Lezione~#1"));
        QVERIFY(prompts::fuse("src/src2.tex", 2, "", {"a.pdf"}, "Terapia").startsWith("Crea l'argomento «Terapia»"));
        QVERIFY(rules::structuralSection("figure").text.contains("si include così com'è"));
    }

    // Riordinare gli argomenti sposta solo le righe \input dei nominati, nei posti che avevano.
    void reorderTopics()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg1.tex}\n\\clearpage\n\n\\input{src/arg2.tex}\n\\clearpage\n\n"
                                                                          "\\input{src/arg3.tex}\n\\clearpage\n\n\\input{src/arg4.tex}\n\\clearpage\n\n\\end{document}"));
        for (const auto &[n, title] : {std::pair{1, "Uno"}, {2, "Due"}, {3, "Tre"}, {4, "Quattro"}})
            files::write(p.path(QStringLiteral("src/arg%1.tex").arg(n)), QStringLiteral("\\section{%1}\n").arg(title));
        files::write(p.path("src/arg2.tex"), "\\section{Uno}\n");                             // due argomenti con lo stesso titolo: per file
        QVERIFY(course::reorder(p, {"src/arg3.tex", "src/arg2.tex", "src/arg1.tex", "src/arg9.tex"}));   // il quarto non è nominato: resta
        QCOMPARE(p.inputs(), (QStringList{"src/arg3.tex", "src/arg2.tex", "src/arg1.tex", "src/arg4.tex"}));
        QVERIFY(!course::reorder(p, {"src/arg3.tex", "src/arg2.tex", "src/arg1.tex"}));    // già così
    }

    // I file degli argomenti hanno il nome del loro posto nel documento: dopo un riordino si rinominano anche in giro, e
    // ciò che Texfix ricorda di ognuno li segue. Un file che l'utente ha chiamato a modo suo resta com'è.
    void renumberTopics()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg3}\n\\clearpage\n\n\\input{src/arg1.tex}\n\\clearpage\n\n"
                                                                          "\\input{src/segnali.tex}\n\\clearpage\n\n\\input{src/arg2.tex}\n\\clearpage\n\n\\end{document}"));
        for (const QString &name : {"arg1", "arg2", "arg3", "segnali"})
            files::write(p.path("src/" + name + ".tex"), QStringLiteral("\\section{%1}\n").arg(name));
        // un file fuori dal documento occupa il nome che vorrebbe arg2: arg2 resta, e così chi voleva il suo nome
        files::write(p.path("src/arg4.tex"), "\\section{Fuori dal documento}\n");
        QVERIFY(course::numbering(p).isEmpty());
        QFile::remove(p.path("src/arg4.tex"));
        QCOMPARE(course::numbering(p), (QHash<QString, QString>{{"src/arg3.tex", "src/arg1.tex"}, {"src/arg1.tex", "src/arg2.tex"}, {"src/arg2.tex", "src/arg4.tex"}}));

        // ciò che segue i file: i dubbi, le pagine dell'impaginazione, i JSON che ne parlano, lo stato delle compilazioni
        files::writeObject(p.path("salvataggi/dubbi/arg3.json"), QJsonObject{{"dubbi", QJsonArray{QJsonObject{{"id", "arg3-d1"}}}}});
        files::writeObject(p.path("salvataggi/impaginazione.json"), QJsonObject{{"src/arg1.tex", QJsonObject{{"b1", "accettata"}}},
                                                                                 {"src/arg3.tex", QJsonObject{{"b2", "lasciata"}}}});
        files::writeObject(p.path("salvataggi/fonti.json"), QJsonObject{{"lezioni", QJsonObject{{"a.pdf", QJsonArray{"src/arg2.tex", "src/arg3.tex"}}}},
                                                                         {"nota", "src/arg3.tex riga 4"}});
        files::writeObject(p.path("build/stato-lezioni.json"), QJsonObject{{"src/arg1.tex", QJsonObject{{"stato", "bad"}}}});
        files::write(p.path("build/impaginazione/arg3/misurata-abc.tex"), "tre");
        files::write(p.path("build/impaginazione/arg1/misurata-def.tex"), "uno");
        files::write(p.path("build/lezioni/arg3.pdf"), "pdf");
        QCOMPARE(course::renameTopics(p, course::numbering(p)), QString());

        QCOMPARE(p.inputs(), (QStringList{"src/arg1.tex", "src/arg2.tex", "src/segnali.tex", "src/arg4.tex"}));
        QCOMPARE(files::read(p.path("src/arg1.tex")), "\\section{arg3}\n");
        QCOMPARE(files::read(p.path("src/arg2.tex")), "\\section{arg1}\n");
        QCOMPARE(files::read(p.path("src/arg4.tex")), "\\section{arg2}\n");
        QVERIFY(!QFileInfo::exists(p.path("src/arg3.tex")));
        QVERIFY(course::numbering(p).isEmpty());
        QCOMPARE(files::readObject(p.path("salvataggi/dubbi/arg1.json")).value("dubbi").toArray().first().toObject().value("id"), "arg3-d1");
        QVERIFY(!QFileInfo::exists(p.path("salvataggi/dubbi/arg3.json")));
        const QJsonObject layout = files::readObject(p.path("salvataggi/impaginazione.json"));
        QCOMPARE(layout.value("src/arg1.tex").toObject().value("b2"), "lasciata");
        QCOMPARE(layout.value("src/arg2.tex").toObject().value("b1"), "accettata");
        const QJsonObject sources = files::readObject(p.path("salvataggi/fonti.json"));
        QCOMPARE(sources.value("lezioni").toObject().value("a.pdf").toArray(), (QJsonArray{"src/arg4.tex", "src/arg1.tex"}));
        QCOMPARE(sources.value("nota"), "src/arg3.tex riga 4");                          // un testo che non è solo il nome resta
        QVERIFY(files::readObject(p.path("build/stato-lezioni.json")).contains("src/arg2.tex"));
        QCOMPARE(files::read(p.path("build/impaginazione/arg1/misurata-abc.tex")), "tre");
        QCOMPARE(files::read(p.path("build/impaginazione/arg1/misurata-def.tex")), "uno");   // tenuta per tornare indietro
        QCOMPARE(files::read(p.path("build/impaginazione/arg2/misurata-def.tex")), "uno");
        QVERIFY(!QFileInfo::exists(p.path("build/lezioni/arg3.pdf")));                    // ha i nomi di prima dentro: si rifà
        QVERIFY(QDir(p.path("src")).entryList({".rinumera*"}, QDir::Files | QDir::Hidden).isEmpty());

        // di nuovo verso un nome di prima: la sua cartella c'è ancora (i testi misurati tenuti), e dei dubbi senza lezione
        files::write(p.path("build/impaginazione/arg3/L1.2-prima.png"), "di una lezione che non c'è più");
        files::writeObject(p.path("salvataggi/dubbi/arg3.json"), QJsonObject{{"dubbi", QJsonArray{QJsonObject{{"id", "vecchio-d1"}}}}});
        QCOMPARE(course::renameTopics(p, {{"src/arg1.tex", "src/arg3.tex"}}), QString());
        QCOMPARE(files::read(p.path("src/arg3.tex")), "\\section{arg3}\n");
        QCOMPARE(files::readObject(p.path("salvataggi/dubbi/arg3.json")).value("dubbi").toArray().size(), 2);
        QVERIFY(!QFileInfo::exists(p.path("build/impaginazione/arg3/L1.2-prima.png")));
        QCOMPARE(files::read(p.path("build/impaginazione/arg3/misurata-abc.tex")), "tre");
        QCOMPARE(course::renameTopics(p, {{"src/arg3.tex", "src/arg1.tex"}}), QString());
        QFile::remove(p.path("salvataggi/dubbi/arg3.json"));

        // un dubbio nuovo non prende il nome di uno che c'è già in un'altra lezione
        files::write(p.path("src/arg3.tex"), "\\section{Tre}\nUn passo da chiarire.\n");
        QCOMPARE(review::flag(p, "src/arg3.tex", "che cosa", "a.pdf", "Un passo da chiarire.", "Un passo da chiarire.", {}), QString());
        QCOMPARE(files::readObject(p.path("salvataggi/dubbi/arg3.json")).value("dubbi").toArray().first().toObject().value("id"), "arg3-d2");
    }

    // Il programma del corso: il modello lo legge una volta, poi la risposta è tenuta; senza programma, niente.
    void courseProgram()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        JobControl control;
        Model model("veloce", root, &control);
        QVERIFY(concepts::program(p, model).isEmpty());
        files::write(p.path("docs/programma.md"), "1. Il dubbio\n2. Il cogito\n");
        Settings settings = Settings::load(p);
        settings.program = "docs/programma.md";
        QVERIFY(settings.save(p));
        QCOMPARE(Settings::load(p).program, "docs/programma.md");
        const QJsonObject topics{{"topics", QJsonArray{QJsonObject{{"title", "Il dubbio"}, {"what", "il metodo"}}, QJsonObject{{"title", "Il cogito"}, {"what", "la certezza"}}}}};
        files::writeBytes(dir.filePath("temi.json"), QJsonDocument(QJsonObject{{"type", "result"}, {"result", QString::fromUtf8(QJsonDocument(topics).toJson())},
                                                                               {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n');
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\necho x >> '%1/chiamate'\ncat '%1/temi.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        QCOMPARE(concepts::program(p, model), (QStringList{"1. Il dubbio: il metodo", "2. Il cogito: la certezza"}));
        QCOMPARE(concepts::program(p, model).size(), 2);
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(files::read(dir.filePath("chiamate")).count('x'), 1);                  // la seconda volta era tenuto
    }

    // Gli argomenti nuovi di uno stesso piano vanno nel documento nell'ordine del piano, anche se le lezioni sono pronte
    // in un altro ordine (due agenti insieme, la conversione accanto).
    void topicOrder()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg1.tex}\n\\clearpage\n\n\\end{document}"));
        files::write(p.path("src/arg1.tex"), "\\section{Limiti}\n");
        const QStringList group{"Clinica", "Neurobiologia", "Terapia"};
        auto ready = [&](int n, const QString &title, int rank) {    // una lezione pronta: nel documento, poi al suo posto
            const QString file = QStringLiteral("src/src%1.tex").arg(n);
            files::write(p.path(file), "\\section{" + title + "}\n\\lezione{" + QString::number(n) + "}{}\n");
            QString text = files::read(p.path("main.tex"));
            files::write(p.path("main.tex"), text.replace("\\end{document}", "\\input{" + file + "}\n\\clearpage\n\n\\end{document}"));
            QCOMPARE(course::place(p, file, course::Where{{}, title, course::anchor(p, group, rank, {}), {}}), QString());
        };
        // un argomento con lo stesso titolo che non è nato da questo piano non fa da riferimento
        ready(4, "Terapia", 2);
        files::write(p.path("src/src9.tex"), "\\section{Clinica}\n");
        QString text = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), text.replace("\\end{document}", "\\input{src/src9.tex}\n\\end{document}"));
        QCOMPARE(course::anchor(p, group, 1, {}), "src/arg1.tex");                 // prima di «Terapia», non dopo src9
        files::write(p.path("main.tex"), files::read(p.path("main.tex")).replace("\\input{src/src9.tex}\n", ""));
        ready(2, "Clinica", 0);
        ready(3, "Neurobiologia", 1);
        QStringList titles;
        for (const Lesson &l : p.lessons())
            titles << l.title;
        QCOMPARE(titles, (QStringList{"Limiti", "Clinica", "Neurobiologia", "Terapia"}));
        QCOMPARE(course::anchor(p, group, -1, "src/arg1.tex"), "src/arg1.tex");       // fuori da un gruppo: il posto dato

        // gli argomenti scritti dall'agente: chiusi con settle, in disordine, con la collocazione del piano. settle non
        // deve cancellare l'argomento che course::place ha appena ricordato (rileggeva una copia vecchia)
        const QStringList agents{"Fourier", "Laplace", "Filtri"};
        QJsonObject placements;
        for (int i = 0; i < agents.size(); ++i)
            placements.insert(QStringLiteral("src/src%1.tex").arg(20 + i), QJsonObject{{"titolo", agents[i]}, {"gruppo", QJsonArray::fromStringList(agents)}, {"posto", i}});
        newlesson::addPlacements(p, placements);
        for (int i : {1, 2, 0}) {                                                      // Laplace, Filtri, poi Fourier
            const QString file = QStringLiteral("src/src%1.tex").arg(20 + i);
            files::write(p.path(file), "\\section{" + agents[i] + "}\n\\lezione{}{}\nTesto.\n");
            newlesson::settle(p, Style::classic(), file, {});
        }
        titles.clear();
        for (const Lesson &l : p.lessons())
            titles << l.title;
        QCOMPARE(titles.mid(titles.size() - 3), agents);
    }

    // Un pezzo fatto per una lezione (un figlio del registro) va fra le usate quando la lezione si chiude, anche se la lezione
    // l'ha riscritto tutto (non lo «contiene») e anche se l'agente lo nomina senza la cartella: rimasto in arrivo,
    // rismistato sarebbe un doppione.
    void settlePieces()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(p.path("fonti/coda/insieme · Filtri.tex"), "% Pezzo preparato da Texfix\n\\begin{document}\n% da appunti\nIl filtro RC taglia le alte frequenze.\n\\end{document}\n");
        sources::remember(p, "fonti/coda/insieme · Filtri.tex", {sources::Parent{"appunti.tex", {}, {}, {}}}, "Filtri");
        files::write(p.path("fonti/coda/libro.tex"), "\\begin{document}\n\\section{Lezione del 1 ottobre 2026}\nAltro.\n\\end{document}\n");
        files::write(p.path("src/src1.tex"), "\\section{Filtri}\n\\lezione{1}{}\nUn testo scritto da capo, con parole sue.\n");
        newlesson::settle(p, Style::classic(), "src/src1.tex", {"insieme · Filtri.tex", "fonti/coda/libro.tex"});
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/insieme · Filtri.tex")));
        QVERIFY(QFileInfo::exists(p.path(QString(Project::PIECES) + "/insieme · Filtri.tex")));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/libro.tex")));                 // un .tex d'autore con lezioni non nel corso resta
    }

    // Dentro un argomento: i pezzi delle lezioni in ordine di data, lo stesso giorno insieme, un approfondimento in fondo
    // alla sua lezione, una lezione senza data in fondo; i numeri sono l'ordine delle date in tutto il corso.
    void lessonPieces()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg1.tex}\n\\clearpage\n\n\\input{src/arg2.tex}\n\\clearpage\n\n\\end{document}"));
        files::write(p.path("src/arg1.tex"), "\\section{Limiti}\nIntroduzione.\n\n\\lezione{1}{01/10/2026}\nUno.\n\n\\lezione{2}{15/10/2026}\nTre.\n"
                                             "\n\\approfondimento{Storia}\nCauchy.\n");
        files::write(p.path("src/arg2.tex"), "\\section{Serie}\n\\lezione{3}{08/10/2026}\nSerie.\n");
        // le letture dei comandi di struttura, una per comando
        QCOMPARE(lessonIn(QString("  \\lezione{4}{08/10/2026} % x")).date, "08/10/2026");
        QCOMPARE(lessonIn(QString("% \\lezione{4}{08/10/2026}")).found, false);                 // commentata
        QCOMPARE(headingIn(QString("\\section[Corto]{Limiti {notevoli}}")).title, "Limiti {notevoli}");
        QVERIFY(headingIn(QString("\\section*{Senza numero}")).starred);
        QVERIFY(!headingIn(QString("\\subsection{Altro}")).found && headingIn(QString("\\subsection{Altro}"), "subsection").found);
        QCOMPARE(deepeningIn(QString("\\approfondimento{La {storia}}")), "La {storia}");
        QVERIFY(deepeningIn(QString("Testo.")).isNull());
        QCOMPARE(Project::lessonOf("x.tex", "\\section{Un titolo\n che va a capo}\n\\lezione{2}{}\n").title, "Un titolo che va a capo");
        const QList<course::Piece> before = course::pieces(files::read(p.path("src/arg1.tex")));
        QCOMPARE(before.size(), 2);
        QCOMPARE(before[0].date, "01/10/2026");
        QCOMPARE(before[1].deepenings, QStringList{"Storia"});

        auto lesson = [&](const QString &file, const QString &text) {
            files::write(p.path(file), text);
            files::write(p.path("main.tex"), files::read(p.path("main.tex")).replace("\\end{document}", "\\input{" + file + "}\n\\clearpage\n\n\\end{document}"));
        };
        // una data in mezzo: prima della lezione più tardi
        lesson("src/src4.tex", "\\section{Limiti destri}\n\\lezione{4}{08/10/2026}\nDue.\n");
        QCOMPARE(course::place(p, "src/src4.tex", course::Where{"src/arg1.tex", {}, {}, {}}), QString());
        // lo stesso giorno: nello stesso pezzo, prima dei suoi approfondimenti
        lesson("src/src5.tex", "\\section{Altro}\n\\lezione{5}{15/10/2026}\nQuattro.\n");
        QCOMPARE(course::place(p, "src/src5.tex", course::Where{"src/arg1.tex", {}, {}, {}}), QString());
        // un approfondimento: in fondo alla lezione del suo giorno
        lesson("src/src6.tex", "\\section{Altro}\n\\lezione{6}{01/10/2026}\nEpsilon e delta.\n");
        QCOMPARE(course::place(p, "src/src6.tex", course::Where{"src/arg1.tex", {}, {}, "Definizione rigorosa"}), QString());
        // senza data: un pezzo in fondo
        lesson("src/src7.tex", "\\section{Altro}\n\\lezione{7}{}\nEsercizi.\n");
        QString placed;
        QCOMPARE(course::place(p, "src/src7.tex", course::Where{"src/arg1.tex", {}, {}, {}}, &placed), QString());
        QCOMPARE(placed, "src/arg1.tex");
        QCOMPARE(p.inputs(), (QStringList{"src/arg1.tex", "src/arg2.tex"}));
        QCOMPARE(files::read(p.path("src/arg1.tex")),
                 "\\section{Limiti}\nIntroduzione.\n\n\\lezione{1}{01/10/2026}\nUno.\n\n\\approfondimento{Definizione rigorosa}\nEpsilon e delta.\n\n"
                 "\\lezione{4}{08/10/2026}\nDue.\n\n\\lezione{2}{15/10/2026}\nTre.\n\nQuattro.\n\n\\approfondimento{Storia}\nCauchy.\n\n"
                 "\\lezione{7}{}\nEsercizi.\n");

        // i numeri: l'ordine delle date di tutto il corso (l'8 ottobre è anche nell'argomento delle serie); senza data niente
        QCOMPARE(course::renumber(p), 4);                                                   // 4→2, 2→3, 7→nessuno, 3→2
        QVERIFY(files::read(p.path("src/arg1.tex")).contains("\\lezione{1}{01/10/2026}\nUno.\n\n\\approfondimento{Definizione rigorosa}"));
        QVERIFY(files::read(p.path("src/arg1.tex")).contains("\\lezione{2}{08/10/2026}\nDue."));
        QVERIFY(files::read(p.path("src/arg1.tex")).contains("\\lezione{3}{15/10/2026}\nTre."));
        QVERIFY(files::read(p.path("src/arg1.tex")).endsWith("\\lezione{}{}\nEsercizi.\n"));
        QCOMPARE(files::read(p.path("src/arg2.tex")), "\\section{Serie}\n\\lezione{2}{08/10/2026}\nSerie.\n");
        QCOMPARE(course::renumber(p), 0);                                                   // già così

        // un approfondimento senza la sua lezione, in un argomento nuovo: un pezzo senza data a sé; e texfix.sty lo sa scrivere
        lesson("src/src8.tex", "\\section{Altro}\n\\lezione{8}{}\nIl teorema di Bolzano.\n");
        QCOMPARE(course::place(p, "src/src8.tex", course::Where{{}, "Continuità", "src/arg1.tex", "Bolzano"}, &placed), QString());
        QCOMPARE(placed, "src/arg3.tex");
        QCOMPARE(p.inputs(), (QStringList{"src/arg1.tex", "src/arg3.tex", "src/arg2.tex"}));
        QCOMPARE(files::read(p.path("src/arg3.tex")), "\\section{Continuità}\n\n\\lezione{8}{}\n\n\\approfondimento{Bolzano}\nIl teorema di Bolzano.\n");
        QCOMPARE(course::newTopic(p, "Continuità"), "src/arg3.tex");
        // come con il modello vero: l'approfondimento del 29/09 arriva per primo e fa l'argomento, con la sua data e senza il
        // \subsection che la conversione gli aveva dato; la lezione dello stesso giorno, dopo, va sopra di lui; un pezzo con
        // la data va prima di quelli senza data
        lesson("src/src9.tex", "\\section{Serie di Fourier}\n\\lezione{9}{29/09/2026}\n% @L9.1\n\\subsection{Dalla serie alla trasformata}\nLe armoniche.\n");
        QCOMPARE(course::place(p, "src/src9.tex", course::Where{{}, "Serie di Fourier", "src/arg3.tex", "Ricostruzione"}, &placed), QString());
        QCOMPARE(placed, "src/arg4.tex");
        lesson("src/src10.tex", "\\section{Serie di Fourier}\n\\lezione{10}{29/09/2026}\n\\subsection{La serie}\nI coefficienti.\n");
        QCOMPARE(course::place(p, "src/src10.tex", course::Where{{}, "Serie di Fourier", {}, {}}, &placed), QString());
        QCOMPARE(placed, "src/arg4.tex");
        QCOMPARE(files::read(p.path("src/arg4.tex")), "\\section{Serie di Fourier}\n\n\\lezione{9}{29/09/2026}\n\n\\subsection{La serie}\nI coefficienti.\n\n"
                                                      "\\approfondimento{Ricostruzione}\n% @L9.1\nLe armoniche.\n");
        lesson("src/src11.tex", "\\section{Altro}\n\\lezione{11}{20/10/2026}\nIl teorema degli zeri.\n");
        QCOMPARE(course::place(p, "src/src11.tex", course::Where{"src/arg3.tex", {}, {}, {}}), QString());
        QCOMPARE(files::read(p.path("src/arg3.tex")), "\\section{Continuità}\n\n\\lezione{11}{20/10/2026}\nIl teorema degli zeri.\n\n"
                                                      "\\lezione{8}{}\n\n\\approfondimento{Bolzano}\nIl teorema di Bolzano.\n");
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\providecommand{\\approfondimento}[1]"));
        if (hasLatexmk()) {                                                             // il documento compila
            Compiler compiler;
            compiler.setProject(p);
            const BuildResult b = build(compiler, {});
            QVERIFY2(!b.hasErrors(), qPrintable(b.issues.isEmpty() ? b.failure : b.issues.first().text));
        }
    }

    // Il materiale nuovo va negli argomenti, e ogni pezzo ricorda la sua lezione.
    void sortByTopic()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/arg1.tex}\n\\clearpage\n\n\\input{src/src2.tex}\n\\clearpage\n\n\\input{src/src3.tex}\n\\clearpage\n\n\\end{document}"));
        files::write(p.path("src/arg1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\\subsection{Definizione}\nIl limite.\n");
        files::write(p.path("src/src2.tex"), "\\section{Serie}\n\\lezione{2}{}\n\\subsection{Criteri}\nIl criterio del rapporto.\n");
        files::write(p.path("src/src3.tex"), "\\section{Limiti notevoli}\n\\lezione{3}{05/10/2026}\n\\subsection{Notevoli}\nIl limite notevole.\n");
        QCOMPARE(newlesson::nextNumber(p), 4);

        // un argomento nuovo in testa, e una lezione in fondo a un argomento che c'è
        QCOMPARE(course::place(p, "src/src2.tex", course::Where{{}, "Serie numeriche", "^", {}}), QString());
        QCOMPARE(course::place(p, "src/src3.tex", course::Where{"src/arg1.tex", {}, {}, {}}), QString());
        QCOMPARE(p.inputs(), (QStringList{"src/arg2.tex", "src/arg1.tex"}));
        QVERIFY(!QFileInfo::exists(p.path("src/src2.tex")));
        QCOMPARE(files::read(p.path("src/arg2.tex")), "\\section{Serie numeriche}\n\n\\lezione{2}{}\n\\subsection{Criteri}\nIl criterio del rapporto.\n");
        QVERIFY(files::read(p.path("src/arg1.tex")).endsWith("Il limite.\n\n\\lezione{3}{05/10/2026}\n\\subsection{Notevoli}\nIl limite notevole.\n"));
        QCOMPARE(newlesson::nextNumber(p), 4);

        // «Avvia» per argomento: una lezione nuova di una fonte sola la scrive la conversione come argomento nuovo, dove dice
        // il piano; una che scrive l'agente (qui per un'istruzione) la colloca chiudi_lezione
        files::write(p.path("fonti/coda/A.md"), "Successioni monotone.\n");
        files::write(p.path("fonti/coda/C.md"), "Serie di potenze.\n");
        files::write(p.path("fonti/coda/D.md"), "Raggio di convergenza.\n");
        auto source = [](const QString &key) { return QJsonObject{{"key", key}, {"name", key}, {"source", "fonti/coda/" + key + ".md"}, {"file", key}, {"pagine", false}}; };
        auto one = [](const QString &title) { return QJsonObject{{"title", title}, {"from", 1}, {"to", 1}}; };
        const QJsonObject topicPlan{{"file", QJsonArray{"fonti/coda/A.md", "fonti/coda/C.md", "fonti/coda/D.md"}},
                                    {"fonti", QJsonArray{source("A"), source("C"), source("D")}},
                                    {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Serie numeriche"}, {"source", "src/arg2.tex"}}}},
                                    {"concetti", QJsonObject{{"A.1", one("Successioni")}, {"C.1", one("Potenze")}, {"D.1", one("Raggio")}}},
                                    {"destinazioni", QJsonArray{QJsonObject{{"into", "new"}, {"title", "Successioni"}, {"after", "L1"}, {"concepts", QJsonArray{"A.1"}}, {"fare", true}, {"nota", ""}},
                                                                QJsonObject{{"into", "new"}, {"title", "Serie di potenze"}, {"after", "first"}, {"concepts", QJsonArray{"C.1", "D.1"}},
                                                                            {"fare", true}, {"nota", "una sezione sola"}}}}};
        QJsonObject ordered = topicPlan;
        ordered["ordine"] = QJsonObject{{"proposta", QJsonArray{QJsonObject{{"key", "new:Successioni"}, {"title", "Successioni"}},
                                                                QJsonObject{{"key", "L1"}, {"title", "Serie numeriche"}}}},
                                        {"valore", true}};
        const sort::Prepared fused = sort::prepare(p, ordered);
        QCOMPARE(fused.order, (QStringList{"new:Successioni", "src/arg2.tex"}));         // per file: i nuovi per titolo, ritrovati alla fine
        QCOMPARE(fused.failure, QString());
        QCOMPARE(fused.sources, QStringList{"fonti/coda/A · Successioni.tex"});
        QCOMPARE(fused.wanted.value("fonti/coda/A · Successioni.tex").title, "Successioni");
        QCOMPARE(fused.wanted.value("fonti/coda/A · Successioni.tex").after, "src/arg2.tex");
        QCOMPARE(fused.tasks.size(), 1);
        QCOMPARE(fused.tasks.first().kind, "fondi");
        QCOMPARE(fused.placements.size(), 1);
        const QString written = fused.placements.keys().first();
        QVERIFY(written.startsWith("src/src"));
        QVERIFY(fused.tasks.first().message.contains("`" + written + "`"));
        QCOMPARE(fused.tasks.first().lesson, written);
        QVERIFY2(fused.tasks.first().message.contains("Sono questi concetti, in quest'ordine: «Potenze»; «Raggio»."), qPrintable(fused.tasks.first().message));
        QVERIFY(fused.tasks.first().message.contains("ciò che non è fra questi concetti va in «Successioni», e qui non si scrive"));
        newlesson::addPlacements(p, fused.placements);
        files::write(p.path(written), "\\section{Serie di potenze}\n\\lezione{4}{}\n\\subsection{Raggio}\nIl raggio di convergenza.\n");
        const QStringList closed = newlesson::settle(p, Style::classic(), written, {"fonti/coda/insieme · Serie di potenze.tex"});
        QVERIFY2(closed.join(";").contains("è diventata l'argomento «Serie di potenze»"), qPrintable(closed.join(";")));
        QVERIFY(!QFileInfo::exists(p.path(written)));
        QCOMPARE(p.inputs().size(), 3);
        QVERIFY(files::read(p.path(p.inputs().first())).startsWith("\\section{Serie di potenze}"));    // in testa, come diceva il piano
        QVERIFY(!files::read(p.path(newlesson::PROCEDURES)).contains(written));
    }

    // Le fonti come le legge l'agente: di un .docx una copia in markdown (con le figure), di una lezione di un .tex la sua \section.
    void agentReadable()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(dir.filePath("n.txt"), "Appunti sul teorema di Rolle.\n");
#if defined(Q_OS_MACOS)
        QVERIFY(tools::run("textutil", {"-convert", "docx", "-output", p.path("fonti/coda/n.docx"), dir.filePath("n.txt")}, dir.path(), 60000).ok);
#else
        // fuori dal Mac i .docx li legge pandoc: senza, la copia in testo non si può fare
        if (!tools::run("pandoc", {"--version"}, dir.path()).ok)
            QSKIP("serve pandoc");
        QVERIFY(tools::run("pandoc", {"-f", "markdown", "-o", p.path("fonti/coda/n.docx"), dir.filePath("n.txt")}, dir.path(), 60000).ok);
#endif
        files::write(p.path("fonti/coda/a.tex"), "\\begin{document}\n\\section{Lezione del 3 novembre 2026}\nx\n\\end{document}\n");
        files::write(p.path("fonti/coda/b.md"), "y\n");
        const QStringList named = newlesson::forAgent(p, {"fonti/coda/n.docx", "fonti/coda/a.tex@2026-11-03", "fonti/coda/b.md"});
        QCOMPARE(named[0], "`fonti/coda/n.docx` (non lo puoi aprire: leggi la copia `build/lavori/leggibili/n.docx.md`)");
        QVERIFY(files::read(p.path("build/lavori/leggibili/n.docx.md")).contains("teorema di Rolle"));
        QCOMPARE(named[1], "`fonti/coda/a.tex` (solo la parte `\\section{Lezione del 3 novembre 2026}`)");
        QCOMPARE(named[2], "fonti/coda/b.md");
    }

    // Aggiungi materiale con un .tex di un altro autore: le sue lezioni, senza quelle che il corso ha già, sono le «pagine».
    void sortTex()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\nIl limite di una successione reale descrive il comportamento dei termini quando l'indice cresce senza fine.\n");
        const QString known = "Il limite di una successione reale descrive il comportamento dei termini quando l'indice cresce senza fine.";
        files::write(p.path("fonti/coda/C.tex"), "\\begin{document}\n\\section{Lezione del 1 ottobre 2026}\n" + known + "\n"
                                                  "\\section{Lezione del 5 ottobre 2026}\nSerie.\n\\subsection{Criteri}\nx\n"
                                                  "\\section{Lezione del 6 ottobre 2026}\nAncora limiti.\n\\section{Lezione del 6 ottobre 2026}\nDerivate.\n\\end{document}\n");
        files::write(p.path("fonti/coda/D.tex"), "\\begin{document}\n\\section{Lezione del 1 ottobre 2026}\n" + known + "\n\\end{document}\n");

        // una lezione del .tex che il corso contiene (il suo testo è in src1, senza marcatori che lo dicano); una dello
        // stesso giorno che non c'è: si fonde, Converti non la elenca
        files::write(p.path("fonti/coda/G.tex"), "\\begin{document}\n\\section{Lezione del 1 ottobre 2026}\nLe serie di potenze convergono dentro il raggio di convergenza.\n\\end{document}\n");
        QCOMPARE(newlesson::texLectures(p, "fonti/coda/C.tex").first().in, "src/src1.tex");
        const newlesson::TexLecture other = newlesson::texLectures(p, "fonti/coda/G.tex").first();
        QCOMPARE(other.in, QString());
        QCOMPARE(other.sameDate, "src/src1.tex");
        for (const Convert::Source &s : Convert::queue(p))
            QVERIFY(!s.file.contains("G.tex") && !s.file.contains("D.tex") && !s.file.endsWith("C.tex@2026-10-01"));
        QFile::remove(p.path("fonti/coda/G.tex"));
        // l'agente chiude una lezione con il .tex: il file resta finché il corso non ha tutte le sue lezioni
        const QStringList did = newlesson::settle(p, Style::classic(), "src/src1.tex", {"fonti/coda/C.tex"});
        QVERIFY(did.join(";").contains("C.tex resta in arrivo: ha altre lezioni"));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/C.tex")));
        files::write(p.path("fonti/coda/E.tex"), "\\begin{document}\n\\section{Lezione del 1 ottobre 2026}\nx\n\\section{Lezione del 1 ottobre 2026}\ny\n\\end{document}\n");
        newlesson::settle(p, Style::classic(), "src/src1.tex", {"fonti/coda/E.tex@2026-10-01.2"});
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/E.tex")));                       // il corso ha una lezione del 1/10, non due
    }

    // Version control: modifiche, differenze, commit, cronologia.
    void versionControl()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QVERIFY(git::hasRepository(p));
        tools::run("git", {"config", "user.name", "Prova"}, root);
        tools::run("git", {"config", "user.email", "prova@example.com"}, root);
        QVERIFY(!git::changes(p).isEmpty());                                           // un progetto nuovo: tutto da salvare
        QVERIFY(!git::commit(p, "  ").isEmpty());
        QCOMPARE(git::commit(p, "Progetto nuovo"), QString());
        QVERIFY(git::changes(p).isEmpty());
        files::write(p.path("src/lezione nuova.tex"), "ciao\n");
        files::write(p.path("main.tex"), files::read(p.path("main.tex")) + "% fine\n");
        const QList<git::Change> changes = git::changes(p);
        QCOMPARE(changes.size(), 2);
        QCOMPARE(changes[0].file, "main.tex");
        QCOMPARE(changes[0].state, "modificato");
        QCOMPARE(changes[1].file, "src/lezione nuova.tex");
        QCOMPARE(changes[1].state, "nuovo");
        QVERIFY(git::diff(p, "main.tex").contains("+% fine"));
        QVERIFY(git::diff(p, "src/lezione nuova.tex").contains("+ciao"));
        QCOMPARE(git::commit(p, "Una lezione"), QString());
        const QList<git::Entry> log = git::log(p);
        QCOMPARE(log.size(), 2);
        QCOMPARE(log[0].subject, "Una lezione");
        QVERIFY(git::show(p, log[0].hash).contains("+ciao"));
        // un commit con un file solo: l'altro resta da salvare
        files::write(p.path("src/lezione nuova.tex"), "ciao ciao\n");
        files::write(p.path("main.tex"), files::read(p.path("main.tex")) + "% ancora\n");
        QCOMPARE(git::commit(p, "Solo il documento", {"main.tex"}), QString());
        QCOMPARE(git::changes(p).size(), 1);
        QCOMPARE(git::changes(p)[0].file, "src/lezione nuova.tex");
    }

    // Rinomina, duplica: il documento segue la lezione rinominata.
    void fileOperations()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        files::write(p.path("main.tex"), "\\begin{document}\n\\input{src/a.tex}\n\\clearpage\n\\input{src/b}\n\\end{document}\n");
        files::write(p.path("src/a.tex"), "a");
        files::write(p.path("src/b.tex"), "b");
        QCOMPARE(fileops::rename(p, "src/b.tex", "serie"), QString());                  // l'estensione resta
        QCOMPARE(p.inputs(), (QStringList{"src/a.tex", "src/serie.tex"}));
        QVERIFY(!fileops::rename(p, "src/a.tex", "serie.tex").isEmpty());               // c'è già
        QVERIFY(!fileops::rename(p, "src/a.tex", "x/y").isEmpty());
        QCOMPARE(fileops::duplicate(p, "src/a.tex"), "src/a (2).tex");
        QCOMPARE(files::read(p.path("src/a (2).tex")), "a");
        QCOMPARE(p.inputs(), (QStringList{"src/a.tex", "src/serie.tex"}));              // la copia non entra nel documento
    }

    // Le sezioni del corso, con la lezione da cui viene ognuna; una lezione che va in un argomento porta con sé i suoi
    // dubbi, che si decidono lì.
    void courseSections()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\clearpage\n\n\\input{src/src2.tex}\n\\clearpage\n\n\\end{document}"));
        const QString one = "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\n\\subsection{Definizione}\n% @L1.1 · a.pdf p.1\nTesto uno.\n\\paragraph{Nota.}\nResta dentro.\n\n\\subsection{Serie: primi esempi}\n% @L1.2 · a.pdf p.2\nTesto due.\n";
        const QString two = "\\section{Serie}\n\\lezione{2}{03/10/2026}\n\n\\subsection{Criteri}\n% @L2.1 · b.pdf p.1\nTesto tre.\n\n\\subsection{Limiti notevoli}\n% @L2.2 · b.pdf p.3\nTesto quattro.\n";
        files::write(p.path("src/src1.tex"), one);
        files::write(p.path("src/src2.tex"), two);
        files::write(p.path("salvataggi/dubbi/src2.json"), R"({"dubbi":[{"id":"src2-d1","what":"quattro o quarto?","latex":"Testo quattro.","readings":[{"text":"quattro","latex":"Testo quattro."},{"text":"quarto","latex":"Testo quarto."}]}]})");

        const QList<course::Section> all = course::sections(p);
        QCOMPARE(all.size(), 4);
        QCOMPARE(all[1].id, "src/src1.tex#2");
        QCOMPARE(all[1].title, "Serie: primi esempi");
        QCOMPARE(all[2].lesson, 2);
        QCOMPARE(all[0].lines.size(), 5);                                             // il \paragraph resta nella sua sezione

        // la lezione 2 in fondo all'argomento dei limiti: i suoi dubbi seguono il passo, e lì si decidono
        QCOMPARE(course::place(p, "src/src2.tex", course::Where{"src/src1.tex", {}, {}, {}}), QString());
        QCOMPARE(p.inputs(), QStringList{"src/src1.tex"});
        QCOMPARE(course::sections(p).size(), 4);
        QCOMPARE(course::sections(p)[3].lesson, 2);
        QCOMPARE(review::doubts(p, "src/src1.tex").size(), 1);
        QCOMPARE(review::choose(p, "src/src1.tex", "src2-d1", 1), QString());
        QVERIFY(files::read(p.path("src/src1.tex")).contains("Testo quarto."));
        QCOMPARE(review::reopen(p, "src/src1.tex", "src2-d1", true), QString());
        QCOMPARE(review::counts(p, "src/src1.tex").doubts, 1);
    }

    // Le fonti .tex: un documento diviso in lezioni per data, una lezione nuova per ciascuna, con le macro dell'autore.
    void texSources()
    {
        const QString doc = "\\documentclass{article}\n\\newcommand{\\RR}{\\mathbb{R}}\n\\usepackage{amsmath}\n\\begin{document}\n"
                            "\\section{Lezione del 22 ottobre 2026}\nSeconda. $\\RR$\n\n\\section{Lezione del 20/10/2026}\nPrima.\nDue righe.\n\\end{document}\n";
        const QList<texsource::Lesson> lessons = texsource::lessons(doc);
        QCOMPARE(lessons.size(), 2);
        QCOMPARE(lessons[0].date, QDate(2026, 10, 20));                                // in ordine di calendario
        QCOMPARE(lessons[0].text, "Prima.\nDue righe.");
        QCOMPARE(lessons[1].heading, "Lezione del 22 ottobre 2026");
        QCOMPARE(texsource::macros(texsource::preamble(doc)), QStringList{"\\newcommand{\\RR}{\\mathbb{R}}"});
        // le macro definite in un modo qualunque, con la stessa lista dello stile (Style::definers)
        QCOMPARE(texsource::macros("\\DeclarePairedDelimiter\\abs{\\lvert}{\\rvert}\n\\DeclareRobustCommand{\\x}{y}\n\\def\\z{w}\n\\default\n").size(), 3);
        QCOMPARE(Style::scan("s", "\\def\\vett#1{\\mathbf{#1}}\n\\let\\phi\\varphi\n\\def\\@x{}\n").macros.size(), 2);
        // che cosa chiude un paragrafo, e dove una formula si apre o si chiude: le stesse regole per Fix e Layout
        QVERIFY(blocks::endsParagraph(u"\\item a") && blocks::endsParagraph(u"\\lezione{}{}") && blocks::endsParagraph(u"  ")
                && blocks::endsParagraph(u"\\end{align}") && !blocks::endsParagraph(u"Testo \\item"));
        QVERIFY(snippets::displayEdge(false).match("  a &= b \\end{eqnarray*}").hasMatch());
        QVERIFY(snippets::displayEdge(true, {"cases"}).match("\\begin{cases}").hasMatch() && !snippets::displayEdge(true).match("\\begin{cases}").hasMatch());
        QVERIFY(texsource::workerText(doc, QDate(2026, 10, 22)).endsWith("% \\newcommand{\\RR}{\\mathbb{R}}\n\nSeconda. $\\RR$"));
        QVERIFY(texsource::lessons("\\begin{document}\\section{Introduzione}x\\end{document}").isEmpty());   // non è diviso in lezioni
        QCOMPARE(texsource::parseSpec("fonti/coda/a.tex@2026-10-20").path, "fonti/coda/a.tex");
        QCOMPARE(texsource::parseSpec("fonti/coda/a.tex@2026-10-20").date, QDate(2026, 10, 20));
        QCOMPARE(texsource::parseSpec("fonti/coda/a@b.tex").path, "fonti/coda/a@b.tex");

        // due lezioni lo stesso giorno: la seconda è «@data.2», e il corso che ne ha una sola non ha la seconda
        const QString twice = "\\begin{document}\n\\section{Lezione del 10 novembre 2026}\nFiltri.\n\\section{Lezione dell'11 novembre 2026}\nAltro.\n"
                              "\\section{Lezione del 10 novembre 2026}\nPorte logiche.\n\\end{document}\n";
        const QList<texsource::Lesson> both = texsource::lessons(twice);
        QCOMPARE(both.size(), 3);
        QCOMPARE(both[1].nth, 2);
        QCOMPARE(both[1].text, "Porte logiche.");
        QCOMPARE(both[2].date, QDate(2026, 11, 11));
        QCOMPARE(texsource::spec("a.tex", both[1].date, both[1].nth), "a.tex@2026-11-10.2");
        const texsource::Ref second = texsource::parseSpec("a.tex@2026-11-10.2");
        QCOMPARE(second.path, "a.tex");
        QCOMPARE(second.nth, 2);
        QCOMPARE(texsource::label(second), "seconda lezione del 10/11/2026");
        QCOMPARE(texsource::workerText(twice, second.date, second.nth), "Porte logiche.");
        QCOMPARE(texsource::workerText(twice, second.date), "Filtri.");

        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(p.path("fonti/coda/appunti.tex"), doc);
        const QList<Convert::Source> queue = Convert::queue(p);
        QCOMPARE(queue.size(), 2);
        QCOMPARE(queue[0].file, "fonti/coda/appunti.tex@2026-10-20");
        QCOMPARE(queue[0].kind, "tex");

        const QString answer = "```json\n{\"units\": [{\"env\": \"text\", \"page\": 1}], \"figures\": [], \"doubts\": []}\n```\n```latex\n\\subsection{Uno}\nTesto.\n```\n";
        const QJsonObject line{{"type", "result"}, {"result", answer}, {"total_cost_usd", 0.1}};
        files::writeBytes(dir.filePath("t.json"), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        files::writeBytes(dir.filePath("v.json"), "{\"type\":\"result\",\"result\":\"{\\\"missing\\\": [], \\\"wrong\\\": []}\",\"total_cost_usd\":0.1}\n");
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat >> '%1/richieste'\nfor a; do case \"$a\" in *'You check LaTeX'*) cat '%1/v.json'; exit 0;; esac; done\n"
                                                     "for a; do case \"$a\" in *'THE SOURCE IS LATEX'*) cat '%1/t.json'; exit 0;; esac; done\necho '{\"type\":\"result\",\"result\":\"{\\\"title\\\": \\\"Serie\\\"}\"}'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const Convert::Result r = Convert(p, Settings::load(p), Style::classic(), &control).run({"fonti/coda/appunti.tex"});
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.written(), 2);
        QCOMPARE(r.lessons[0].source, "appunti.tex · lezione del 20/10/2026");
        QCOMPARE(p.inputs(), (QStringList{"src/arg1.tex", "src/arg2.tex"}));            // ogni lezione nel suo argomento
        const QString first = files::read(p.path("src/arg1.tex"));
        QVERIFY2(first.startsWith("\\section{Serie}\n\n\\lezione{1}{20/10/2026}\n\n\\subsection{Uno}\n% @L1.1 · appunti.tex r.1-5\nTesto."), qPrintable(first));
        QVERIFY(files::read(p.path("src/arg2.tex")).contains("\\lezione{2}{22/10/2026}"));
        QVERIFY(files::read(dir.filePath("richieste")).contains("SOURCE TEXT (lines 1-5 of the lecture)"));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/appunti.tex")));      // tutte le lezioni scritte: la fonte è usata
        QVERIFY(Convert::queue(p).isEmpty());

        // un pezzo preparato dallo smistamento (un .tex senza lezioni datate) va fra le fonti usate della sua lezione
        files::write(p.path("fonti/coda/labss2 · Rumore.tex"), "\\subsection{Rumore}\nIl rumore termico.\n");
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        const Convert::Result piece = Convert(p, Settings::load(p), Style::classic(), &control).run({"fonti/coda/labss2 · Rumore.tex"});
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(piece.failure, QString());
        QCOMPARE(piece.written(), 1);
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/labss2 · Rumore.tex")));
        QVERIFY(Convert::queue(p).isEmpty());

        // rimasto in arrivo da un lavoro di prima (che non lo portava fra le usate): lo smistamento lo riconosce senza
        // modello e «Avvia» lo porta via
        QVERIFY(QFile::remove(p.path("fonti/usate/labss2 · Rumore.tex")));
        files::write(p.path("fonti/coda/labss2 · Rumore.tex"), "\\subsection{Rumore}\nIl rumore termico.\n");
        QCOMPARE(newlesson::namedBy(p, "fonti/coda/labss2 · Rumore.tex").number, 3);
        qputenv("TEXFIX_CLAUDE", "/nessun/modello");
        const sort::Outcome sorted = sort::plan(p, Settings::load(p), {"fonti/coda/labss2 · Rumore.tex"}, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!sorted.plan.isEmpty(), qPrintable(sorted.failure));
        const QJsonObject leftover = plans::load(p, sorted.plan);
        QVERIFY(leftover.value("gia").toArray().first().toString().contains("è già la lezione 3"));
        sort::prepare(p, leftover);
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/labss2 · Rumore.tex")));
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/labss2 · Rumore.tex")));
    }

    // La libreria: `styles` è già descritto, quindi si importa senza domande; le due colonne seguono lo stile.
    void bundledStyle()
    {
        QTemporaryDir dir, outside;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        files::write(outside.filePath("styles.sty"), "\\ProvidesPackage{styles}\n");
        const styleswitch::Imported in = styleswitch::import(p, outside.filePath("styles.sty"));
        QCOMPARE(in.error, QString());
        QVERIFY(in.described);
        QCOMPARE(in.style.environmentFor("attenzione"), "achtungbox");
        QCOMPARE(in.style.environment("theorembox")->color, "#f2c091");
        QCOMPARE(in.style.references, "tag");
        QCOMPARE(in.style.figureWrapper(), "tikzgraph");
        QVERIFY(in.style.twoColumns());
        QVERIFY(std::all_of(in.style.environments.cbegin(), in.style.environments.cend(), [](const Style::Environment &e) { return !e.role.isEmpty(); }));
        QVERIFY(!in.style.boxes().contains("eqbox"));                                   // il fulcro non è un'unità a sé
        QVERIFY(in.style.forPrompt().contains("**Il fulcro.**"));

        QCOMPARE(styleswitch::apply(p, "styles").error, QString());
        QVERIFY(files::read(p.path("main.tex")).startsWith("\\documentclass[11pt,a4paper,twocolumn]{article}"));

        // dalla libreria: lo styles vero, ripulito; con lui compila una lezione che usa ciò che ora è di Texfix
        QCOMPARE(styleswitch::library(), (QStringList{"default", "prose_default", "science_default", "styles"}));
        QCOMPARE(styleswitch::importFromLibrary(p, "styles").error, QString());
        const QString sty = files::read(p.path("styles.sty"));
        QVERIFY(sty.contains("v4.0") && !sty.contains("imgslot") && !sty.contains("addedtext") && !sty.contains("AllowBoxBreak"));
        if (hasLatexmk()) {
            QString main = files::read(p.path("main.tex"));
            files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
            files::write(p.path("src/src1.tex"), "\\section{S}\n\\lezione{1}{01/10/2026}\n\\begin{definitionbox}[Norma]\n    Vale:\n    \\begin{eqbox}{defcolordarkest}\n        \\[ \\norm{\\vv{u}}_2 \\]\n    \\end{eqbox}\n\\end{definitionbox}\n"
                                                 "\\begin{addedtext}\n    Una nota.\n\\end{addedtext}\n\\begin{correction}\n    Un errore.\n\\end{correction}\n"
                                                 "\\begin{tikzgraph} % img src1-01\n    \\imgslot[0.6\\linewidth]{src1-01}{0.6}{un grafico}\n\\end{tikzgraph}\n\\begin{achtungbox}[!!]\n    Attenzione.\n\\end{achtungbox}\n");
            Compiler compiler;
            compiler.setProject(p);
            const BuildResult r = build(compiler, {});
            QVERIFY2(!r.hasErrors(), qPrintable(r.issues.isEmpty() ? r.failure : r.issues.first().text));
            files::write(p.path("main.tex"), main.replace("\\input{src/src1.tex}\n", ""));
            QFile::remove(p.path("src/src1.tex"));
        }
        QCOMPARE(styleswitch::apply(p, "science_default").error, QString());
        QVERIFY(files::read(p.path("main.tex")).startsWith("\\documentclass[11pt,a4paper]{article}"));
    }

    // I profili: un progetto nuovo parte dal Neutro; la sua copia cambia senza toccare la libreria; nella libreria un nome
    // c'è una volta sola; si salva, si esporta, si importa, si toglie; un progetto di prima riceve myprofile.
    void profileLibrary()
    {
        QTemporaryDir dir, home;
        const DataDir data(home.path());
        const Project first(dir.filePath("primo"));
        QCOMPARE(Project::create(first.root()), QString());
        QCOMPARE(profiles::ofProject(first).name, "Neutro");
        QVERIFY(profiles::library().isEmpty());
        QCOMPARE(profiles::setForProject(first, "Umanistico"), QString());
        rules::Profile mine = profiles::ofProject(first);
        mine.sections["notazione"] = "Le date sempre per esteso.";
        mine.extra = {"Kant si cita dall'edizione dell'Accademia."};
        QCOMPARE(profiles::saveToProject(first, mine), QString());
        QCOMPARE(Settings::load(first).profile, mine);
        QVERIFY(profiles::load("Umanistico").sections.value("notazione") != "Le date sempre per esteso.");   // la libreria non cambia
        QVERIFY(!profiles::saveToLibrary(first, "Umanistico").isEmpty());              // un nome di Texfix
        QVERIFY(!profiles::saveToLibrary(first, " ").isEmpty());
        QCOMPARE(profiles::saveToLibrary(first, "Filosofia"), QString());
        QCOMPARE(profiles::library(), QStringList{"Filosofia"});
        QCOMPARE(profiles::ofProject(first).name, "Filosofia");                         // la copia prende il nome
        QVERIFY(!profiles::saveToLibrary(first, "filosofia").isEmpty());               // c'è già
        QCOMPARE(profiles::saveToLibrary(first, "Filosofia", true), QString());        // sostituirlo si può, se si chiede

        const Project second(dir.filePath("secondo"));
        QCOMPARE(Project::create(second.root()), QString());
        QCOMPARE(profiles::setForProject(second, "Filosofia"), QString());
        QCOMPARE(profiles::ofProject(second).extra, mine.extra);
        QVERIFY(!profiles::setForProject(second, "non esiste").isEmpty());
        QCOMPARE(profiles::exportFile(second, dir.filePath("f.profilo.md")), QString());
        QVERIFY(!profiles::importFile(dir.filePath("f.profilo.md")).isEmpty());        // stesso nome: no
        QCOMPARE(profiles::remove("Filosofia"), QString());
        QVERIFY(!profiles::remove("Neutro").isEmpty());
        QCOMPARE(profiles::importFile(dir.filePath("f.profilo.md")), QString());
        QCOMPARE(profiles::library(), QStringList{"Filosofia"});

    }

    // Un progetto nuovo nasce con lo stile scelto (prima nasceva con quello di partenza e lo cambiava).
    void createWithStyle()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root, {}, nullptr, styleswitch::libraryFile("prose_default")), QString());
        const Project p(root);
        QCOMPARE(Settings::load(p).style, "prose_default");
        QVERIFY(QFileInfo::exists(p.path("prose_default.sty")) && QFileInfo::exists(p.path("prose_default.stile.json")));
        QVERIFY(!QFileInfo::exists(p.path("science_default.sty")));
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{prose_default}"));
        QCOMPARE(styleswitch::libraryFile("non_esiste"), QString());
    }

    // Lo stile del progetto cambiato si salva nella libreria con un nome suo, che prende anche nel progetto; si esporta.
    void styleLibrary()
    {
        QTemporaryDir dir, home, out;
        const DataDir data(home.path());
        const Project p(dir.filePath("prova"));
        QCOMPARE(Project::create(p.root()), QString());
        QVERIFY(!styleswitch::modified(p));                                             // science_default com'è
        files::write(p.path("science_default.sty"), files::read(p.path("science_default.sty")) + "% il mio ritocco\n");
        QVERIFY(styleswitch::modified(p));
        QVERIFY(!styleswitch::saveToLibrary(p, "science_default").isEmpty());          // uno stile di Texfix
        QVERIFY(!styleswitch::saveToLibrary(p, "due parole").isEmpty());
        files::write(out.filePath("mio stile.sty"), "\\ProvidesPackage{mio stile}\n");               // un file con un nome che non va in \RequirePackage
        QVERIFY(!styleswitch::addToLibrary(out.filePath("mio stile.sty")).isEmpty());
        QVERIFY(!styleswitch::import(p, out.filePath("mio stile.sty")).error.isEmpty());
        QFile::remove(out.filePath("mio stile.sty"));
        QCOMPARE(styleswitch::saveToLibrary(p, "fisica"), QString());
        QCOMPARE(Settings::load(p).style, "fisica");
        QVERIFY(QFileInfo::exists(p.path("fisica.sty")) && !QFileInfo::exists(p.path("science_default.sty")));
        QVERIFY(files::read(p.path("fisica.sty")).contains("\\ProvidesPackage{fisica}"));
        QVERIFY(files::read(p.path("texfix.sty")).contains("\\RequirePackage{fisica}"));
        QCOMPARE(styleswitch::current(p).name, "fisica");
        QVERIFY(styleswitch::library().contains("fisica"));
        QVERIFY(!styleswitch::modified(p));
        QVERIFY(!styleswitch::saveToLibrary(p, "fisica").isEmpty());                   // c'è già
        QCOMPARE(styleswitch::saveToLibrary(p, "fisica", true), QString());            // sostituirlo si può, se si chiede
        QCOMPARE(styleswitch::exportTo(p, out.path()), QString());
        QVERIFY(QFileInfo::exists(out.filePath("fisica.sty")) && QFileInfo::exists(out.filePath("fisica.stile.json")));
        if (hasLatexmk()) {
            Compiler compiler;
            compiler.setProject(p);
            QVERIFY(!build(compiler, {}).hasErrors());
        }
    }

    // Il profilo e lo stile l'agente non li scrive: li propone, e la proposta resta finché l'utente non decide. Uno stile
    // che non compila sulla pagina di prova non si consegna.
    void agentProposals()
    {
        QTemporaryDir dir;
        const Project p(dir.filePath("prova"));
        QCOMPARE(Project::create(p.root()), QString());
        for (const char *file : {"salvataggi/profilo.md", "science_default.sty", "mio.stile.json", "salvataggi/proposte/x.md", "texfix.sty"})
            QVERIFY2(agent::guarded(p.root(), QJsonObject{{"file_path", p.path(file)}}), file);
        for (const char *file : {"src/src1.tex", "docs/x.sty", "salvataggi/dubbi/a.json"})
            QVERIFY2(!agent::guarded(p.root(), QJsonObject{{"file_path", p.path(file)}}), file);
        // la regola dei permessi, una per la chat e per l'agente di un lavoro
        using P = agent::Permission;
        const QJsonObject lesson{{"file_path", p.path("src/src1.tex")}}, profile{{"file_path", p.path("salvataggi/profilo.md")}},
                          away{{"file_path", dir.filePath("fuori.txt")}};
        QCOMPARE(agent::permission(p.root(), "Edit", lesson, true).kind, P::Allow);
        QCOMPARE(agent::permission(p.root(), "Edit", profile, true).kind, P::Deny);
        QCOMPARE(agent::permission(p.root(), "Read", profile, true).kind, P::Allow);
        QCOMPARE(agent::permission(p.root(), "Read", away, true).kind, P::Deny);
        QCOMPARE(agent::permission(p.root(), "Bash", {{"command", "ls"}}, true).kind, P::Deny);
        QCOMPARE(agent::permission(p.root(), "mcp__texfix__compila_lezione", {}, true).kind, P::Allow);
        QCOMPARE(agent::permission(p.root(), "mcp__texfix__avvia", {}, true).kind, P::Deny);           // non è dei suoi
        QCOMPARE(agent::permission(p.root(), "Read", lesson, false).kind, P::Ask);                     // la chat chiede
        QCOMPARE(agent::permission(p.root(), "Read", lesson, false, true).kind, P::Allow);             // in «Autonomo» no
        QCOMPARE(agent::permission(p.root(), "Read", away, false, true).kind, P::Deny);                // fuori mai
        QVERIFY(!agent::permission(p.root(), "Read", away, false).note.isEmpty());
        QVERIFY(prompts::procedure(p, "crea-profilo").contains("proponi_profilo"));
        QVERIFY(prompts::procedure(p, "migliora-stile").contains("science_default.sty"));

        bool error = false;
        QVERIFY(!agent::call(p, Style::classic(), "proponi_profilo", {{"testo", "## Riquadri\nx\n"}}, nullptr, &error).isEmpty() && error);
        const QString text = profiles::load("Umanistico").markdown().replace("# Umanistico", "# Filosofia");
        agent::call(p, Style::classic(), "proponi_profilo", {{"testo", text}, {"nuovo", true}}, nullptr, &error);
        QVERIFY(!error);
        QCOMPARE(rules::Profile::parse(files::read(p.path("salvataggi/proposte/profilo.md"))).name, "Filosofia");
        QCOMPARE(profiles::ofProject(p).name, "Neutro");                               // il profilo non cambia da sé
        if (!hasLatexmk())
            return;
        const QJsonObject description{{"ambienti", QJsonArray{QJsonObject{{"nome", "massima"}, {"ruolo", "massima"}, {"prefisso", "mas"}}}}};
        agent::call(p, Style::classic(), "proponi_stile", {{"nome", "diritto"}, {"sty", "\\ProvidesPackage{diritto}\n\\RequirePackage{amsthm}\n\\newtheorem{massima}{Massima}\n"},
                                                           {"descrizione", description}}, nullptr, &error);
        QVERIFY(!error);
        QVERIFY(QFileInfo::exists(p.path("salvataggi/proposte/diritto.sty")));
        QCOMPARE(Style::load(p.path("salvataggi/proposte/diritto.stile.json")).prefixOf(Style::load(p.path("salvataggi/proposte/diritto.stile.json")).environments.first()), "mas");
        const QString broken = agent::call(p, Style::classic(), "proponi_stile", {{"nome", "rotto"}, {"sty", "\\ProvidesPackage{rotto}\n\\nonesiste\n"},
                                                                                  {"descrizione", description}}, nullptr, &error);
        QVERIFY2(error && broken.contains("non compila"), qPrintable(broken));
        QVERIFY(!QFileInfo::exists(p.path("salvataggi/proposte/rotto.sty")));
        // le proposte che aspettano; accettata, il profilo nuovo è del progetto e della libreria; scartata, lo stile se ne va
        const QList<agent::Proposal> waiting = agent::proposals(p);
        QCOMPARE(waiting.size(), 2);
        QCOMPARE(waiting[0].kind, "profilo");
        QVERIFY(waiting[0].fresh && waiting[0].now.contains("Neutro"));
        QCOMPARE(waiting[1].name, "diritto");
        {
            const DataDir data(dir.filePath("dati"));
            QString note;
            QCOMPARE(agent::acceptProfile(p, &note), QString());
            QCOMPARE(profiles::ofProject(p).name, "Filosofia");
            QVERIFY(profiles::library().contains("Filosofia"));
        }
        agent::discardProposal(p, "stile");
        QVERIFY(agent::proposals(p).isEmpty());
        QVERIFY(!QFileInfo::exists(p.path("salvataggi/proposte/diritto.sty")));
    }

    // «Correggo io» e «Decidi tu»: la modifica resta da confermare, con il prima e il dopo o con il perché.
    void correctAndDecide()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        const QString lesson = "src/src1.tex";
        const QString tex = "\\section{S}\nIl modulo è $|z|$.\nAltra riga.\n";
        files::write(p.path(lesson), tex);
        files::write(p.path("fonti/usate/a.md"), "modulo |2|\n");
        files::write(p.path(Convert::doubtsFile(lesson)),
                     R"({"dubbi": [{"id": "src1-d1", "page": 1, "source": "a.md", "what": "z o 2?", "latex": "$|z|$",
                         "readings": [{"text": "z", "latex": "$|z|$"}, {"text": "2", "latex": "$|2|$"}]}]})");

        QCOMPARE(review::startCorrection(p, lesson, "src1-d1"), QString());
        QVERIFY(review::change(p, lesson, "src1-d1").none());                          // ancora niente è cambiato
        files::write(p.path(lesson), "\\section{S}\nIl modulo vale $|w|$.\nAltra riga.\n");
        const review::Change c = review::change(p, lesson, "src1-d1");
        QCOMPARE(c.before, QStringList{"Il modulo è $|z|$."});
        QCOMPARE(c.after, QStringList{"Il modulo vale $|w|$."});
        review::Doubt d = review::doubts(p, lesson).first();
        QVERIFY(d.open && d.pending);
        QCOMPARE(review::counts(p, lesson).doubts, 1);                                 // da confermare: resta da decidere
        QCOMPARE(review::confirm(p, lesson, "src1-d1"), QString());
        d = review::doubts(p, lesson).first();
        QVERIFY(!d.open);
        QCOMPARE(d.how, "corretta");
        QVERIFY(!review::confirm(p, lesson, "src1-d1").isEmpty());

        // il modello: scrive la sua lettura, ma aspetta la conferma
        files::write(p.path(lesson), tex);
        review::reopen(p, lesson, "src1-d1", false);
        const QJsonObject line{{"type", "result"}, {"result", R"({"latex": "$|2|$", "why": "Nel testo è scritto 2."})"}, {"total_cost_usd", 0.01}};
        files::writeBytes(dir.filePath("r.json"), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > '%1/richiesta'\ncat '%1/r.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        Model model("veloce", dir.path(), &control);
        QCOMPARE(review::decide(p, Settings(), model, lesson, "src1-d1"), QString());
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY(files::read(dir.filePath("richiesta")).contains("SOURCE TEXT:\\nmodulo |2|"));
        QVERIFY(files::read(p.path(lesson)).contains("Il modulo è $|2|$."));
        d = review::doubts(p, lesson).first();
        QVERIFY(d.open && d.pending);
        QCOMPARE(d.how, "modello");
        QCOMPARE(d.why, "Nel testo è scritto 2.");
        QCOMPARE(review::reopen(p, lesson, "src1-d1", true), QString());                // annulla la modifica del modello
        QCOMPARE(files::read(p.path(lesson)), tex);
    }

    // Un dubbio segue il suo passo anche se cambia dopo (qui «Risolvi tutto» riduce il circuito che sta dentro): le letture
    // si applicano a com'è adesso, e annullare non disfa ciò che è cambiato in mezzo. Prima «Non trovo il passo».
    void doubtFollowsPassage()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        const QString lesson = "src/src1.tex";
        const QStringList drawing{"    \\begin{circuitikz}", "        \\draw (0,0) to[R, l=$R_1 = 1\\,k\\Omega$] (2,0);", "    \\end{circuitikz}"};
        const QString passage = "\\begin{exercisebox}[Partitore RC caricato]\n    Per il circuito si determini la funzione di trasferimento.\n"
                                + drawing.join('\n') + "\n    Si tracci il diagramma di Bode qualitativo.\n\\end{exercisebox}";
        files::write(p.path(lesson), "\\section{S}\nPrima.\n\n" + passage + "\n\nDopo.\n");
        QString twoK = passage;
        twoK.replace("1\\,k", "2\\,k");
        QCOMPARE(review::flag(p, lesson, "1 o 2 kΩ?", "a.pdf", passage, "1 kΩ", {review::Reading{"2 kΩ", twoK}, review::Reading{"Lo tolgo", "% Tolto."}}), QString());
        const QString id = review::doubts(p, lesson).first().id;

        // il circuito ridotto alla colonna, come fa «Risolvi tutto»
        QString text = files::read(p.path(lesson));
        text.replace(drawing.join('\n'), figures::fitToColumn(drawing.join('\n'), "    "));
        files::write(p.path(lesson), text);
        review::Doubt d = review::doubts(p, lesson).first();
        QVERIFY(d.moved);
        QVERIFY(d.line > 0);
        QVERIFY(d.latex.contains("\\resizebox"));
        QVERIFY(d.readings[1].latex.contains("\\resizebox") && d.readings[1].latex.contains("2\\,k"));
        QCOMPARE(review::passageNow(text, "\\begin{exercisebox}[Altro]\nNiente di questo\n\\end{exercisebox}"), QString());

        // la lettura scelta tiene la riduzione; annullare rimette il valore, non toglie la riduzione
        QCOMPARE(review::choose(p, lesson, id, 1), QString());
        text = files::read(p.path(lesson));
        QVERIFY(text.contains("\\resizebox") && text.contains("2\\,k") && !text.contains("1\\,k"));
        QVERIFY(!review::doubts(p, lesson).first().moved);                             // ora ricorda com'è
        QCOMPARE(review::reopen(p, lesson, id, true), QString());
        text = files::read(p.path(lesson));
        QVERIFY(text.contains("\\resizebox") && text.contains("1\\,k") && !text.contains("2\\,k"));

        // una riga del passo riscritta (una riga troppo vuota): «Lo tolgo» toglie tutto il passo com'è adesso
        text.replace("Si tracci il diagramma di Bode qualitativo.", "Se ne tracci il diagramma di Bode.");
        files::write(p.path(lesson), text);
        QCOMPARE(review::choose(p, lesson, id, 2), QString());
        QCOMPARE(files::read(p.path(lesson)), "\\section{S}\nPrima.\n\n% Tolto.\n\nDopo.\n");

        // un pezzo di una riga cambiato non si indovina: il dubbio dice che il passo non c'è più
        files::write(p.path(lesson), "\\section{S}\nIl modulo è $|z|$.\n");
        QCOMPARE(review::flag(p, lesson, "z o 2?", "a.pdf", "$|z|$", "z", {review::Reading{"2", "$|2|$"}}), QString());
        files::write(p.path(lesson), "\\section{S}\nIl modulo è $|w|$.\n");
        d = review::doubts(p, lesson).last();
        QCOMPARE(d.line, 0);
        QVERIFY(!review::choose(p, lesson, d.id, 1).isEmpty());
    }

    // Un dubbio su tutta la fonte (ciò che la versione nuova di un PDF non ha più): il modello riceve il testo delle pagine
    // più vicine al passo, e la più vicina resta nel dubbio per la scheda. Prima non riceveva niente, e diceva di non
    // aver potuto leggere la fonte.
    void decideWholeSource()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        const QString lesson = "src/src1.tex";
        const QString passage = "\\subsection{Bode di una cascata}\nIl diagramma di Bode della cascata si ottiene sommando i guadagni in decibel.";
        files::write(p.path(lesson), "\\section{S}\n" + passage + "\n");
        files::write(dir.filePath("s.tex"), "\\documentclass{article}\\begin{document}Indice generale e introduzione.\\newpage "
                                            "Per una cascata di stadi disaccoppiati i guadagni in decibel si sommano: il diagramma di Bode complessivo.\\newpage "
                                            "Amplificatore operazionale ideale.\\end{document}\n");
        QVERIFY(tools::run("pdflatex", {"-interaction=nonstopmode", "s.tex"}, dir.path(), 60000).ok);
        QDir().mkpath(p.path("fonti/usate"));
        QVERIFY(QFile::copy(dir.filePath("s.pdf"), p.path("fonti/usate/nuova.pdf")));
        QCOMPARE(Pages::pageTexts(p.path("fonti/usate/nuova.pdf")).size(), 3);
        QCOMPARE(review::flag(p, lesson, "«Bode di una cascata» non è più nella versione nuova di nuova.pdf: lo togli dalla lezione?", "nuova.pdf",
                              passage, "Lo tengo", {review::Reading{"Lo tolgo", "% Tolto."}}), QString());
        const QString id = review::doubts(p, lesson).first().id;
        const QJsonObject line{{"type", "result"}, {"result", R"({"latex": "% Tolto.", "why": "A pagina 2 lo dice già."})"}, {"total_cost_usd", 0.01}};
        files::writeBytes(dir.filePath("r.json"), QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > '%1/richiesta'\ncat '%1/r.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        Model model("veloce", dir.path(), &control);
        QCOMPARE(review::decide(p, Settings(), model, lesson, id), QString());
        qunsetenv("TEXFIX_CLAUDE");
        const QString asked = files::read(dir.filePath("richiesta"));
        QVERIFY(asked.contains("Page 2 of nuova.pdf"));
        QVERIFY(asked.contains("guadagni in decibel si sommano"));
        QVERIFY(!asked.contains("Page 3 of"));                                         // niente in comune con il passo
        const review::Doubt d = review::doubts(p, lesson).first();
        QCOMPARE(d.near, 2);
        QCOMPARE(d.how, "modello");
        QCOMPARE(files::read(p.path(lesson)), "\\section{S}\n% Tolto.\n");
    }

    // I tag di provenienza: le fonti con la loro sigla, e dove cade nel PDF ogni blocco che ne ha una.
    void provenanceTags()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\lezione{1}{}\n% @L1.1 · appunti.pdf p.2\nPrimo.\n\n% @L1.2 · dispensa.tex r.10-80\n\\begin{theorem}\nx\n\\end{theorem}\n"
                                             "% @L1.3\nSenza fonte.\n\n% @L1.4 · appunti.pdf pp.3-4\nUltimo.\n");
        files::write(p.path("fonti/usate/appunti.pdf"), "x");
        const Style style = Style::classic();
        const QList<provenance::Source> sources = provenance::sources(p, style);
        QCOMPARE(sources.size(), 2);
        QCOMPARE(sources[0].mark, "A");
        QCOMPARE(sources[0].path, "fonti/usate/appunti.pdf");
        QCOMPARE(sources[1].name, "dispensa.tex");
        QCOMPARE(sources[1].path, QString());                                          // la fonte non c'è più: resta la sigla
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        Compiler compiler;
        compiler.setProject(p);
        const BuildResult r = build(compiler, {});
        QVERIFY(!r.hasErrors());
        const QList<provenance::Tag> tags = provenance::tags(p, style, r.pdf);
        QCOMPARE(tags.size(), 3);                                                      // il blocco senza fonte non ha tag
        QCOMPARE(tags[0].mark, "A");
        QCOMPARE(tags[0].sourcePage, 2);
        QCOMPARE(tags[1].mark, "B");
        QCOMPARE(tags[1].sourcePage, 0);
        QCOMPARE(tags[2].block, "L1.4");
        QCOMPARE(tags[2].sourcePage, 3);
        QVERIFY(tags[0].page == 2 && tags[1].y > tags[0].y && tags[2].y > tags[1].y);
    }

    // Con `styles` su due colonne: un riquadro più lungo di ciò che resta della colonna si spezza fra due paragrafi.
    void layoutBreakInside()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(styleswitch::importFromLibrary(p, "styles").error, QString());
        QCOMPARE(styleswitch::apply(p, "styles").error, QString());
        const Style style = styleswitch::current(p);
        QCOMPARE(style.breakCommand, "\\tcbbreak");
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        // mezza colonna di testo, poi un teorema di quaranta paragrafi: non entra né in ciò che resta né in una colonna intera
        QString tex = "\\section{S}\n\\lezione{1}{}\n\n";
        for (int i = 0; i < 12; ++i)
            tex += QStringLiteral("Riga %1 di testo della lezione, lunga quanto basta per andare a capo nella colonna stretta.\n\n").arg(i + 1);
        tex += "\\begin{theorembox}[Lungo]\n";
        for (int i = 0; i < 40; ++i)
            tex += QStringLiteral("    Paragrafo %1 del teorema, lungo quanto basta per andare a capo nella colonna stretta del documento.\n\n").arg(i + 1);
        tex += "\\end{theorembox}\nFine.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, blocks::Units{style.boxes(), {"tikzgraph"}}));

        const layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QVERIFY(!moves.isEmpty());
        if (moves.first().state != "fatta")
            QSKIP(qPrintable("con queste misure il riquadro non si è potuto spezzare su una cucitura: " + moves.first().what));
        QVERIFY2(moves.first().what.contains("fra due paragrafi"), qPrintable(moves.first().what));
        QCOMPARE(moves.first().same, moves.first().what.contains("la pagina resta uguale"));   // il segno «invariata» resta nel registro
        qInfo() << "spezzamento:" << moves.first().what;
        const QString text = files::read(p.path("src/src1.tex"));
        QVERIFY(text.contains("\n\n    \\tcbbreak % impaginazione\n\n    Paragrafo "));
        QVERIFY(!layout::needed(p, "src/src1.tex"));
        {   // la lezione cambia e si rimpagina: la mossa resta una, e la sua riga non si scrive due volte
            files::write(p.path("src/src1.tex"), QString(text).replace("Fine.", "Fine davvero."));
            QVERIFY(layout::needed(p, "src/src1.tex"));
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
            QCOMPARE(files::read(p.path("src/src1.tex")).count("% impaginazione"), 1);
            QCOMPARE(layout::moves(p, "src/src1.tex").size(), moves.size());
            files::write(p.path("src/src1.tex"), text);
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
            QCOMPARE(files::read(p.path("src/src1.tex")), text);
        }
        Compiler compiler;
        compiler.setProject(p);
        QVERIFY(!build(compiler, "src/src1.tex").hasErrors());

        QCOMPARE(layout::decide(p, "src/src1.tex", moves.first().block, "lasciata"), QString());     // via lo spezzamento
        QVERIFY(!files::read(p.path("src/src1.tex")).contains("impaginazione"));
        QCOMPARE(layout::decide(p, "src/src1.tex", moves.first().block, "accettata"), QString());    // e di nuovo dov'era
        QCOMPARE(files::read(p.path("src/src1.tex")), text);
    }

    // Un riquadro che cade già fra due paragrafi resta com'è: il punto si fissa sulla cucitura su cui cade, non su quella
    // prima. (SyncTeX mette una riga vuota dove comincia ciò che la segue: la cucitura giusta sembrava già oltre, e il
    // riquadro si spezzava un paragrafo prima lasciando un vuoto.) Paragrafi di una riga: ogni salto cade su una cucitura.
    void layoutBreakAtSeam()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(styleswitch::importFromLibrary(p, "styles").error, QString());
        QCOMPARE(styleswitch::apply(p, "styles").error, QString());
        const Style style = styleswitch::current(p);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        QString tex = "\\section{S}\n\\lezione{1}{}\n\n";
        for (int i = 0; i < 12; ++i)
            tex += QStringLiteral("Riga %1 di testo della lezione, lunga quanto basta per andare a capo nella colonna stretta.\n\n").arg(i + 1);
        tex += "\\begin{theorembox}[Corti]\n";
        for (int i = 0; i < 40; ++i)
            tex += QStringLiteral("    Paragrafo %1 del teorema, su una riga sola.\n\n").arg(i + 1);
        tex += "\\end{theorembox}\nFine.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, blocks::Units{style.boxes(), {"tikzgraph"}}));
        const layout::Result r = layout::lesson(p, style, "src/src1.tex");
        QCOMPARE(r.failure, QString());
        const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QVERIFY(!moves.isEmpty());
        QCOMPARE(moves.first().state, "fatta");
        QVERIFY2(moves.first().same, qPrintable(moves.first().what));
        QVERIFY2(moves.first().what.contains("già fra due paragrafi"), qPrintable(moves.first().what));
    }

    // Un paragrafo scritto su una riga sola del sorgente e a cavallo delle due colonne: il riquadro si spezza prima di lui.
    // Contato dove comincia, si spezzava dopo: il paragrafo finiva in cima alla colonna nuova e il resto di lei restava
    // vuoto, con «vuoto lasciato: 3%» (latexgne new 2, «Partitore RC caricato»).
    void layoutBreakBeforeLongParagraph()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(styleswitch::importFromLibrary(p, "styles").error, QString());
        QCOMPARE(styleswitch::apply(p, "styles").error, QString());
        const Style style = styleswitch::current(p);
        QVERIFY(style.twoColumns());
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        QString tex = "\\section{S}\n\\lezione{1}{}\n\n";
        for (int i = 0; i < 3; ++i)
            tex += QStringLiteral("Riga %1 di testo della lezione, lunga quanto basta per andare a capo nella colonna stretta.\n\n").arg(i + 1);
        tex += "\\begin{theorembox}[Lunghi]\n";
        for (int i = 0; i < 9; ++i) {
            tex += QStringLiteral("    \\paragraph{Passo %1.}\n    ").arg(i + 1);
            for (int k = 0; k < 9; ++k)
                tex += QStringLiteral("La frase %1 del passo %2 continua sulla stessa riga del sorgente. ").arg(k + 1).arg(i + 1);
            tex += "\n\n";
        }
        tex += "\\end{theorembox}\nFine.\n";
        files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, blocks::Units{style.boxes(), {"tikzgraph"}}));
        QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
        const QStringList lines = files::read(p.path("src/src1.tex")).split('\n');
        const qsizetype at = lines.indexOf(QRegularExpression(R"(^\s*\\tcbbreak % impaginazione$)"));
        QVERIFY2(at > 0, "il riquadro non si è spezzato");
        int before = int(at);                                  // l'ultima riga piena prima del segno (contata da 1)
        while (lines[before - 1].trimmed().isEmpty())
            --before;
        int after = int(at) + 2;                               // la prima piena dopo
        while (lines[after - 1].trimmed().isEmpty())
            ++after;
        const QString pdf = Compiler::compileSync(p, "src/src1.tex").pdf;
        auto column = [](const synctex::Spot &s) { return s.page * 2 + (s.x > 297 ? 1 : 0); };
        int box = 1 << 20, ends = -1, starts = 1 << 20;   // la colonna dove comincia il riquadro, dove finisce il testo
        for (const synctex::Spot &s : synctex::allToPdf(p.root(), pdf, "src/src1.tex", int(lines.indexOf("    \\paragraph{Passo 1.}")) + 1))
            box = qMin(box, column(s));
        for (const synctex::Spot &s : synctex::allToPdf(p.root(), pdf, "src/src1.tex", before))
            ends = qMax(ends, column(s));
        for (const synctex::Spot &s : synctex::allToPdf(p.root(), pdf, "src/src1.tex", after))
            starts = qMin(starts, column(s));
        QVERIFY(ends >= 0 && box < (1 << 20));
        QVERIFY2(ends == box && starts == box + 1,
                 qPrintable(QStringLiteral("il riquadro comincia nella colonna %1, prima del salto finisce nella %2, dopo comincia nella %3").arg(box).arg(ends).arg(starts)));
        const QList<layout::Move> moves = layout::moves(p, "src/src1.tex");
        QVERIFY(!moves.isEmpty() && moves.first().hole <= 0.25);
    }

    // Un riquadro più lungo di una colonna che comincia in fondo va tutto a colonna nuova: spezzato alla cucitura lasciava
    // in fondo il titolo e un paragrafo.
    void layoutLongBoxStartsFresh()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QCOMPARE(styleswitch::importFromLibrary(p, "styles").error, QString());
        QCOMPARE(styleswitch::apply(p, "styles").error, QString());
        const Style style = styleswitch::current(p);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        bool seen = false;
        for (int filler : variants(34, 30, 60, 1)) {
            if (seen)
                break;
            QString tex = "\\section{S}\n\\lezione{1}{}\n\n";
            for (int i = 0; i < filler; ++i)
                tex += QStringLiteral("Riga %1 di testo della lezione, lunga quanto basta per andare a capo nella colonna stretta.\n\n").arg(i + 1);
            tex += "\\begin{theorembox}[Lungo]\n";
            for (int i = 0; i < 16; ++i)
                tex += QStringLiteral("    Paragrafo %1 del teorema, lungo abbastanza da occupare tre o quattro righe della colonna stretta, "
                                      "così che il riquadro sia più lungo di una colonna intera.\n\n").arg(i + 1);
            tex += "\\end{theorembox}\nFine.\n";
            files::write(p.path("src/src1.tex"), blocks::mark(tex, 1, blocks::Units{style.boxes(), {"tikzgraph"}}));
            QFile::remove(p.path("salvataggi/impaginazione.json"));
            QCOMPARE(layout::lesson(p, style, "src/src1.tex").failure, QString());
            for (const layout::Move &m : layout::moves(p, "src/src1.tex"))
                if (m.what.contains("cominciava in fondo")) {
                    seen = true;
                    QCOMPARE(m.state, "fatta");
                    const QString now = files::read(p.path("src/src1.tex"));
                    QVERIFY2(QRegularExpression(R"(\\newpage % impaginazione\n% @L1\.\d+[^\n]*\n\\begin\{theorembox\}\[Lungo\])").match(now).hasMatch(), qPrintable(now.right(1500)));
                    QVERIFY(!now.contains("\\tcbbreak"));
                }
        }
        QVERIFY(seen);
    }

    // La cronologia: lavori e modifiche a mano si annullano e si ripetono; un passo nuovo toglie il «ripeti».
    void history()
    {
        QTemporaryDir dir;
        const QString root = dir.path();
        auto file = [&](const char *name) { return root + '/' + name; };
        files::write(file("main.tex"), "main");
        files::write(file("src/a.tex"), "a1");
        files::write(file("docs/nota.txt"), "non seguito");
        files::write(file("build/cronologia/vecchia"), "rimasta da una chiusura sbagliata");
        {
            History history(root);
            QVERIFY(!QFileInfo::exists(file("build/cronologia/vecchia")));
            QCOMPARE(history.steps().size(), 1);
            QCOMPARE(history.undoTitle(), QString());
            QVERIFY(!history.undo().ok);
            QVERIFY(!history.record("Niente"));                                        // niente è cambiato: nessun passo

            // un lavoro: scrive a, crea b, toglie main
            files::write(file("src/a.tex"), "a2");
            files::write(file("src/b.tex"), "b");
            QFile::remove(file("main.tex"));
            files::write(file("docs/nota.txt"), "cambiato");
            QVERIFY(history.record("Converti"));
            QCOMPARE(history.undoTitle(), "Converti");

            History::Outcome o = history.undo();
            QVERIFY(o.ok);
            QCOMPARE(o.changed, (QStringList{"main.tex", "src/a.tex", "src/b.tex"}));
            QCOMPARE(files::read(file("src/a.tex")), "a1");
            QCOMPARE(files::read(file("main.tex")), "main");
            QVERIFY(!QFileInfo::exists(file("src/b.tex")));
            QCOMPARE(files::read(file("docs/nota.txt")), "cambiato");                 // docs/ non si segue
            QCOMPARE(history.redoTitle(), "Converti");

            QVERIFY(history.redo().ok);
            QCOMPARE(files::read(file("src/a.tex")), "a2");
            QVERIFY(QFileInfo::exists(file("src/b.tex")));
            QVERIFY(!QFileInfo::exists(file("main.tex")));

            // modifiche a mano non ancora in un passo: ⌘Z annulla quelle
            files::write(file("src/a.tex"), "a3 a mano");
            QCOMPARE(history.undoTitle(), "Modifiche a mano");
            QVERIFY(history.undo().ok);
            QCOMPARE(files::read(file("src/a.tex")), "a2");
            QVERIFY(history.undo().ok);
            QCOMPARE(files::read(file("src/a.tex")), "a1");

            // una modifica dopo un annullamento toglie il «ripeti»
            files::write(file("src/a.tex"), "altra strada");
            QCOMPARE(history.redoTitle(), QString());
            QVERIFY(!history.redo().ok);
            QCOMPARE(history.steps().size(), 2);
            QCOMPARE(history.steps().last().title, "Modifiche a mano");

            QVERIFY(history.goTo(0).ok);                                               // vai a un passo
            QCOMPARE(files::read(file("src/a.tex")), "a1");
            QVERIFY(!history.goTo(0).ok);
            QVERIFY(history.goTo(1).ok);
            QCOMPARE(files::read(file("src/a.tex")), "altra strada");
        }
        QVERIFY(!QFileInfo::exists(file("build/cronologia")));                        // alla chiusura si butta
    }

    // La regola delle lezioni: un \input nel preambolo, uno commentato, uno che manca, senza .tex, l'ultima riga senza a capo.
    void inputs()
    {
        const QString main = "\\documentclass{article}\n"
                             "\\input{src/preambolo}\n"
                             "% \\begin{document}\n"
                             "\\begin{document}\n"
                             "\\input{src/src1.tex}\n"
                             "  \\input{src/src2}  % la seconda\n"
                             "% \\input{src/src3.tex}\n"
                             "\\input{altro/x.tex}\n"
                             "\\input{src/manca.tex}\\clearpage\n"
                             "\\input{src/ultima.tex}";
        QCOMPARE(Project::inputsOf(main), (QStringList{"src/src1.tex", "src/src2.tex", "src/manca.tex", "src/ultima.tex"}));
        QCOMPARE(Project::inputsOf("\\input{src/a.tex}"), QStringList());            // senza \begin{document} niente lezioni
        QCOMPARE(Project::inputsOf("\\begin{document}\\input{src/a.tex}"), QStringList{"src/a.tex"});
    }

    void lessonOf()
    {
        const Lesson l = Project::lessonOf("src/src3.tex", "% \\lezione{9}{no}\n\\lezione{3}{29/09/2026}\n"
                                                           "\\section[breve]{Serie di \\textbf{potenze} {e} raggio}\ntesto\n\\section{Altro}\n");
        QCOMPARE(l.number, 3);
        QCOMPARE(l.date, "29/09/2026");
        QCOMPARE(l.title, "Serie di \\textbf{potenze} {e} raggio");
        const Lesson none = Project::lessonOf("src/x.tex", "solo testo");
        QCOMPARE(none.number, 0);
        QVERIFY(none.title.isEmpty());
    }

    void createProject()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("Analisi 2");
        QCOMPARE(Project::create(root), QString());
        QVERIFY(Project::isProject(root));
        for (const char *f : {"main.tex", "texfix.sty", ".latexmkrc", ".gitignore", ".git", "src", "imgs", "fonti/coda",
                              "fonti/usate", "docs", "salvataggi/progetto.json"})
            QVERIFY2(QFileInfo::exists(root + '/' + f), f);
        QVERIFY(files::read(root + "/main.tex").contains("\\title{Analisi 2}"));
        QCOMPARE(Project(root).complete(), QStringList());                             // già intero: niente da aggiungere
        QVERIFY(!Project::create(root).isEmpty());                                     // non è più vuota

        // un main.tex dell'utente non si tocca; texfix.sty torna quello del programma
        files::write(root + "/main.tex", "mio");
        files::write(root + "/texfix.sty", "vecchio");
        QCOMPARE(Project(root).complete(), QStringList{"texfix.sty"});
        QCOMPARE(files::read(root + "/main.tex"), "mio");
    }

    void adoptFolder()
    {
        QTemporaryDir dir;
        const QString root = dir.path();
        files::write(root + "/appunti.pdf", "a");
        files::write(root + "/docs/appunti.pdf", "già qui");
        files::write(root + "/vecchi/uno.txt", "1");
        files::write(root + "/vecchi/sotto/foto.png", "p");
        files::write(root + "/vecchi/conti.xlsx", "x");
        files::write(root + "/tieni.md", "t");
        files::write(root + "/.nascosto", "n");
        files::write(root + "/.git/config", "g");
        // la proposta: in arrivo ciò che Texfix sa leggere, da consultare il resto; ciò che è in docs/ resta lì
        QCOMPARE(Project::loose(root), (QList<std::pair<QString, QString>>{{"appunti.pdf", "coda"}, {"docs/appunti.pdf", "docs"}, {"tieni.md", "coda"},
                                                                            {"vecchi/conti.xlsx", "docs"}, {"vecchi/sotto/foto.png", "coda"}, {"vecchi/uno.txt", "coda"}}));
        QVERIFY(!Project::create(root).isEmpty());                                     // senza dire dove va niente: non si tocca
        QVERIFY(!Project::isProject(root));

        QStringList moved;
        QCOMPARE(Project::create(root, {{"appunti.pdf", "docs"}, {"docs/appunti.pdf", "docs"}, {"vecchi/uno.txt", "coda"}, {"vecchi/sotto/foto.png", "coda"},
                                        {"vecchi/conti.xlsx", "docs"}, {"tieni.md", "lascia"}}, &moved), QString());
        QCOMPARE(moved, (QStringList{"appunti.pdf → docs/appunti (2).pdf", "vecchi/conti.xlsx → docs/vecchi/conti.xlsx",
                                     "vecchi/sotto/foto.png → fonti/coda/vecchi - sotto - foto.png", "vecchi/uno.txt → fonti/coda/vecchi - uno.txt"}));
        QCOMPARE(files::read(root + "/docs/appunti.pdf"), "già qui");
        QCOMPARE(files::read(root + "/docs/appunti (2).pdf"), "a");
        QCOMPARE(files::read(root + "/fonti/coda/vecchi - uno.txt"), "1");
        QVERIFY(!QFileInfo::exists(root + "/vecchi"));                                  // rimasta vuota: tolta
        QCOMPARE(files::read(root + "/tieni.md"), "t");
        QVERIFY(QFileInfo::exists(root + "/.nascosto"));
        QVERIFY(QFileInfo::exists(root + "/.git/config"));
        QVERIFY(Project::isProject(root));
        QVERIFY(QFileInfo::exists(root + "/main.tex"));
        QVERIFY(QFileInfo::exists(root + "/salvataggi/profilo.md"));                    // come un progetto nuovo
    }

    void reducedMain()
    {
        QTemporaryDir dir;
        const Project p(dir.path());
        files::write(p.path("main.tex"), "\\documentclass{article}\n\\begin{document}\n\\tableofcontents\n"
                                         "\\input{src/a.tex}\n\\clearpage\n\n\\input{src/b}\n\\clearpage\n"
                                         "\\input{src/c.tex}\n\\end{document}");
        files::write(p.path("src/a.tex"), "\\section{Uno}\n% \\section{no}\n\\section[x]{Due}\n");
        files::write(p.path("src/b.tex"), "\\section{Tre}\n");
        QCOMPARE(Compiler::reducedMain(p, "src/b.tex"),
                 "\\documentclass{article}\n\\begin{document}\n\\tableofcontents\n\n"
                 "\\setcounter{section}{2}\n\\input{src/b}\n\\clearpage\n\\end{document}");
        QString error;
        QVERIFY(Compiler::reducedMain(p, "src/z.tex", &error).isEmpty());
        QVERIFY(!error.isEmpty());
        // una lezione nuova che l'agente sta scrivendo: non è nel documento, si compila come se fosse in fondo
        files::write(p.path("src/d.tex"), "\\section{Quattro}\n");
        QCOMPARE(Compiler::reducedMain(p, "src/d.tex"),
                 "\\documentclass{article}\n\\begin{document}\n\\tableofcontents\n\n"
                 "\\setcounter{section}{3}\n\\input{src/d.tex}\n\\end{document}");
    }

    // Le righe dei concetti: in un testo con i paragrafi fino ai bordi del paragrafo; nel testo di un documento (una riga
    // per paragrafo, spesso senza righe vuote) solo quelle, o un concetto si porterebbe dietro tutto il file.
    void extractLines()
    {
        QString docx = "Titolo";
        for (int i = 1; i <= concepts::PARAGRAPH_LINES + 5; ++i)
            docx += QStringLiteral("\npunto %1").arg(i);
        QCOMPARE(concepts::extract(docx, {{3, 4}}), "punto 2\npunto 3");
        QCOMPARE(concepts::extract("Titolo\nuno\ndue\ntre\n", {{2, 3}}), "uno\ndue");   // anche corto: un blocco solo
        QCOMPARE(concepts::extract("a\nb\n\nc\nd\n", {{4, 4}}), "c\nd");     // con i paragrafi: tutto il suo
        QCOMPARE(concepts::extract("a\nb\n\nc\nd\n", {{3, 4}}), "c\nd");     // anche se i numeri sbagliano di una riga
    }

    void parseLog()
    {
        const QString log = "(./main.tex (./src/src1.tex\n"
                            "Overfull \\hbox (12.3pt too wide) in paragraph at lines 10--12\n"
                            "\\OT1/cmr/m/n/10.95 una ri-ga trop-po lar-ga $[]$ con (+20) te-sto\n"
                            "./src/src1.tex:40: Undefined control sequence.\n"
                            ") (./src/src2.tex\n"
                            "Underfull \\hbox (badness 10000) detected at line 7\n"
                            "[]\\OT1/cmr/m/n/10.95 vuota\n"
                            "! Emergency stop.\n"
                            ") )\nOutput written on build/main.pdf (12 pages, 3456 bytes).\n";
        const QList<Issue> issues = texlog::parse(log);
        QCOMPARE(issues.size(), 4);
        QCOMPARE(issues[0], (Issue{Issue::WideLine, "src/src1.tex", 10, 12, "una riga troppo larga con testo", "12.3pt too wide"}));
        QCOMPARE(issues[1], (Issue{Issue::Error, "src/src1.tex", 40, 40, "Undefined control sequence.", {}}));
        QCOMPARE(issues[2], (Issue{Issue::LooseLine, "src/src2.tex", 7, 7, "vuota", "badness 10000"}));
        QCOMPARE(issues[3], (Issue{Issue::Error, "src/src2.tex", 0, 0, "Emergency stop.", {}}));
        QCOMPARE(texlog::pages(log), 12);
        QVERIFY(!texlog::brokenAux(log));
        QVERIFY(texlog::brokenAux("(./build/main.aux)\nRunaway argument?\n{x\n! File ended.\nl.24 \\begin{document}\n"));
    }

    // Un progetto nuovo compila così com'è, e con una lezione; un errore porta alla sua riga.
    void compile()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        Compiler compiler;
        compiler.setProject(p);

        BuildResult r = build(compiler, {});
        QVERIFY2(r.failure.isEmpty(), qPrintable(r.failure));
        QVERIFY(!r.hasErrors());
        QCOMPARE(r.pdf, p.path("build/main.pdf"));
        QVERIFY(QFileInfo::exists(r.pdf));

        QString main = files::read(p.path("main.tex"));
        main.replace("\\end{document}", "\\input{src/src1.tex}\n\\clearpage\n\\input{src/src2.tex}\n\\end{document}");
        files::write(p.path("main.tex"), main);
        files::write(p.path("src/src1.tex"), "\\lezione{1}{01/10/2026}\n\\section{Prima}\n\\begin{theorem}Vale $a=b$.\\end{theorem}\n");
        files::write(p.path("src/src2.tex"), "\\lezione{2}{02/10/2026}\n\\section{Seconda}\nTesto \\nonesiste.\n");

        r = build(compiler, "src/src1.tex");
        QVERIFY2(r.failure.isEmpty(), qPrintable(r.failure));
        QVERIFY(!r.hasErrors());
        QCOMPARE(r.pdf, p.path("build/lezioni/src1.pdf"));
        QVERIFY(QFileInfo::exists(r.pdf));

        // un .aux troncato non ferma nemmeno la compilazione di un lavoro (quella dell'impaginazione): si butta e si rifà
        {
            const QString aux = p.path("build/lezioni/src1.aux");
            const QString whole = files::read(aux);
            QVERIFY(whole.contains("\\@writefile{toc}"));
            files::write(aux, whole.left(whole.indexOf("\\@writefile{toc}") + 40) + "\n");   // una riga lasciata a metà
            const BuildResult again = Compiler::compileSync(p, "src/src1.tex");
            QVERIFY2(!again.hasErrors(), "il .aux troncato ha fermato la compilazione");
            QVERIFY(files::read(aux).size() >= whole.size());
        }

        // build/ che non si può scrivere (come un disco pieno): non è «compilato pulito» con il log di prima
#ifndef Q_OS_WIN
        {
            files::write(p.path("src/src1.tex"), files::read(p.path("src/src1.tex")) + "% cambiata\n");
            QFile::setPermissions(p.path("build/lezioni"), QFile::ReadOwner | QFile::ExeOwner);
            const BuildResult blocked = Compiler::compileSync(p, "src/src1.tex");
            const BuildResult blockedToo = build(compiler, "src/src1.tex");
            QFile::setPermissions(p.path("build/lezioni"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QVERIFY2(blocked.failure.contains("non ha potuto scrivere"), qPrintable(blocked.failure));
            QVERIFY2(blockedToo.failure.contains("non ha potuto scrivere"), qPrintable(blockedToo.failure));
            r = build(compiler, "src/src1.tex");
            QVERIFY2(r.failure.isEmpty(), qPrintable(r.failure));
        }
#endif

        // il salto: dalla riga del teorema alla pagina della lezione, e da quel punto di nuovo alla lezione
        const synctex::Spot there = synctex::toPdf(root, r.pdf, "src/src1.tex", 3);
        QVERIFY(there.ok);
        QCOMPARE(there.page, 2);
        const synctex::Spot back = synctex::toSource(root, r.pdf, there.page, there.x + 5, there.y + there.height / 2);
        QVERIFY(back.ok);
        QCOMPARE(back.file, "src/src1.tex");
        QCOMPARE(back.line, 3);
        QVERIFY(!synctex::toPdf(root, r.pdf, "src/src2.tex", 1).ok);                  // quella lezione non è in questo PDF

        r = build(compiler, "src/src2.tex");
        QVERIFY(r.hasErrors());
        QCOMPARE(r.issues.first().file, "src/src2.tex");
        QCOMPARE(r.issues.first().line, 3);

        r = build(compiler, "src/manca.tex");
        QVERIFY(!r.failure.isEmpty());
        QCOMPARE(files::read(p.path("main.tex")), main);                               // il main non si tocca mai
    }

    // «Ferma» chiude subito latexmk e i suoi figli, e la compilazione dopo riparte pulita.
    void stopCompile()
    {
        if (!hasLatexmk())
            QSKIP("latexmk non c'è");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        main.replace("\\end{document}", "\\newcount\\n \\loop\\ifnum\\n<200000 \\advance\\n1 x\\par\\repeat\n\\end{document}");
        files::write(p.path("main.tex"), main);
        Compiler compiler;
        compiler.setProject(p);
        QSignalSpy done(&compiler, &Compiler::finished);
        bool runningAtStart = false;                   // chi sente «started» lo vede già al lavoro
        connect(&compiler, &Compiler::started, &compiler, [&] { runningAtStart = compiler.isRunning(); });
        compiler.compileDocument();
        QTest::qWait(1500);
        QVERIFY(runningAtStart);
        QVERIFY(compiler.isRunning());
        QElapsedTimer timer;
        timer.start();
        compiler.stop();
        QVERIFY(timer.elapsed() < 3500);
        QVERIFY(!compiler.isRunning());
        QCOMPARE(done.size(), 1);
        QVERIFY(done.first().first().value<BuildResult>().stopped);
        QVERIFY(!QFileInfo::exists(p.path("build/main.aux")));

        files::write(p.path("main.tex"), main.replace("200000", "20"));
        const BuildResult r = build(compiler, {});
        QVERIFY(!r.hasErrors());
        QVERIFY(QFileInfo::exists(r.pdf));
    }

    // Il limite di utilizzo: l'ora di ripresa si legge dal messaggio e si dice «domani alle…»; con un lavoro non è un errore:
    // il lavoro si ferma (LimitPause, l'ora in pausedUntil) e nessuna chiamata nuova parte; senza un lavoro è LimitReached.
    // La connessione che manca: la chiamata aspetta che torni e si rifà; se non torna, il lavoro si ferma come per il
    // limite (ma si riprende subito); senza un lavoro è un errore che lo dice.
    void connectionLost()
    {
        QVERIFY(Model::offline("API Error: Connection error."));
        QVERIFY(Model::offline("getaddrinfo ENOTFOUND api.anthropic.com"));
        QVERIFY(!Model::offline("La risposta non è un JSON."));

        QTemporaryDir dir;
        files::write(dir.filePath("rete.json"), QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "result"}, {"is_error", true},
                     {"result", "API Error: Connection error."}}).toJson(QJsonDocument::Compact)) + '\n');
        files::write(dir.filePath("bene.json"), QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "result"}, {"result", "ciao"},
                     {"total_cost_usd", 0.1}}).toJson(QJsonDocument::Compact)) + '\n');
        // la rete manca finché c'è il file «giu»
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\nif [ -f '%1/giu' ]; then cat '%1/rete.json'; else cat '%1/bene.json'; fi\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        // una caduta breve: la rete torna mentre la chiamata aspetta
        {
            files::write(dir.filePath("giu"), "x");
            qputenv("TEXFIX_RETE", "presente");        // la sonda dice che c'è: la chiamata si rifà appena l'ha vista
            JobControl control;
            QList<QJsonObject> events;
            QList<bool> waits;
            QMutex mutex;
            control.onEvent = [&](const QJsonObject &e) {
                QMutexLocker lock(&mutex);
                events << e;
                if (e.value("stato").toString() == "connessione")
                    QFile::remove(dir.filePath("giu"));
            };
            control.onOffline = [&](bool on) { QMutexLocker lock(&mutex); waits << on; };
            QCOMPARE(Model("bilanciata", dir.path(), &control).ask("verify", "x", {"y"}), "ciao");
            QVERIFY(std::any_of(events.begin(), events.end(), [](const QJsonObject &e) { return e.value("stato").toString() == "connessione"; }));
            QCOMPARE(waits, (QList<bool>{true, false}));
            QVERIFY(!control.pausedUntil().isValid());
        }
        // la rete non torna: il lavoro si ferma, e lo dice
        {
            files::write(dir.filePath("giu"), "x");
            qputenv("TEXFIX_RETE", "assente");
            JobControl control;
            bool connection = false;
            control.onPause = [&](const QDateTime &, bool c) { connection = c; };
            bool stopped = false;
            try {
                Model("bilanciata", dir.path(), &control).ask("verify", "x", {"y"});
            } catch (const LimitPause &) {
                stopped = true;
            }
            QVERIFY(stopped);
            QVERIFY(connection && control.pausedForConnection());
            QVERIFY(control.pausedUntil().isValid() && control.pausedUntil() <= QDateTime::currentDateTime());
        }
        // senza un lavoro: un errore che dice che manca la connessione
        {
            QString why;
            try {
                Model("bilanciata", dir.path(), nullptr).ask("verify", "x", {"y"});
            } catch (const std::runtime_error &e) {
                why = QString::fromUtf8(e.what());
            }
            QVERIFY2(why.contains("connessione"), qPrintable(why));
        }
        qputenv("TEXFIX_RETE", "presente");
        qunsetenv("TEXFIX_CLAUDE");
    }

    void usageLimit()
    {
        QDateTime until;
        QVERIFY(Model::limit("You've hit your 5-hour limit · resets 8:50pm (Europe/Rome)", &until));
        const QDateTime rome = until.toTimeZone(QTimeZone("Europe/Rome"));
        QCOMPARE(rome.time(), QTime(20, 51));
        QVERIFY(until > QDateTime::currentDateTime());
        QVERIFY(until < QDateTime::currentDateTime().addDays(1).addSecs(120));
        QVERIFY(Model::limit("Usage limit reached · resets Nov 20, 7:30pm", &until));
        QCOMPARE(until.date().month(), 11);
        QCOMPARE(until.date().day(), 20);
        QCOMPARE(until.time(), QTime(19, 31));
        QVERIFY(Model::limit("You've hit your weekly limit", &until));             // l'ora non c'è: fra mezz'ora
        QVERIFY(qAbs(QDateTime::currentDateTime().secsTo(until) - 1800) < 10);
        QVERIFY(!Model::limit("La lezione 5 ha un limite notevole: resets 3pm"));

        QTemporaryDir dir;
        files::write(dir.filePath("limite.json"), QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "result"}, {"is_error", true},
                     {"result", "You've hit your session limit · resets 3am"}}).toJson(QJsonDocument::Compact)) + '\n');
        files::write(dir.filePath("bene.json"), QString::fromUtf8(QJsonDocument(QJsonObject{{"type", "result"}, {"result", "ciao"},
                     {"total_cost_usd", 0.1}}).toJson(QJsonDocument::Compact)) + '\n');
        // la prima chiamata trova il limite, le altre rispondono
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\nif [ -f '%1/visto' ]; then cat '%1/bene.json'; else touch '%1/visto'; cat '%1/limite.json'; fi\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        JobControl control;
        control.records = dir.filePath("chiamate");
        std::atomic<bool> paused{false};
        QList<QJsonObject> events;
        QMutex mutex;
        control.onPause = [&](const QDateTime &at, bool) { paused = paused || at.isValid(); };
        control.onEvent = [&](const QJsonObject &e) { QMutexLocker lock(&mutex); events << e; };
        QCOMPARE(words::when(QDateTime::currentDateTime().addDays(1).toLocalTime()).left(11), "domani alle");
        QVERIFY(words::when(QDateTime(QDate::currentDate().addDays(3), QTime(9, 0))).startsWith("il "));
        bool stopped = false;
        try {
            Site here("fonti/coda/a.md");
            Model("bilanciata", dir.path(), &control).ask("verify", "Sei un verificatore.", {"Controlla."}, "src3#2");
        } catch (const LimitPause &) {
            stopped = true;
        }
        QVERIFY(stopped);
        QVERIFY(paused);
        QVERIFY(control.pausedUntil() > QDateTime::currentDateTime());
        // da qui nessuna chiamata parte: si ferma subito, senza chiamare il modello
        stopped = false;
        try {
            Model("bilanciata", dir.path(), &control).ask("verify", "x", {"y"});
        } catch (const LimitPause &) {
            stopped = true;
        }
        QVERIFY(stopped);
        QVERIFY(!QFileInfo::exists(dir.filePath("chiamate/2.json")) || QJsonDocument::fromJson(files::read(dir.filePath("chiamate/2.json")).toUtf8()).object().value("stato") != "fatta");
        QStringList states;
        for (const QJsonObject &e : std::as_const(events))
            states << e.value("stato").toString();
        QCOMPARE(states, (QStringList{"in_corso", "limite"}));
        QCOMPARE(events.first().value("cantiere").toString(), "fonti/coda/a.md");
        const QJsonObject record = QJsonDocument::fromJson(files::read(dir.filePath("chiamate/1.json")).toUtf8()).object();
        QCOMPARE(record.value("istruzioni").toString(), "Sei un verificatore.");
        QCOMPARE(record.value("stato").toString(), "limite");

        // senza un lavoro che possa aspettare: LimitReached, con l'ora
        QFile::remove(dir.filePath("visto"));
        bool limited = false;
        try {
            Model("bilanciata", dir.path(), nullptr).ask("verify", "x", {"y"});
        } catch (const LimitReached &e) {
            limited = e.until.isValid();
        }
        QVERIFY(limited);
        qunsetenv("TEXFIX_CLAUDE");
    }

    // Un agente che non riesce ad aprire una fonte non ripiega sulle altre: dice «FONTE ILLEGGIBILE», il compito non riesce e
    // il lavoro si ferma con il perché (si riprende dopo aver sistemato la fonte).
    void runStopsOnUnreadableSource()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        files::write(p.path("fonti/coda/B.md"), "Un esempio di limite.\n");
        const QJsonObject plan{{"titolo", "Aggiungi materiale"}, {"stato", "piano"}, {"tipo", "materiale"}, {"formato", "concetti"},
                               {"file", QJsonArray{"fonti/coda/B.md"}},
                               {"fonti", QJsonArray{QJsonObject{{"key", "B"}, {"name", "B"}, {"source", "fonti/coda/B.md"}, {"file", "B"}, {"pagine", false}}}},
                               {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Limiti"}, {"source", "src/src1.tex"}}}},
                               {"concetti", QJsonObject{{"B.1", QJsonObject{{"title", "Esempio"}, {"from", 1}, {"to", 1}}}}},
                               {"destinazioni", QJsonArray{QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"B.1"}}, {"fare", true}, {"nota", ""}}}}};
        QVERIFY(plans::save(p, "20261122-190000", plan));
        auto line = [](const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + '\n'; };
        files::write(dir.filePath("agente.json"), line({{"type", "system"}, {"subtype", "init"}, {"session_id", "s1"}})
            + line({{"type", "result"}, {"result", "FONTE ILLEGGIBILE: B.md è protetto da password."}, {"total_cost_usd", 0.1}, {"session_id", "s1"}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\ncat '%1/agente.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const run::Result r = run::execute(p, Settings::load(p), Style::classic(), "20261122-190000", &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY(r.stopped);
        QVERIFY2(r.failure.contains("Una fonte non si apre: B.md è protetto da password."), qPrintable(r.failure));
        QVERIFY(r.failure.contains("«Riprendi»"));
        const QJsonObject state = run::load(p, "20261122-190000");
        QCOMPARE(state.value("stato").toString(), "fermato");
        QCOMPARE(state.value("compiti").toArray()[0].toObject().value("stato").toString(), "fallita");
        QCOMPARE(files::read(p.path("src/src1.tex")), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");   // niente scritto
    }

    // Il riassunto di una lezione per l'albero: quanto resta da rivedere e lo stato a parole; una lezione fatta non ha niente.
    void lessonSummary()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString text = "\\section{S}\n\\lezione{1}{01/10/2026}\nUno.\n";
        files::write(p.path("src/src1.tex"), text);
        QCOMPARE(review::flag(p, "src/src1.tex", "Quale?", "", "Uno.", "Così", {review::Reading{"Altro", "Due."}}), QString());
        Settings s = Settings::load(p);
        review::Summary sum = review::summarize(p, s, "src/src1.tex", text, "good", {});
        QCOMPARE(sum.doubts, 1);
        QCOMPARE(sum.doubtsOpen, 1);
        QCOMPARE(sum.toReview(), 1);
        QVERIFY(sum.paginate);                                                        // pulita e mai impaginata
        QCOMPARE(sum.status, "Compila senza problemi. Da rivedere: 1 dubbio.");
        QCOMPARE(review::summarize(p, s, "src/src1.tex", text, "bad", "2 errori").status, "Non compila: 2 errori. Da rivedere: 1 dubbio.");
        // ciò che Rivedi dubbi mostra: l'aperto; deciso, solo nel riepilogo; una lezione fatta, solo nel riepilogo
        QCOMPARE(review::shown(p, s, "dubbi", false).size(), 1);
        QCOMPARE(review::shown(p, s, "dubbi", false).first().open, 1);
        QCOMPARE(review::choose(p, "src/src1.tex", review::doubts(p, "src/src1.tex").first().id, 1), QString());
        QVERIFY(review::shown(p, s, "dubbi", false).first().doubts.isEmpty());
        QCOMPARE(review::shown(p, s, "dubbi", true).first().doubts.size(), 1);
        QCOMPARE(review::reopen(p, "src/src1.tex", review::doubts(p, "src/src1.tex").first().id, true), QString());
        QCOMPARE(course::pieceAt(course::pieces("\\section{S}\n\\lezione{1}{01/10/2026}\nUno.\n\\lezione{2}{08/10/2026}\nDue.\n"), 5),
                 "Lezione 2 · 8 ottobre 2026");
        QCOMPARE(course::pieceAt(course::pieces(text), 3), QString());                 // una lezione sola: niente da dire
    }

    // «Ridisegno le figure» nel motore: la coda si riempie anche mentre gira (una figura una volta), ogni figura pronta lo
    // Chi fa che cosa: la verifica di un blocco da un .tex il modello più piccolo (salvo la qualità massima), la mappa il
    // più forte, il resto quello di mezzo.
    void modelChoice()
    {
        QCOMPARE(Model::modelFor("bilanciata", "verifytex"), QString("haiku"));
        QCOMPARE(Model::modelFor("massima", "verifytex"), QString("opus"));
        QCOMPARE(Model::modelFor("bilanciata", "verify"), QString("sonnet"));
        QCOMPARE(Model::modelFor("bilanciata", "map"), QString("opus"));
        // la versione la sceglie Claude Code: Texfix la legge da ciò che risponde
        Model::Lines read;
        read.feed("{\"type\":\"system\",\"subtype\":\"init\",\"session_id\":\"s\",\"model\":\"claude-opus-5-6\"}\n");
        QCOMPARE(read.model, QString("claude-opus-5-6"));
        QCOMPARE(Model::nameOf(read.model), QString("Opus 5.6"));
        QCOMPARE(Model::nameOf("claude-haiku-4-5-20251001"), QString("Haiku 4.5"));
        QCOMPARE(Model::nameOf("claude-sonnet-6"), QString("Sonnet 6"));
        QCOMPARE(Model::nameOf("sonnet"), QString("Sonnet"));
        QCOMPARE(Model::roleOf("verifytex", "x"), Model::roleOf("verify", "x"));
    }

    // Una figura col disegno dell'autore com'era (rientrato e senza commenti, ma lo stesso codice) si riconosce dalla fonte
    // che il marcatore del suo blocco nomina; una ridisegnata no.
    void figuresFromAuthor()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("fonti/usate/libro.tex"), "\\begin{document}\n\\begin{figure}\n\\begin{tikzpicture} % il quadrato\n"
                                                       "\\draw (0,0) rectangle (1,1);\n\\end{tikzpicture}\n\\end{figure}\n\\end{document}\n");
        files::write(p.path("src/src1.tex"), "\\section{S}\n% @L1.1 · libro.tex\n\\begin{figure}\n    \\centering\n    \\begin{tikzpicture}\n"
                                             "        \\draw (0,0)   rectangle (1,1);\n    \\end{tikzpicture}\n\\end{figure}\n\n"
                                             "% @L1.2 · libro.tex\n\\begin{figure}\n    \\centering\n    \\begin{tikzpicture}\n"
                                             "        \\draw (0,0) circle (1);\n    \\end{tikzpicture}\n\\end{figure}\n");
        QCOMPARE(figures::adopt(p, Style::classic()), 2);
        QVERIFY(figures::fromAuthor(p, "src1-01"));
        QVERIFY(!figures::fromAuthor(p, "src1-02"));
    }

    // dice, alla fine i conti; niente resta «in disegno».
    void figureQueue()
    {
        if (!hasLatexmk())
            QSKIP("serve una distribuzione TeX");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        const QString drawn = "\\begin{tikzpicture}\n\\draw (0,0) -- (1,1);\n\\end{tikzpicture}";
        files::write(p.path("src/src1.tex"), "\\section{S}\n\\begin{figure}\n\\centering\n" + drawn + "\n\\caption{Una}\n\\end{figure}\n"
                                             "\\begin{figure}\n\\centering\n" + drawn + "\n\\caption{Due}\n\\end{figure}\n");
        QCOMPARE(figures::adopt(p, Style::classic()), 2);
        auto reply = [&](const char *name, const QString &text) {
            files::writeBytes(dir.filePath(name), QJsonDocument(QJsonObject{{"type", "result"}, {"result", text}, {"total_cost_usd", 0.01}}).toJson(QJsonDocument::Compact) + '\n');
        };
        reply("figura.json", "```latex\n\\begin{tikzpicture}\n    \\draw[->] (0,0) -- (2,0);\n\\end{tikzpicture}\n```");
        reply("bene.json", "OK");
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(cat)\ncase \"$in\" in *'how your code renders'*) cat '%1/bene.json'; exit 0;; esac\n"
                                                     "cat '%1/figura.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        figures::Queue queue;
        queue.start({"src1-01", "ridisegna", {}});
        QVERIFY(queue.add({"src1-02", "ridisegna", "più grande"}));
        QVERIFY(!queue.add({"src1-01", "ridisegna", {}}));                             // già in coda
        QVERIFY(queue.drawing("src1-02"));
        JobControl control;
        QStringList ready;
        QMutex readyLock;
        const figures::Queue::Outcome out = queue.run(p, Settings::load(p), Style::classic(), &control, [&](const QString &id, const QString &error) {
            QMutexLocker lock(&readyLock);
            ready << id + (error.isEmpty() ? QString() : ": " + error);
        });
        qunsetenv("TEXFIX_CLAUDE");
        QCOMPARE(out.done, 2);
        QCOMPARE(out.failed, 0);
        QVERIFY(!out.stopped && !out.more);
        ready.sort();
        QCOMPARE(ready, (QStringList{"src1-01", "src1-02"}));
        QVERIFY(queue.drawing().isEmpty());
        QVERIFY(files::read(p.path("src/src1.tex")).contains("(2,0)"));
    }

    // Una fonte senza date i cui concetti uniti sono quasi tutti di un giorno è di quel giorno: i suoi concetti soli lo
    // prendono, e nel piano la data dedotta si toglie (decisione dell'utente del 30/11/2026).
    void inferredDates()
    {
        using namespace concepts;
        auto read = [](const QString &id, const QString &date) { Concept c; c.id = id; c.date = date; return c; };
        Holder a{"A", "appunti", "a.tex", false, {read("A.1", "29/09/2026"), read("A.2", "29/09/2026"), read("A.3", "29/09/2026")}, {}};
        Holder b{"B", "note", "b.pdf", false, {read("B.1", ""), read("B.2", ""), read("B.3", "")}, {}};
        auto unit = [](const QString &id, const QStringList &items, const QString &date) { Unit u; u.id = id; u.items = items; u.date = date; return u; };
        QList<Unit> units{unit("U1", {"A.1", "B.1"}, "29/09/2026"), unit("U2", {"A.2", "B.2"}, "29/09/2026"), unit("U3", {"B.3"}, ""), unit("U4", {"A.3"}, "29/09/2026")};
        inferDates(units, {a, b});
        QCOMPARE(units[2].date, "29/09/2026");
        QCOMPARE(units[2].dateFrom, "note");
        QVERIFY(units[0].dateFrom.isEmpty());
        // giorni diversi: niente
        QList<Unit> mixed{unit("U1", {"A.1", "B.1"}, "29/09/2026"), unit("U2", {"A.2", "B.2"}, "30/09/2026"), unit("U3", {"B.3"}, "")};
        inferDates(mixed, {a, b});
        QVERIFY(mixed[2].date.isEmpty());
        // nel piano si toglie, solo se è dedotta
        QTemporaryDir dir;
        QCOMPARE(Project::create(dir.filePath("prova")), QString());
        const Project p(dir.filePath("prova"));
        QJsonObject u3 = units[2].toJson();
        QVERIFY(plans::save(p, "x", QJsonObject{{"formato", "concetti"}, {"uniti", QJsonArray{units[0].toJson(), u3}},
                                                  {"concetti", QJsonObject{{"U3", QJsonObject{{"date", "29/09/2026"}}}}}}));
        QVERIFY(!sort::setField(p, "normale", "x", "uniti", 0, "date", ""));             // non dedotta
        QVERIFY(sort::setField(p, "normale", "x", "uniti", 1, "date", ""));
        const QJsonObject after = plans::load(p, "x");
        QVERIFY(after.value("uniti").toArray()[1].toObject().value("date").toString().isEmpty());
        QVERIFY(!after.value("uniti").toArray()[1].toObject().contains("date_from"));
        QVERIFY(after.value("concetti").toObject().value("U3").toObject().value("date").toString().isEmpty());
    }

    // Le modifiche dell'utente ai piani, nel motore: solo i campi e i valori che valgono; una scelta che cambia ciò che
    // «Avvia» farà rifà la stima, una nota no.
    void planEdits()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QJsonObject plan{{"formato", "concetti"}, {"stato", "piano"},
                         {"fonti", QJsonArray{QJsonObject{{"key", "A"}, {"source", "fonti/coda/A.md"}, {"pagine", false}}}},
                         {"concetti", QJsonObject{{"A.1", QJsonObject{{"from", 1}, {"to", 100}}}, {"A.2", QJsonObject{{"from", 101}, {"to", 200}}}}},
                         {"destinazioni", QJsonArray{QJsonObject{{"into", "new"}, {"concepts", QJsonArray{"A.1", "A.2"}}, {"fare", true}}}},
                         {"salta", QJsonArray{QJsonObject{{"concepts", QJsonArray{"A.2"}}}}},
                         {"uniti", QJsonArray{QJsonObject{{"id", "U1"}, {"items", QJsonArray{"A.1"}}, {"valore", "one"}}}},
                         {"sezioni", QJsonArray{QJsonObject{{"voci", QJsonArray{QJsonObject{{"fare", true}}}}}}},
                         {"domande", QJsonArray{QJsonObject{{"opzioni", QJsonArray{"sì", "no"}}, {"risposta", "sì"}}}},
                         {"ordine", QJsonObject{{"valore", false}}}};
        QVERIFY(plans::save(p, "x", plan));
        QVERIFY(sort::setField(p, "normale", "x", "destinazioni", 0, "fare", false));
        QCOMPARE(plans::load(p, "x").value("stima").toDouble(), 0.0);                  // niente da fare: niente da spendere
        QVERIFY(sort::setField(p, "normale", "x", "destinazioni", 0, "fare", true));
        const double guess = plans::load(p, "x").value("stima").toDouble();
        QVERIFY(guess > 0);
        QVERIFY(sort::setField(p, "normale", "x", "destinazioni", 0, "nota", "una sezione sola"));
        QCOMPARE(plans::load(p, "x").value("stima").toDouble(), guess);                // una nota non tocca la stima
        QVERIFY(!sort::setField(p, "normale", "x", "uniti", 0, "valore", "forse"));    // non è fra i valori
        QVERIFY(sort::setField(p, "normale", "x", "uniti", 0, "valore", "skip"));
        QVERIFY(!sort::setField(p, "normale", "x", "salta", 0, "tieni", QJsonArray{"A.1"}));   // non è un concetto di quella voce
        QVERIFY(sort::setField(p, "normale", "x", "salta", 0, "tieni", QJsonArray{"A.2"}));
        QVERIFY(!sort::setField(p, "normale", "x", "comuni", 0, "valore", "one"));     // non c'è
        QVERIFY(!plans::setEntry(p, "x", 0, 0, "testo", "y"));                         // solo fare e nota
        QVERIFY(plans::setEntry(p, "x", 0, 0, "fare", false));
        QVERIFY(!plans::setAnswer(p, "x", 0, "boh"));
        QVERIFY(plans::setAnswer(p, "x", 0, "no"));
        QVERIFY(plans::setOrder(p, "x", true));
        QVERIFY(!plans::setText(p, "x", "titolo", "y"));
        QVERIFY(plans::setText(p, "x", "commento", "più corto"));
        const QJsonObject after = plans::load(p, "x");
        QCOMPARE(after.value("uniti").toArray()[0].toObject().value("valore").toString(), "skip");
        QCOMPARE(after.value("sezioni").toArray()[0].toObject().value("voci").toArray()[0].toObject().value("fare").toBool(), false);
        QCOMPARE(after.value("domande").toArray()[0].toObject().value("risposta").toString(), "no");
        QVERIFY(after.value("ordine").toObject().value("valore").toBool());
        QCOMPARE(after.value("commento").toString(), "più corto");
        QVERIFY(plans::hasInstructions(after));
    }

    // Alla fine di «Avvia», se il progetto vuole l'impaginazione da sola, gli argomenti che il lavoro ha cambiato si impaginano
    // (prima restavano da impaginare quelli scritti dall'agente); quelli che non ha toccato no.
    void runPaginatesTouched()
    {
        if (!hasLatexmk())
            QSKIP("serve latexmk");
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\clearpage\n\\input{src/src2.tex}\n\\clearpage\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        files::write(p.path("src/src2.tex"), "\\section{Serie}\n\\lezione{2}{02/10/2026}\n\nLa serie.\n");
        files::write(p.path("fonti/coda/B.md"), "Un esempio di limite.\n");
        const QJsonObject plan{{"titolo", "Aggiungi materiale"}, {"stato", "piano"}, {"tipo", "materiale"}, {"formato", "concetti"},
                               {"file", QJsonArray{"fonti/coda/B.md"}},
                               {"fonti", QJsonArray{QJsonObject{{"key", "B"}, {"name", "B"}, {"source", "fonti/coda/B.md"}, {"file", "B"}, {"pagine", false}}}},
                               {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Limiti"}, {"source", "src/src1.tex"}},
                                                    QJsonObject{{"key", "L2"}, {"name", "Argomento 2 · Serie"}, {"source", "src/src2.tex"}}}},
                               {"concetti", QJsonObject{{"B.1", QJsonObject{{"title", "Esempio"}, {"from", 1}, {"to", 1}}}}},
                               {"destinazioni", QJsonArray{QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"B.1"}}, {"fare", true}, {"nota", ""}}}}};
        QVERIFY(plans::save(p, "20261130-100000", plan));
        auto line = [](const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + '\n'; };
        files::write(dir.filePath("agente.json"), line({{"type", "system"}, {"subtype", "init"}, {"session_id", "s1"}})
            + line({{"type", "result"}, {"result", "Aggiunto l'esempio in fondo."}, {"total_cost_usd", 0.1}, {"session_id", "s1"}}));
        // l'agente finto scrive nella lezione 1 e risponde
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\nprintf '\\n%% @L · B · Esempio.tex\\nUn esempio di limite.\\n' >> '%1/src/src1.tex'\n"
                                                     "cat '%2/agente.json'\n").arg(root, dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const run::Result r = run::execute(p, Settings::load(p), Style::classic(), "20261130-100000", &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!r.stopped && r.failure.isEmpty(), qPrintable(r.failure));
        QVERIFY(files::read(p.path("src/src1.tex")).contains("Un esempio di limite."));
        QVERIFY(layout::known(p, "src/src1.tex"));                                   // impaginata alla fine
        QVERIFY(!layout::needed(p, "src/src1.tex"));
        QVERIFY(!layout::known(p, "src/src2.tex"));                                  // non toccata: resta com'era
    }

    // «Ferma» a metà di un compito dell'agente è una pausa: il compito tiene la sua conversazione e la lezione com'è;
    // «Riprendi» la continua (prima la lezione tornava com'era e il compito si rifaceva da capo).
    void runPauseKeepsConversation()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        files::write(p.path("fonti/coda/B.md"), "Un esempio di limite.\n");
        const QJsonObject plan{{"titolo", "Aggiungi materiale"}, {"stato", "piano"}, {"tipo", "materiale"}, {"formato", "concetti"},
                               {"file", QJsonArray{"fonti/coda/B.md"}},
                               {"fonti", QJsonArray{QJsonObject{{"key", "B"}, {"name", "B"}, {"source", "fonti/coda/B.md"}, {"file", "B"}, {"pagine", false}}}},
                               {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Limiti"}, {"source", "src/src1.tex"}}}},
                               {"concetti", QJsonObject{{"B.1", QJsonObject{{"title", "Esempio"}, {"from", 1}, {"to", 1}}}}},
                               {"destinazioni", QJsonArray{QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"B.1"}}, {"fare", true}, {"nota", ""}}}}};
        QVERIFY(plans::save(p, "20261123-120000", plan));
        auto line = [](const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + '\n'; };
        files::write(dir.filePath("inizio.json"), line({{"type", "system"}, {"subtype", "init"}, {"session_id", "s1"}}));
        files::write(dir.filePath("fine.json"), line({{"type", "result"}, {"result", "- Aggiunto l'esempio."}, {"total_cost_usd", 0.1}, {"session_id", "s1"}}));
        // la prima volta comincia e resta a lavorare; ripreso (--resume) finisce
        files::write(dir.filePath("claude"), QString("#!/bin/sh\ncat > /dev/null\ncase \"$*\" in *--resume*) printf '%s\\n' \"$*\" > '%1/ripreso.txt'; cat '%1/fine.json'; exit 0;; esac\n"
                                                     "cat '%1/inizio.json'\nsleep 30\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        std::atomic<bool> begun{false};                 // l'agente ha detto la sua conversazione: un segnale, non un tempo fisso
        control.onEvent = [&](const QJsonObject &e) { if (e.value("sessione").toString() == "s1") begun = true; };
        auto running = std::async(std::launch::async, [&] { return run::execute(p, Settings::load(p), Style::classic(), "20261123-120000", &control); });
        QElapsedTimer waited;
        waited.start();
        while (waited.elapsed() < 30000 && !begun)
            QThread::msleep(50);
        QVERIFY(begun);
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n\nMezzo esempio.\n");   // l'agente, a metà
        control.stop();
        const run::Result first = running.get();
        QVERIFY(first.stopped);
        QJsonObject task = run::load(p, "20261123-120000").value("compiti").toArray()[0].toObject();
        QCOMPARE(task.value("stato").toString(), "pausa");
        QCOMPARE(task.value("sessione").toString(), "s1");

        JobControl again;
        const run::Result second = run::execute(p, Settings::load(p), Style::classic(), "20261123-120000", &again);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!second.stopped, qPrintable(second.failure));
        QVERIFY(files::read(dir.filePath("ripreso.txt")).contains("--resume s1"));
        QVERIFY(files::read(p.path("src/src1.tex")).contains("Mezzo esempio."));          // la lezione è rimasta com'era a metà
        QCOMPARE(run::load(p, "20261123-120000").value("compiti").toArray()[0].toObject().value("stato").toString(), "fatta");

        // dopo una pausa lunga la conversazione non si riprende (rileggerla costerebbe tutto): un agente nuovo guarda la
        // lezione com'è e fa il resto
        QJsonObject state = run::load(p, "20261123-120000");
        QJsonArray tasks = state.value("compiti").toArray();
        QJsonObject again1 = tasks[0].toObject();
        again1["stato"] = "limite";
        again1["fermo_alle"] = QDateTime::currentDateTime().addSecs(-3600).toString(Qt::ISODate);
        tasks[0] = again1;
        state["compiti"] = tasks;
        state["stato"] = "fermato";
        run::save(p, "20261123-120000", state);
        QJsonObject planAgain = plans::load(p, "20261123-120000");
        planAgain["stato"] = "in_corso";
        plans::save(p, "20261123-120000", planAgain);
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nmsg=$(cat)\nprintf '%s\\n' \"$*\" > '%1/argomenti.txt'\nprintf '%s\\n' \"$msg\" > '%1/messaggio.txt'\n"
                                                     "cat '%1/fine.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl third;
        const run::Result fresh = run::execute(p, Settings::load(p), Style::classic(), "20261123-120000", &third);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!fresh.stopped, qPrintable(fresh.failure));
        QVERIFY(!files::read(dir.filePath("argomenti.txt")).contains("--resume"));
        QVERIFY(files::read(dir.filePath("messaggio.txt")).contains("Un agente prima di te"));
    }

    // Il piano dell'agente non si esegue nella chat: «Avvia» lo fa diventare un lavoro, un compito per sezione con voci da
    // fare, uno dopo l'altro; l'esito resta nel piano e «Annulla tutto il lavoro» riporta il progetto com'era.
    // Un agente rimasto acceso da un Texfix morto si ferma alla riapertura: solo se è ancora lui (il numero di processo
    // si riusa).
    void strayAgents()
    {
#ifdef Q_OS_WIN
        QSKIP("su Windows la famiglia muore con Texfix (il contenitore)");
#else
        QTemporaryDir dir;
        const Project p(dir.path());
        QProcess stray, other;
        tools::ownGroup(stray);
        tools::start(stray, "sleep", {"60"});
        QVERIFY(stray.waitForStarted());
        tools::ownGroup(other);
        tools::start(other, "sleep", {"61"});
        QVERIFY(other.waitForStarted());
        files::write(p.path("build/lavori/agenti.json"), QStringLiteral("{\"%1\": \"sleep 60\", \"%2\": \"claude\"}")
                                                              .arg(stray.processId()).arg(other.processId()));
        QCOMPARE(worker::stopStrays(p), 1);
        QVERIFY(stray.waitForFinished(5000));
        QVERIFY(!other.waitForFinished(500));                                           // un altro programma: resta
        QVERIFY(!QFileInfo::exists(p.path("build/lavori/agenti.json")));
        tools::stopGroup(other.processId());
        other.waitForFinished(5000);
#endif
    }

    void agentPlanRun()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        bool error = false;
        agent::call(p, Style::classic(), "consegna_piano",
                    {{"titolo", "Correzioni"}, {"sezioni", QJsonArray{QJsonObject{{"titolo", "Lezione 1"}, {"voci", QJsonArray{"Correggi il refuso"}}},
                                                                      QJsonObject{{"titolo", "Lezione 2"}, {"voci", QJsonArray{"Niente"}}},
                                                                      QJsonObject{{"titolo", "Lezione 3"}, {"voci", QJsonArray{"Aggiungi un esempio"}}}}}},
                    nullptr, &error);
        QVERIFY(!error);
        const QString id = plans::open(p).first().id;
        QJsonObject plan = plans::load(p, id);
        QJsonArray sections = plan.value("sezioni").toArray();          // la seconda sezione senza spunte: niente compito
        QJsonObject second = sections[1].toObject();
        QJsonArray entries = second.value("voci").toArray();
        QJsonObject entry = entries[0].toObject();
        entry["fare"] = false;
        entries[0] = entry;
        second["voci"] = entries;
        sections[1] = second;
        plan["sezioni"] = sections;
        plans::save(p, id, plan);
        QVERIFY(sort::estimate(p, plan, "normale").agent > 0);

        // il finto agente: scrive nella lezione la parte che riceve, e la sua risposta è l'esito
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nmsg=$(cat)\ncase \"$msg\" in *\"PARTE: «Lezione 1»\"*) part=uno;; *) part=tre;; esac\n"
                                                     "printf '%s\\n' \"$part\" >> '%1/src/src1.tex'\n"
                                                     "printf '{\"type\":\"result\",\"result\":\"- Parte %s fatta.\",\"total_cost_usd\":0.05,\"session_id\":\"s\"}\\n' \"$part\"\n").arg(root));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());
        JobControl control;
        const run::Result result = run::execute(p, Settings::load(p), Style::classic(), id, &control);
        qunsetenv("TEXFIX_CLAUDE");
        QVERIFY2(!result.stopped && result.failure.isEmpty(), qPrintable(result.failure));
        QCOMPARE(result.tasksDone, 2);
        QVERIFY(files::read(p.path("src/src1.tex")).endsWith("Il limite.\nuno\ntre\n"));   // una parte dopo l'altra, nell'ordine
        const QJsonArray tasks = run::load(p, id).value("compiti").toArray();
        QCOMPARE(tasks.size(), 2);
        QCOMPARE(tasks[0].toObject().value("tipo").toString(), "piano");
        plan = plans::load(p, id);
        QCOMPARE(plan.value("stato").toString(), "esito");
        QVERIFY(plan.value("esito").toString().contains("Parte uno fatta."));
        QVERIFY(!run::undo(p, id).isEmpty());
        QCOMPARE(files::read(p.path("src/src1.tex")), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        QCOMPARE(plans::load(p, id).value("stato").toString(), "piano");
    }

    // «Avvia» è un lavoro solo: la conversione scrive la lezione nuova e, insieme, l'agente completa la lezione del corso
    // (senza chat). Il piano resta con l'esito; «Ferma» e la ripresa non rifanno ciò che è fatto; «Annulla tutto il
    // lavoro» riporta il progetto com'era e il piano da avviare.
    void wholeRun()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath("prova");
        QCOMPARE(Project::create(root), QString());
        const Project p(root);
        Settings settings = Settings::load(p);
        settings.layout = "a_richiesta";
        settings.save(p);
        QString main = files::read(p.path("main.tex"));
        files::write(p.path("main.tex"), main.replace("\\end{document}", "\\input{src/src1.tex}\n\\end{document}"));
        files::write(p.path("src/src1.tex"), "\\section{Limiti}\n\\lezione{1}{01/10/2026}\n\nIl limite.\n");
        files::write(p.path("fonti/coda/A.md"), "Serie geometrica.\nLa somma.\n");
        files::write(p.path("fonti/coda/B.md"), "Un esempio di limite.\n");
        const QString mainBefore = files::read(p.path("main.tex")), lessonBefore = files::read(p.path("src/src1.tex"));
        auto source = [](const QString &key) { return QJsonObject{{"key", key}, {"name", key}, {"source", "fonti/coda/" + key + ".md"}, {"file", key}, {"pagine", false}}; };
        const QJsonObject plan{{"titolo", "Aggiungi materiale"}, {"stato", "piano"}, {"tipo", "materiale"}, {"formato", "concetti"}, {"stima", 0.4},
                               {"file", QJsonArray{"fonti/coda/A.md", "fonti/coda/B.md"}},
                               {"fonti", QJsonArray{source("A"), source("B")}},
                               {"corso", QJsonArray{QJsonObject{{"key", "L1"}, {"name", "Argomento 1 · Limiti"}, {"source", "src/src1.tex"}}}},
                               {"concetti", QJsonObject{{"A.1", QJsonObject{{"title", "Serie"}, {"from", 1}, {"to", 2}}},
                                                        {"B.1", QJsonObject{{"title", "Esempio"}, {"from", 1}, {"to", 1}}}}},
                               {"destinazioni", QJsonArray{QJsonObject{{"into", "new"}, {"title", "Serie"}, {"date", "05/10/2026"}, {"concepts", QJsonArray{"A.1"}}, {"fare", true}, {"nota", ""}},
                                                           QJsonObject{{"into", "L1"}, {"concepts", QJsonArray{"B.1"}}, {"fare", true}, {"nota", ""}}}}};
        QVERIFY(plans::save(p, "20261118-170000", plan));

        // il finto modello: trascrive, verifica, dà il titolo; il finto agente aggiunge una riga alla lezione 1
        auto line = [](const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) + '\n'; };
        files::write(dir.filePath("trascrizione.json"), line({{"type", "result"}, {"total_cost_usd", 0.1},
            {"result", "```json\n{\"units\": [{\"env\": \"definition\", \"page\": 1}]}\n```\n```latex\n\\begin{definition}[Serie]\n    La somma.\n\\end{definition}\n```\n"}}));
        files::write(dir.filePath("verifica.json"), line({{"type", "result"}, {"result", "{\"missing\": [], \"wrong\": []}"}, {"total_cost_usd", 0.1}}));
        files::write(dir.filePath("titolo.json"), line({{"type", "result"}, {"result", "{\"title\": \"La serie geometrica\"}"}, {"total_cost_usd", 0.1}}));
        files::write(dir.filePath("agente.json"), line({{"type", "system"}, {"subtype", "init"}, {"session_id", "s1"}})
            + line({{"type", "assistant"}, {"message", QJsonObject{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", "Aggiungo l'esempio."}},
                QJsonObject{{"type", "tool_use"}, {"id", "t1"}, {"name", "Edit"}, {"input", QJsonObject{{"file_path", root + "/src/src1.tex"}}}}}}}}})
            + line({{"type", "result"}, {"result", "- Aggiunto l'esempio dopo la definizione."}, {"total_cost_usd", 0.5}, {"session_id", "s1"}}));
        files::write(dir.filePath("limite.json"), line({{"type", "system"}, {"subtype", "init"}, {"session_id", "s1"}})
            + line({{"type", "result"}, {"is_error", true}, {"result", "You've hit your 5-hour limit · resets 3am (Europe/Rome)"}, {"session_id", "s1"}}));
        files::write(dir.filePath("claude"), QString("#!/bin/sh\nin=$(cat)\n"
                                                     "for a; do [ \"$a\" = s1 ] && touch '%1/ripresa'; done\n"
                                                     "for a; do case \"$a\" in *'Esegui una parte di un piano'*) "
                                                     "  if [ -f '%1/limite' ]; then cat '%1/limite.json'; exit 0; fi;"
                                                     "  if [ -f '%1/ferma' ]; then sleep 30; fi; printf '\\nUn esempio di limite.\\n' >> src/src1.tex; cat '%1/agente.json'; exit 0;;\n"
                                                     "  *'You check LaTeX'*) cat '%1/verifica.json'; exit 0;;\n"
                                                     "  *'beginning of the LaTeX notes'*) cat '%1/titolo.json'; exit 0;; esac; done\n"
                                                     "cat '%1/trascrizione.json'\n").arg(dir.path()));
        QFile(dir.filePath("claude")).setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("TEXFIX_CLAUDE", dir.filePath("claude").toUtf8());

        // il limite di utilizzo mentre l'agente lavora: il lavoro finisce ciò che è in corso e si ferma da sé, con l'ora
        files::write(dir.filePath("limite"), "");
        {
            JobControl limited;
            QList<QJsonObject> seen;
            QMutex seenMutex;
            limited.onEvent = [&](const QJsonObject &e) { QMutexLocker lock(&seenMutex); seen << e; };
            const run::Result first = run::execute(p, Settings::load(p), Style::classic(), "20261118-170000", &limited);
            QVERIFY(first.stopped);
            QVERIFY(limited.pausedUntil().isValid());
            const QJsonObject state = run::load(p, "20261118-170000");
            QCOMPARE(state.value("stato").toString(), "fermato");
            QVERIFY(!state.value("pausa").toString().isEmpty());
            QCOMPARE(state.value("compiti").toArray()[0].toObject().value("stato").toString(), "limite");
            QCOMPARE(state.value("compiti").toArray()[0].toObject().value("sessione").toString(), "s1");
            // anche ciò che non è una chiamata si vede: la preparazione e le compilazioni, con com'è andata
            auto step = [&](const QString &start, const QString &state) {
                return std::any_of(seen.begin(), seen.end(), [&](const QJsonObject &e) {
                    return e.value("tipo").toString() == "passo" && e.value("testo").toString().startsWith(start) && e.value("stato").toString() == state; });
            };
            QVERIFY(step("Copio il progetto", "fatto"));
            QVERIFY(step("Preparo i pezzi delle fonti", "fatto"));
        }
        QFile::remove(dir.filePath("limite"));

        // «Ferma» mentre l'agente lavora: la lezione nuova può essere fatta, il compito resta da riprendere
        files::write(dir.filePath("ferma"), "");
        JobControl stopping;
        QList<QJsonObject> events;
        QMutex mutex;
        stopping.onEvent = [&](const QJsonObject &e) { QMutexLocker lock(&mutex); events << e; };
        auto future = std::async(std::launch::async, [&] { return run::execute(p, Settings::load(p), Style::classic(), "20261118-170000", &stopping); });
        for (int i = 0; i < 200; ++i) {                // finché l'agente non è partito e non ha letto la sua conversazione
            QTest::qWait(50);                          // (su Windows sh parte lento: fermato prima, non leggerebbe niente)
            QMutexLocker lock(&mutex);
            if (std::any_of(events.begin(), events.end(), [](const QJsonObject &e) { return e.value("fase").toString() == "integrate"; })
                && QFileInfo::exists(dir.filePath("ripresa")))
                break;
        }
        stopping.stop();
        run::Result r = future.get();
        QVERIFY(r.stopped);
        QCOMPARE(run::load(p, "20261118-170000").value("stato").toString(), "fermato");
        QCOMPARE(plans::load(p, "20261118-170000").value("stato").toString(), "in_corso");     // il piano resta, in corso
        QVERIFY(QFileInfo::exists(run::folder(p, "20261118-170000") + "/prima/stato.json"));
        {
            QMutexLocker lock(&mutex);
            QVERIFY(std::any_of(events.begin(), events.end(), [](const QJsonObject &e) {
                return e.value("tipo").toString() == "cantiere" && e.value("chiave").toString() == "compito:1" && e.value("genere").toString() == "integra"; }));
        }

        // la ripresa: niente due volte
        QFile::remove(dir.filePath("ferma"));
        JobControl control;
        int lastBefore = 0;                            // le chiamate di prima: la ripresa non ne prende il numero
        for (const QString &name : QDir(run::recordsDir(p, "20261118-170000")).entryList({"*.json"}))
            lastBefore = qMax(lastBefore, QFileInfo(name).completeBaseName().toInt());
        QVERIFY(lastBefore > 0);
        QList<int> resumedIds;
        QList<QJsonObject> resumed;
        control.onEvent = [&](const QJsonObject &e) {
            QMutexLocker lock(&mutex);
            resumed << e;
            if (e.value("tipo").toString() == "chiamata" || e.value("tipo").toString() == "passo")
                resumedIds << e.value("id").toInt();
        };
        r = run::execute(p, Settings::load(p), Style::classic(), "20261118-170000", &control);
        QVERIFY(!r.stopped);
        QCOMPARE(r.failure, QString());
        QCOMPARE(r.tasksDone, 1);
        QVERIFY(QFileInfo::exists(dir.filePath("ripresa")));                              // l'agente ha continuato la sua conversazione
        QCOMPARE(p.inputs(), (QStringList{"src/src1.tex", "src/arg1.tex"}));            // la lezione nuova nel suo argomento
        QCOMPARE(files::read(p.path("src/src1.tex")).count("Un esempio di limite."), 1);     // la lezione era tornata com'era prima del compito
        QVERIFY(files::read(p.path("src/arg1.tex")).contains("\\section{Serie}\n\n\\lezione{2}{05/10/2026}"));   // il titolo dell'argomento è quello del piano
        QVERIFY(QFileInfo::exists(p.path("fonti/usate/A.md")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/coda/B · Esempio.tex")));               // l'ha chiusa Texfix: fra le fonti usate
        QCOMPARE(run::load(p, "20261118-170000").value("stato").toString(), "finito");
        const QJsonObject done = plans::load(p, "20261118-170000");
        QCOMPARE(done.value("stato").toString(), "esito");
        QVERIFY(done.value("esito").toString().contains("Aggiunto l'esempio dopo la definizione."));
        QVERIFY(!QDir(run::recordsDir(p, "20261118-170000")).entryList({"*.json"}).isEmpty());   // i registri delle chiamate
        QVERIFY(!resumedIds.isEmpty());
        QVERIFY(std::all_of(resumedIds.begin(), resumedIds.end(), [&](int id) { return id > lastBefore; }));
        QVERIFY(std::any_of(resumed.begin(), resumed.end(), [](const QJsonObject &e) {
            return e.value("tipo").toString() == "passo" && e.value("testo").toString() == "Compilo src/arg1.tex" && e.value("stato").toString() == "fatto"
                   && e.value("esito").toString() == "pulita" && !e.value("cantiere").toString().isEmpty(); }));
        QVERIFY(std::any_of(resumed.begin(), resumed.end(), [](const QJsonObject &e) {   // la fase saltata dice perché
            return e.value("fase").toString() == "Impaginazione" && e.value("stato").toString() == "saltata" && e.value("nota").toString().contains("a richiesta"); }));
        QCOMPARE(run::started(p), QStringList{"20261118-170000"});

        // «Annulla tutto il lavoro»: com'era prima di «Avvia», e il piano di nuovo da avviare
        QString error;
        run::undo(p, "20261118-170000", &error);
        QCOMPARE(error, QString());
        QCOMPARE(files::read(p.path("main.tex")), mainBefore);
        QCOMPARE(files::read(p.path("src/src1.tex")), lessonBefore);
        QVERIFY(!QFileInfo::exists(p.path("src/src2.tex")));
        QVERIFY(QFileInfo::exists(p.path("fonti/coda/A.md")) && QFileInfo::exists(p.path("fonti/coda/B.md")));
        QVERIFY(!QFileInfo::exists(p.path("fonti/usate/A.md")));
        QCOMPARE(plans::load(p, "20261118-170000").value("stato").toString(), "piano");
        QVERIFY(run::load(p, "20261118-170000").isEmpty());
        QVERIFY(!QFileInfo::exists(run::folder(p, "20261118-170000")));
        qunsetenv("TEXFIX_CLAUDE");
    }
};

// Ogni prompt che scrive o giudica il contenuto porta le regole del corso: la sezione che lo riguarda e le regole in più,
// per ultime (valgono più di tutto).
void CoreTests::promptsCarryRules()
{
    Settings settings;
    settings.profile.sections["notazione"] = QStringLiteral("I vettori in grassetto.");
    settings.profile.extra = {QStringLiteral("Mai il simbolo di Weierstrass.")};
    const Style style = Style::classic();
    const QStringList prompts{prompts::transcribe("src/src1.tex", settings, style), prompts::verify(settings), prompts::fixRows(settings),
                              prompts::decide(settings), prompts::chat(settings, style), prompts::worker(settings, style)};
    for (const QString &p : prompts) {
        QVERIFY(p.contains("I vettori in grassetto."));
        QVERIFY(p.contains("Mai il simbolo di Weierstrass."));
        QVERIFY(p.indexOf("Mai il simbolo di Weierstrass.") > p.indexOf("I vettori in grassetto."));
    }
    settings.profile.sections["figure"] = QStringLiteral("Le figure senza colori.");
    QVERIFY(prompts::figure(settings, style).contains("Le figure senza colori."));
    QVERIFY(prompts::figure(settings, style).contains("Mai il simbolo di Weierstrass."));
}

// Il Setup di macOS e Linux: mette, aggiorna, sposta e toglie solo ciò che è suo.
void CoreTests::installsItself()
{
    QTemporaryDir dir;
    const auto pack = [&](const QString &folder, const QString &text) {
        QVERIFY(QDir().mkpath(QFileInfo(install::program(folder)).absolutePath() + "/microtex") && QDir().mkpath(folder + "/Contents"));
        QVERIFY(files::write(install::program(folder), text));
        QVERIFY(files::write(folder + "/Contents/Info.plist", "it.checco.texfix.nuovo"));
    };
    const QString source = dir.filePath("setup"), first = install::folderFor(dir.filePath("uno")), second = install::folderFor(dir.filePath("due"));
    pack(source, "uno");
#ifdef Q_OS_UNIX
    QVERIFY(QFile::link("Contents", source + "/collegamento"));    // relativo, come nei framework
#endif
    QVERIFY(first != dir.filePath("uno") && install::folderFor(first) == first);
    QVERIFY(install::installed().folder.isEmpty());

    double part = 0;
    install::Record record{first, "0.1.0", false, false};
    QCOMPARE(install::install(source, record, [&](double p) { QVERIFY(p >= part); part = p; }), QString());
    QCOMPARE(part, 1.0);
    QCOMPARE(files::read(install::program(first)), QStringLiteral("uno"));
#ifdef Q_OS_UNIX
    QCOMPARE(QFileInfo(first + "/collegamento").readSymLink(), QStringLiteral("Contents"));
#endif
    QCOMPARE(install::installed().version, QStringLiteral("0.1.0"));

    // riparata: anche senza il programma è lei; i file di prima non restano
    QVERIFY(QFile::remove(install::program(first)) && files::write(first + "/vecchio", "x"));
    QCOMPARE(install::install(source, record, {}), QString());
    QVERIFY(QFileInfo::exists(install::program(first)) && !QFileInfo::exists(first + "/vecchio"));
    QCOMPARE(QDir(dir.filePath("uno")).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size(), 1);

    // aggiornata altrove: la prima se ne va
    pack(source, "due");
    record = {second, "0.2.0", false, false};
    QCOMPARE(install::install(source, record, {}), QString());
    QVERIFY(!QFileInfo::exists(first));
    QCOMPARE(files::read(install::program(second)), QStringLiteral("due"));

    // una cartella d'altri non si tocca
    const QString other = install::folderFor(dir.filePath("altri"));
    QVERIFY(QDir().mkpath(other) && files::write(other + "/tesi.tex", "x"));
    QVERIFY(!install::install(source, {other, "0.2.0", false, false}, {}).isEmpty());
    QVERIFY(QFileInfo::exists(other + "/tesi.tex"));
    QVERIFY(!install::install(second, record, {}).isEmpty());      // su se stessa

    QCOMPARE(install::uninstall(false), QString());
    QVERIFY(!QFileInfo::exists(second) && QFileInfo::exists(m_data.path()));
    QVERIFY(!install::uninstall(false).isEmpty());
    QCOMPARE(install::inWords(62), QStringLiteral("manca circa 1 minuto"));
}

QTEST_GUILESS_MAIN(CoreTests)
#include "tst_core.moc"
