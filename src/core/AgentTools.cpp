#include "core/AgentTools.h"
#include <QRegularExpression>
#include "core/Files.h"
#include "core/Tools.h"

#include "core/Compiler.h"
#include "core/Course.h"
#include "core/Figures.h"
#include "core/Layout.h"
#include "core/NewLesson.h"
#include "core/Plans.h"
#include "core/Review.h"
#include "core/TexLog.h"
#include "core/Rules.h"
#include "core/Profiles.h"
#include "core/StyleSwitch.h"

#include <QDir>
#include <QHash>
#include <QFileInfo>
#include <QJsonDocument>

#include <iostream>
#include <string>

namespace tx::agent {

namespace {
QJsonObject tool(const char *name, const char *description, const QJsonObject &properties = {}, const QJsonArray &required = {})
{
    return {{"name", QString::fromUtf8(name)}, {"description", QString::fromUtf8(description)},
            {"inputSchema", QJsonObject{{"type", "object"}, {"properties", properties}, {"required", required}}}};
}
const QJsonObject LESSON{{"lezione", QJsonObject{{"type", "string"}, {"description", "Il file dell'argomento, per esempio src/arg3.tex"}}}};

QString issuesText(const BuildResult &built, const QString &only)
{
    if (!built.failure.isEmpty())
        return built.failure;
    QStringList lines;
    for (const Issue &issue : built.issues) {
        if (!only.isEmpty() && issue.kind != Issue::Error && issue.file != only)
            continue;
        const QString kind = issue.kind == Issue::Error ? QStringLiteral("errore") : issue.kind == Issue::WideLine ? QStringLiteral("riga troppo larga")
                                                                                                                 : QStringLiteral("riga troppo vuota");
        lines << QStringLiteral("- %1, %2 riga %3: %4").arg(kind, issue.file).arg(issue.line).arg(issue.text);
    }
    return lines.isEmpty() ? QStringLiteral("Compila pulito: nessun errore, nessuna riga fuori misura.") : lines.join('\n');
}
}

QJsonArray tools()
{
    return {tool("stato_progetto", "Gli argomenti del corso in ordine, ognuno con il suo file, se è fatto, che cosa resta da decidere (dubbi, "
                                   "aggiunte e correzioni, figure da inserire, mosse di impaginazione) e dentro le sue lezioni, con numero, "
                                   "data e approfondimenti. Da chiamare prima di lavorare."),
            tool("compila_lezione", "Compila una lezione da sola e dice errori e righe fuori misura, con file e riga. Da chiamare dopo ogni "
                                    "modifica a una lezione: una lezione è finita solo quando compila pulita.", LESSON, {"lezione"}),
            tool("compila_documento", "Compila tutto il documento e dice errori e righe fuori misura."),
            tool("dubbi", "I dubbi di una lezione: la domanda, il passo com'è scritto, le letture possibili, se è già deciso.", LESSON, {"lezione"}),
            tool("segnala_dubbio", "Apre un dubbio per l'utente quando la fonte nuova contraddice un passo che l'utente aveva già deciso "
                                   "(un dubbio deciso, una correzione tenuta): scrivi nella lezione la versione della fonte, poi chiamalo con il "
                                   "passo com'è scritto ora e com'era prima. L'utente sceglie in Rivedi dubbi; se sceglie «com'era» il passo torna così.",
                 QJsonObject{{"lezione", QJsonObject{{"type", "string"}}},
                             {"domanda", QJsonObject{{"type", "string"}, {"description", "Che cosa decidere, in una frase italiana"}}},
                             {"passo", QJsonObject{{"type", "string"}, {"description", "Il passo com'è scritto ora nella lezione, esatto, una volta sola"}}},
                             {"com_era", QJsonObject{{"type", "string"}, {"description", "Lo stesso passo com'era prima della tua modifica, esatto"}}},
                             {"fonte", QJsonObject{{"type", "string"}, {"description", "Il nome della fonte nuova"}}}},
                 {"lezione", "domanda", "passo", "com_era"}),
            tool("impagina", "Impagina una lezione che compila pulita: sistema ciò che cade a cavallo di due pagine e dice le mosse fatte e "
                             "quelle solo proposte.", LESSON, {"lezione"}),
            tool("chiudi_lezione", "Da chiamare quando una lezione scritta o completata da te compila pulita: la mette nel documento se manca, "
                                   "aggiunge i marcatori dei blocchi che mancano e porta le fonti usate fuori da quelle in arrivo.",
                 QJsonObject{{"lezione", QJsonObject{{"type", "string"}}},
                             {"fonti", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", "I file di fonti/coda usati"}}}},
                 {"lezione"}),
            tool("aggiungi_materiale", "Mette del materiale nuovo (file del progetto, o allegati della chat) fra quelli in arrivo, da smistare. "
                                       "È l'unico modo di portare materiale nuovo nel corso: Texfix lo riconosce per concetti e propone il "
                                       "piano quando l'utente preme «Smista». Non scrivere tu lezioni da materiale nuovo e non farti un piano tuo.",
                 QJsonObject{{"file", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}},
                                                  {"description", "I file, relativi alla cartella del progetto (anche salvataggi/chat/allegati/…)"}}},
                             {"lezione", QJsonObject{{"type", "string"}, {"description", "Solo se l'utente vuole il materiale in un argomento preciso: il suo file (src/…)"}}}},
                 {"file"}),
            tool("avvisi", "Gli avvisi dell'ultima compilazione: errori e righe fuori misura, con file e riga. Con una lezione, quelli della sua "
                           "ultima compilazione da sola (se c'è). Non compila: per compilare c'è avvia con «compila».",
                 QJsonObject{{"lezione", QJsonObject{{"type", "string"}, {"description", "Facoltativa: il file dell'argomento, per esempio src/arg3.tex"}}}}),
            tool("apri", "Apre per l'utente, nella finestra di Texfix, il posto dove si fa una cosa: una lezione (a una riga), la revisione dei "
                         "dubbi, delle correzioni, delle figure o dell'impaginazione (su una lezione), un piano, la finestra di un lavoro, il "
                         "profilo, le impostazioni. Usalo per portare l'utente dove decide lui.",
                 QJsonObject{{"dove", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"lezione", "rivedi_dubbi", "rivedi_correzioni", "rivedi_figure",
                                                                                         "rivedi_impaginazione", "piano", "lavoro", "profilo", "impostazioni"}}}},
                             {"lezione", QJsonObject{{"type", "string"}, {"description", "Il file della lezione (src/…), per «lezione» e per le revisioni"}}},
                             {"riga", QJsonObject{{"type", "integer"}}},
                             {"lavoro", QJsonObject{{"type", "string"}, {"description", "Per «piano» e «lavoro»: il nome del lavoro"}}}},
                 {"dove"}),
            tool("avvia", "Avvia un'azione di Texfix, che gira come un lavoro del programma (l'utente la segue in Attività, la mette in pausa, "
                          "la annulla con la cronologia): «compila» (il documento), «smista» (il materiale in arrivo: riconosce e fa il piano), "
                          "«risolvi_errori» (errori e righe fuori misura, di una lezione o di tutte), «impagina» (una lezione), «decidi_dubbi» "
                          "(il modello sceglie la lettura dei dubbi aperti di una lezione), «ridisegna_figura» (una figura, con un commento per "
                          "il disegnatore). Secondo come l'utente ha "
                          "scelto, parte subito o gli chiede prima conferma: la risposta lo dice.",
                 QJsonObject{{"azione", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"compila", "smista", "risolvi_errori", "impagina", "decidi_dubbi",
                                                                                            "ridisegna_figura"}}}},
                             {"lezione", QJsonObject{{"type", "string"}, {"description", "Il file della lezione, dove serve"}}},
                             {"figura", QJsonObject{{"type", "string"}, {"description", "Per «ridisegna_figura»: il nome della figura (src3-01)"}}},
                             {"commento", QJsonObject{{"type", "string"}, {"description", "Per «ridisegna_figura»: che cosa cambiare"}}}},
                 {"azione"}),
            tool("consegna_piano", "Consegna all'utente il piano di un lavoro sulle lezioni (correggere, riscrivere, fondere, spostare, rifare "
                                   "figure: anche una modifica piccola). Ogni sezione è un compito che un agente di Texfix esegue, una dopo "
                                   "l'altra, quando l'utente preme «Avvia»: scrivila perché basti da sola (quali lezioni, quali blocchi, "
                                   "che cosa fare). Dopo averlo consegnato fermati. Per rifare un piano già consegnato indica il suo lavoro.",
                 QJsonObject{{"titolo", QJsonObject{{"type", "string"}}},
                             {"riepilogo", QJsonObject{{"type", "string"}, {"description", "Due o tre frasi: che cosa si fa e perché"}}},
                             {"sezioni", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
                                 {"titolo", QJsonObject{{"type", "string"}}},
                                 {"voci", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}}}}}}}}},
                             {"domande", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "object"}, {"properties", QJsonObject{
                                 {"testo", QJsonObject{{"type", "string"}}},
                                 {"opzioni", QJsonObject{{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}}}}}}}}},
                             {"lavoro", QJsonObject{{"type", "string"}, {"description", "Solo per rifare un piano già consegnato"}}}},
                 {"titolo", "sezioni"}),
            tool("proponi_profilo", "Propone all'utente il profilo del corso, intero, in Markdown: «# Nome», poi «## Come si scrive», "
                                    "«## Riquadri», «## Controlli», «## Notazione», «## Figure», «## Regole in più» (una regola per voce). "
                                    "L'utente lo vede accanto a quello che c'è e decide: il profilo non si scrive mai a mano.",
                 QJsonObject{{"testo", QJsonObject{{"type", "string"}}},
                             {"nuovo", QJsonObject{{"type", "boolean"}, {"description", "Vero se è un profilo nuovo, da mettere anche nella libreria"}}}},
                 {"testo"}),
            tool("proponi_stile", "Propone all'utente uno stile LaTeX: il .sty e la sua descrizione. Prima lo compila su una pagina di prova "
                                  "con tutti i suoi ambienti: se non compila dice gli errori e non lo consegna. L'utente lo vede e decide: un "
                                  ".sty non si scrive mai a mano.",
                 QJsonObject{{"nome", QJsonObject{{"type", "string"}, {"description", "Il nome del pacchetto: una parola, lettere, cifre, - e _"}}},
                             {"sty", QJsonObject{{"type", "string"}, {"description", "Il file .sty intero"}}},
                             {"descrizione", QJsonObject{{"type", "object"}, {"description",
                                 "Come Texfix lo usa: {\"ambienti\": [{\"nome\", \"ruolo\" (a che cosa serve, una o due parole), \"prefisso\" (delle "
                                 "etichette, o vuoto), \"titolo\" (\"opzionale\" o \"nessuno\"), \"nota\"}], \"macro\": [{\"nome\", \"significato\"}], "
                                 "\"rimandi\": \"cref\", \"convenzioni\": \"…\"}"}}},
                             {"nuovo", QJsonObject{{"type", "boolean"}, {"description", "Vero se è uno stile nuovo, da mettere anche nella libreria"}}}},
                 {"nome", "sty", "descrizione"}),
            // la conferma dell'utente prima di un'azione: la chiama il CLI, non l'agente; risponde la finestra (app/Chat)
            tool("conferma", "Chiede all'utente se permettere un'azione. Lo usa il programma, non l'agente.",
                 QJsonObject{{"tool_name", QJsonObject{{"type", "string"}}}, {"input", QJsonObject{{"type", "object"}}}}, {"tool_name", "input"})};
}

QString call(const Project &project, const Style &style, const QString &name, const QJsonObject &arguments, JobControl *control, bool *error)
{
    if (error)
        *error = false;
    auto fail = [&](const QString &why) {
        if (error)
            *error = true;
        return why;
    };
    const QString lesson = arguments.value("lezione").toString();
    const bool writing = name == "compila_lezione" && !Compiler::reducedMain(project, lesson).isEmpty();   // anche una nuova, in src/
    if ((name == "compila_lezione" || name == "dubbi" || name == "impagina" || name == "segnala_dubbio") && !project.inputs().contains(lesson) && !writing)
        return fail(QStringLiteral("«%1» non è una lezione del documento. Le lezioni si vedono con stato_progetto.").arg(lesson));

    if (name == "stato_progetto") {
        const Settings settings = Settings::load(project);
        QStringList lines{QStringLiteral("Progetto «%1». Stile: %2.").arg(project.name(), style.name.isEmpty() ? QStringLiteral("nessuno (article con amsthm)") : style.name)};
        for (const Lesson &l : project.lessons()) {
            const review::Counts open = review::counts(project, l.file);
            QStringList notes;
            if (settings.isDone(l.file))
                notes << QStringLiteral("FATTO: non toccarlo senza che l'utente lo confermi");
            if (open.doubts)
                notes << QStringLiteral("%1 dubbi aperti").arg(open.doubts);
            if (open.declared)
                notes << QStringLiteral("%1 aggiunte o correzioni da decidere").arg(open.declared);
            if (const int n = figures::pending(project, l.file))
                notes << QStringLiteral("%1 figure da inserire").arg(n);
            if (const int n = layout::toReview(project, l.file))
                notes << QStringLiteral("%1 mosse di impaginazione da rivedere").arg(n);
            lines << QStringLiteral("- %1: argomento «%2»%3").arg(l.file, l.title, notes.isEmpty() ? QString() : " (" + notes.join("; ") + ")");
            // dentro, le lezioni in ordine di data con i loro approfondimenti
            for (const course::Piece &piece : course::pieces(files::read(project.path(l.file)))) {
                QString line = piece.date.isEmpty() ? QStringLiteral("  - lezione senza data")
                                                    : QStringLiteral("  - lezione %1 del %2").arg(piece.number).arg(piece.date);
                if (!piece.deepenings.isEmpty())
                    line += QStringLiteral(", approfondimenti: «%1»").arg(piece.deepenings.join("», «"));
                lines << line;
            }
        }
        if (lines.size() == 1)
            lines << QStringLiteral("Ancora nessun argomento.");
        return lines.join('\n');
    }
    if (name == "compila_lezione")
        return issuesText(Compiler::compileSync(project, lesson, control), lesson);
    if (name == "compila_documento")
        return issuesText(Compiler::compileSync(project, {}, control), {});
    if (name == "dubbi") {
        QStringList lines;
        for (const review::Doubt &d : review::doubts(project, lesson)) {
            QStringList readings;
            for (const review::Reading &r : d.readings)
                readings << r.text;
            lines << QStringLiteral("- %1 (%2): %3 Scritto: `%4`. Letture: %5.").arg(d.id, d.open ? "aperto" : "deciso", d.what, d.latex, readings.join(" | "));
        }
        return lines.isEmpty() ? QStringLiteral("Questa lezione non ha dubbi.") : lines.join('\n');
    }
    if (name == "segnala_dubbio") {
        const QString failure = review::flag(project, lesson, arguments.value("domanda").toString(), arguments.value("fonte").toString(),
                                             arguments.value("passo").toString(), QStringLiteral("La versione nuova della fonte"),
                                             {review::Reading{QStringLiteral("Com'era"), arguments.value("com_era").toString()}});
        return failure.isEmpty() ? QStringLiteral("Dubbio aperto: l'utente lo decide in Rivedi dubbi.") : fail(failure);
    }
    if (name == "impagina") {
        const layout::Result r = layout::lesson(project, style, lesson, control);
        if (!r.failure.isEmpty())
            return fail(r.failure);
        QStringList lines{QStringLiteral("Mosse fatte: %1; proposte da far decidere all'utente: %2.").arg(r.done).arg(r.proposed)};
        for (const layout::Move &m : layout::moves(project, lesson))
            lines << QStringLiteral("- %1: %2 [%3]").arg(m.block, m.what, m.state);
        return lines.join('\n');
    }
    if (name == "chiudi_lezione") {
        QStringList sources;
        for (const QJsonValue &v : arguments.value("fonti").toArray())
            sources << v.toString();
        return newlesson::settle(project, style, arguments.value("lezione").toString(), sources).join("; ") + '.';
    }
    if (name == "avvisi") {
        // l'ultima compilazione: della lezione da sola se c'è, se no del documento
        QString log;
        if (!lesson.isEmpty()) {
            if (!project.inputs().contains(lesson))
                return fail(QStringLiteral("«%1» non è una lezione del documento. Le lezioni si vedono con stato_progetto.").arg(lesson));
            log = files::read(project.path("build/lezioni/" + QFileInfo(lesson).completeBaseName() + ".log"));
        }
        if (log.isEmpty())
            log = files::read(project.path("build/main.log"));
        if (log.isEmpty())
            return QStringLiteral("Il documento non è ancora stato compilato: avvia «compila».");
        BuildResult built;
        built.issues = texlog::parse(log);
        return issuesText(built, lesson);
    }
    if (name == "apri" || name == "avvia")             // li esegue la finestra (app/Chat), dopo checkAction
        return fail(QStringLiteral("Questo strumento c'è solo nella chat di Texfix."));
    if (name == "aggiungi_materiale") {
        const QString chosen = arguments.value("lezione").toString();
        if (!chosen.isEmpty() && !project.inputs().contains(chosen))
            return fail(QStringLiteral("«%1» non è una lezione del documento. Le lezioni si vedono con stato_progetto.").arg(chosen));
        QStringList paths, missing;
        for (const QJsonValue &v : arguments.value("file").toArray()) {
            const QString given = v.toString();
            const QString path = QFileInfo(given).isAbsolute() ? QFileInfo(given).absoluteFilePath() : project.path(given);
            if (outside(project.root(), QJsonObject{{"file_path", path}}))   // solo ciò che è nel progetto
                return fail(QStringLiteral("«%1» è fuori dal progetto: chiedi all'utente di aggiungerlo con «Aggiungi materiale».").arg(given));
            if (QFileInfo::exists(path))
                paths << path;
            else
                missing << given;
        }
        if (!missing.isEmpty())
            return fail(QStringLiteral("Non trovo %1.").arg(missing.join(", ")));
        int skipped = 0;
        const QStringList added = newlesson::toQueue(project, paths, chosen, &skipped);
        if (added.isEmpty())
            return fail(skipped > 0 ? QStringLiteral("Niente che Texfix sappia leggere: i file sono vuoti o di un tipo che non legge.") : QStringLiteral("Non riesco a copiare i file fra quelli in arrivo."));
        QStringList names;
        for (const QString &a : added)
            names << QFileInfo(a).fileName();
        return QStringLiteral("In arrivo, da smistare: %1%2. Ora fermati e di' all'utente di premere «Smista», accanto ad Aggiungi materiale: "
                              "Texfix lo riconosce per concetti e gli propone il piano.")
            .arg(names.join(", "), skipped > 0 ? QStringLiteral(" (%1 file lasciati fuori: vuoti, o Texfix non sa leggerli)").arg(skipped) : QString());
    }
    if (name == "consegna_piano") {
        QString why;
        const QString id = plans::create(project, arguments, &why);
        if (id.isEmpty())
            return fail(why);
        plans::discard(project, arguments.value("lavoro").toString());   // il piano rifatto prende il posto di quello di prima
        return QStringLiteral("Piano consegnato (lavoro: %1). Ora fermati: l'utente lo legge, lo sistema e lo approva.").arg(id);
    }
    if (name == "proponi_profilo") {
        bool ok = false;
        const rules::Profile p = rules::Profile::parse(arguments.value("testo").toString(), &ok);
        if (!ok)
            return fail(QStringLiteral("Il profilo comincia con «# Nome»: manca il nome."));
        if (p.sections.isEmpty())
            return fail(QStringLiteral("Il profilo non ha sezioni: servono «## Come si scrive», «## Riquadri», «## Controlli», «## Notazione», «## Figure»."));
        QDir().mkpath(project.path(PROPOSALS));
        files::write(project.path(QStringLiteral("%1/profilo.md").arg(PROPOSALS)), p.markdown());
        files::writeObject(project.path(QStringLiteral("%1/profilo.json").arg(PROPOSALS)), QJsonObject{{"nuovo", arguments.value("nuovo").toBool()}});
        return QStringLiteral("Proposta consegnata: l'utente la vede accanto al profilo che c'è e decide. Ora fermati.");
    }
    if (name == "proponi_stile") {
        static const QRegularExpression shape(R"(^[A-Za-z][A-Za-z0-9_-]*$)");
        const QString styleName = arguments.value("nome").toString().trimmed(), sty = arguments.value("sty").toString();
        if (!shape.match(styleName).hasMatch() || styleName == "texfix")
            return fail(QStringLiteral("Il nome dello stile è una parola sola: lettere, cifre, - e _ (e non «texfix»)."));
        QJsonObject description = arguments.value("descrizione").toObject();
        description["formato"] = 1;
        description["nome"] = styleName;
        // la pagina di prova: ogni ambiente con un titolo e una riga, nella classe che lo stile chiede
        const QString dir = project.path("build/prova-stile");
        QDir(dir).removeRecursively();
        QDir().mkpath(dir);
        files::write(dir + '/' + styleName + ".sty", sty);
        files::writeObject(dir + '/' + Style::descriptionFile(styleName), description);
        bool ok = false;
        const Style proposed = Style::load(dir + '/' + Style::descriptionFile(styleName), &ok);
        QString sample = QStringLiteral("\\documentclass[11pt,a4paper%1]{article}\n\\usepackage[T1]{fontenc}\n\\usepackage[italian]{babel}\n"
                                        "\\usepackage{%2}\n\\begin{document}\n\\section{Prova}\nUn testo.\n")
                             .arg(proposed.classOptions.isEmpty() ? QString() : "," + proposed.classOptions, styleName);
        for (const Style::Environment &e : proposed.environments) {
            if (e.role == "altro")
                continue;
            sample += e.title == "nessuno" ? QStringLiteral("\\begin{%1}\nUna riga.\n\\end{%1}\n").arg(e.name)
                                           : QStringLiteral("\\begin{%1}[Titolo]\nUna riga.\n\\end{%1}\n").arg(e.name);
        }
        files::write(dir + "/prova.tex", sample + "\\end{document}\n");
        tools::run("pdflatex", {"-interaction=nonstopmode", "-halt-on-error", "prova.tex"}, dir, 120000);
        const QString log = files::read(dir + "/prova.log");
        QStringList errors;
        for (const QString &line : log.split('\n'))
            if (line.startsWith('!') && errors.size() < 5)
                errors << line;
        if (!QFileInfo::exists(dir + "/prova.pdf") || !errors.isEmpty())
            return fail(QStringLiteral("La pagina di prova non compila:\n%1").arg(errors.isEmpty() ? QStringLiteral("(nessun PDF)") : errors.join('\n')));
        QDir().mkpath(project.path(PROPOSALS));
        files::write(project.path(QStringLiteral("%1/%2.sty").arg(PROPOSALS, styleName)), sty);
        files::writeObject(project.path(QStringLiteral("%1/%2").arg(PROPOSALS, Style::descriptionFile(styleName))), description);
        files::writeObject(project.path(QStringLiteral("%1/stile.json").arg(PROPOSALS)), QJsonObject{{"nome", styleName}, {"nuovo", arguments.value("nuovo").toBool()}});
        return QStringLiteral("La pagina di prova compila. Proposta consegnata: l'utente la vede e decide. Ora fermati.");
    }
    return fail(QStringLiteral("Lo strumento «%1» non esiste.").arg(name));
}

QString checkAction(const Project &project, const QString &name, const QJsonObject &arguments, QString *title, bool *costly)
{
    const QString lesson = arguments.value("lezione").toString();
    const QString shown = lesson.isEmpty() ? QString() : QFileInfo(lesson).completeBaseName();
    auto lessonOk = [&](bool needed) -> QString {
        if (lesson.isEmpty())
            return needed ? QStringLiteral("Manca la lezione (il suo file, src/…).") : QString();
        return project.inputs().contains(lesson) ? QString() : QStringLiteral("«%1» non è una lezione del documento. Le lezioni si vedono con stato_progetto.").arg(lesson);
    };
    QString why, what;
    bool model = false;
    if (name == "apri") {
        const QString where = arguments.value("dove").toString();
        const QString job = arguments.value("lavoro").toString();
        static const QHash<QString, QString> reviews{{"rivedi_dubbi", "Rivedi dubbi"}, {"rivedi_correzioni", "Rivedi correzioni"},
                                                     {"rivedi_figure", "Rivedi figure"}, {"rivedi_impaginazione", "Rivedi impaginazione"}};
        if (where == "lezione") {
            if (lesson.isEmpty() || !QFileInfo(project.path(lesson)).isFile() || outside(project.root(), QJsonObject{{"file_path", project.path(lesson)}}))
                why = QStringLiteral("Non trovo «%1» nel progetto.").arg(lesson);
            what = QStringLiteral("Apro %1").arg(lesson);
        } else if (reviews.contains(where)) {
            why = lessonOk(false);
            what = reviews.value(where) + (shown.isEmpty() ? QString() : QStringLiteral(", sulla lezione %1").arg(shown));
        } else if (where == "piano" || where == "lavoro") {
            if (job.isEmpty() || plans::load(project, job).isEmpty())
                why = QStringLiteral("Non c'è un lavoro «%1».").arg(job);
            else if (where == "lavoro" && !QFileInfo::exists(project.path("salvataggi/lavori/" + job + "/esecuzione.json")))
                why = QStringLiteral("Il lavoro «%1» non è ancora stato avviato: apri il suo piano.").arg(job);
            what = (where == "piano" ? QStringLiteral("Apro il piano «%1»") : QStringLiteral("Apro la finestra del lavoro «%1»")).arg(plans::load(project, job).value("titolo").toString(job));
        } else if (where == "profilo") {
            what = QStringLiteral("Apro il profilo del progetto");
        } else if (where == "impostazioni") {
            what = QStringLiteral("Apro le impostazioni del progetto");
        } else {
            why = QStringLiteral("Non so aprire «%1».").arg(where);
        }
    } else if (name == "avvia") {
        const QString action = arguments.value("azione").toString();
        if (action == "compila") {
            what = QStringLiteral("Compilo il documento");
        } else if (action == "smista") {
            const QDir queue(project.path("fonti/coda"));
            if (queue.entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty())
                why = QStringLiteral("Non c'è niente in arrivo: il materiale nuovo si aggiunge prima con aggiungi_materiale.");
            what = QStringLiteral("Smista il materiale in arrivo");
            model = true;
        } else if (action == "risolvi_errori") {
            why = lessonOk(false);
            what = shown.isEmpty() ? QStringLiteral("Risolvi errori e righe fuori misura") : QStringLiteral("Risolvi errori e righe fuori misura della lezione %1").arg(shown);
            model = true;
        } else if (action == "impagina") {
            why = lessonOk(true);
            what = QStringLiteral("Impagina la lezione %1").arg(shown);
        } else if (action == "decidi_dubbi") {
            why = lessonOk(true);
            const QList<review::Doubt> doubts = why.isEmpty() ? review::doubts(project, lesson) : QList<review::Doubt>{};
            if (why.isEmpty() && std::none_of(doubts.begin(), doubts.end(), [](const review::Doubt &d) { return d.open; }))
                why = QStringLiteral("La lezione %1 non ha dubbi aperti.").arg(shown);
            what = QStringLiteral("Il modello decide i dubbi aperti della lezione %1").arg(shown);
            model = true;
        } else if (action == "ridisegna_figura") {
            const QString id = arguments.value("figura").toString();
            if (id.isEmpty() || figures::find(project, id).id.isEmpty())
                why = QStringLiteral("Non c'è una figura «%1» nel registro: le figure si vedono in Rivedi figure (apri rivedi_figure).").arg(id);
            what = QStringLiteral("Ridisegna la figura %1").arg(id);
            model = true;
        } else {
            why = QStringLiteral("Non so avviare «%1».").arg(action);
        }
    } else {
        why = QStringLiteral("Lo strumento «%1» non esiste.").arg(name);
    }
    if (title)
        *title = what;
    if (costly)
        *costly = model;
    return why;
}

QByteArray handle(const Project &project, const Style &style, const QByteArray &request, JobControl *control, const QStringList &only)
{
    const QJsonObject message = QJsonDocument::fromJson(request).object();
    if (!message.contains("id"))
        return {};                                     // una notifica: niente risposta
    const QString method = message.value("method").toString();
    QJsonObject reply{{"jsonrpc", "2.0"}, {"id", message.value("id")}};
    if (method == "initialize") {
        reply["result"] = QJsonObject{{"protocolVersion", message.value("params").toObject().value("protocolVersion").toString("2024-11-05")},
                                      {"capabilities", QJsonObject{{"tools", QJsonObject()}}},
                                      {"serverInfo", QJsonObject{{"name", "texfix"}, {"version", "1"}}}};
    } else if (method == "ping") {
        reply["result"] = QJsonObject();
    } else if (method == "tools/list") {
        QJsonArray shown;
        for (const QJsonValue &t : tools())
            if (only.isEmpty() || only.contains(t.toObject().value("name").toString()))
                shown.append(t);
        reply["result"] = QJsonObject{{"tools", shown}};
    } else if (method == "tools/call") {
        const QJsonObject params = message.value("params").toObject();
        bool error = false;
        QString text;
        if (!only.isEmpty() && !only.contains(params.value("name").toString())) {
            error = true;
            text = QStringLiteral("Lo strumento «%1» non c'è qui.").arg(params.value("name").toString());
        } else try {
            text = call(project, style, params.value("name").toString(), params.value("arguments").toObject(), control, &error);
        } catch (const std::exception &e) {
            error = true;
            text = QString::fromUtf8(e.what());
        }
        reply["result"] = QJsonObject{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", text}}}}, {"isError", error}};
    } else {
        reply["error"] = QJsonObject{{"code", -32601}, {"message", "metodo sconosciuto"}};
    }
    return QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n';
}

QString systemPrompt(const Settings &settings, const Style &style)
{
    return QStringLiteral(
               R"(Sei l'agente di Texfix, un programma che trasforma appunti di ogni tipo in appunti LaTeX da studiare. Parli con l'utente in italiano, con parole semplici e risposte brevi.

Tu non lavori nella chat: non scrivi né cambi file. Leggi, spieghi, e porti l'utente al posto di Texfix dove la cosa si fa, oppure la avvii lì. Così ogni lavoro si vede in Attività, si mette in pausa, si annulla con la cronologia, e l'utente decide nelle viste fatte per decidere.

Che cosa hai:
- i file del progetto, in lettura: `main.tex` è il documento, gli argomenti sono in `src/`, le immagini in `imgs/`, le fonti in `fonti/`, i documenti da consultare in `docs/`. Non hai una shell. Il corso è fatto di argomenti, un file ciascuno in `src/` (gli strumenti lo chiamano «lezione»); dentro un argomento le lezioni cominciano con `\lezione{N}{data}` (una senza data: `\lezione{}{}`), in ordine di data, e in fondo a una lezione gli approfondimenti con `\approfondimento{titolo}` (ciò che la approfondisce senza essere stato spiegato quel giorno). Quando l'utente dice «la lezione del 29 settembre» intende il pezzo con quella data, dentro il suo argomento;
- per sapere: stato_progetto (gli argomenti con le loro lezioni e approfondimenti, e che cosa resta da decidere), dubbi (di una lezione), avvisi (errori e righe fuori misura dell'ultima compilazione);
- per portare l'utente dove si decide: apri (una lezione a una riga, Rivedi dubbi, correzioni, figure, impaginazione, un piano, la finestra di un lavoro, il profilo, le impostazioni);
- per far partire un'azione di Texfix: avvia (compila, smista, risolvi_errori, impagina, decidi_dubbi, ridisegna_figura);
- per il materiale nuovo: aggiungi_materiale;
- per cambiare le lezioni: consegna_piano;
- per il profilo e lo stile: proponi_profilo, proponi_stile.

Che cosa usare:
- materiale nuovo (un file che l'utente ti dà o allega, appunti, dispense, una versione nuova di una fonte): aggiungi_materiale, poi avvia «smista». Texfix lo riconosce per concetti e propone il piano. Non leggerlo per scriverne tu una lezione e non farne un piano tuo;
- errori e righe fuori misura: avvia «risolvi_errori»; un errore che quello non risolve, spiegalo e consegna un piano;
- dubbi: apri «rivedi_dubbi» sulla lezione, dove l'utente sceglie; se vuole che decida il modello, avvia «decidi_dubbi»;
- impaginazione: avvia «impagina», poi apri «rivedi_impaginazione»;
- figure: apri «rivedi_figure»; una da rifare con un'indicazione, avvia «ridisegna_figura» con il commento;
- ogni altra modifica alle lezioni, anche piccola (una frase, una formula, un riquadro, un blocco da spostare, lezioni da fondere o da rifare): consegna_piano. Ogni sezione del piano è un compito che un agente di Texfix esegue quando l'utente preme «Avvia», nella finestra del lavoro: scrivila perché basti da sola (quale argomento, quale lezione per data, quale blocco, che cosa fare). Dopo averlo consegnato fermati;
- il profilo e lo stile: proponi_profilo o proponi_stile; l'utente li vede accanto a ciò che c'è e decide;
- una domanda sul corso, su una lezione, su come funziona Texfix: rispondi leggendo i file.

Regole che valgono sempre:
- un argomento FATTO (stato_progetto lo dice) si tocca solo se l'utente lo chiede: dillo nel piano;
- le righe `% @L3.7 · fonte p.2` sono i marcatori dei blocchi e `% img src3-01` i segni delle figure: servono a indicare i blocchi nei piani;
- alla fine di' sempre in una riga dove deve guardare l'utente e che cosa deve premere (per esempio: «Il piano è aperto: guardalo e premi Avvia»).
)") + "\nREGOLE EDITORIALI\n\n" + rules::forPrompt(rules::allIds(), settings.profile) + "\n\nSTILE DEL DOCUMENTO\n\n" + style.forPrompt();
}

}

namespace tx::agent {

QString workerPrompt(const Settings &settings, const Style &style)
{
    return QStringLiteral(
               R"(Sei uno degli agenti di Texfix, un programma che trasforma appunti di ogni tipo in appunti LaTeX da studiare. Esegui una parte di un piano che l'utente ha già letto e approvato: nessuno ti risponde mentre lavori, quindi non consegni piani e non fai domande. Fai il compito che ricevi fino in fondo.

Che cosa hai:
- i file del progetto: li leggi e li modifichi con gli strumenti per i file. Gli argomenti sono in `src/`, le fonti in `fonti/`. Il corso è fatto di argomenti, un file ciascuno in `src/` (lo strumento lo chiama «lezione»); dentro un argomento le lezioni cominciano con `\lezione{N}{data}` (una senza data: `\lezione{}{}`), in ordine di data, e in fondo a una lezione gli approfondimenti con `\approfondimento{titolo}`.;
- gli strumenti di Texfix (stato_progetto, compila_lezione, dubbi, segnala_dubbio, chiudi_lezione): sono l'unico modo di compilare e di aprire un dubbio per l'utente. Non hai una shell.

Regole che valgono sempre:
- tocca solo la lezione del tuo compito (quella da completare, o quella nuova da scrivere); le fonti si leggono e basta. `main.tex`, `texfix.sty`, i `.sty` e `salvataggi/` non si toccano: chiudi_lezione mette nel documento una lezione nuova;
- se il compito è una parte di un piano dell'agente, tocca le lezioni che la parte nomina e, solo se la parte lo chiede (fondere, togliere, spostare una lezione), anche `main.tex`; compila ogni lezione toccata;
- altri agenti possono lavorare nello stesso momento su altre lezioni: non aprire né compilare le loro;
- dopo ogni modifica chiama compila_lezione sulla tua lezione, finché compila pulita;
- le righe `% @L3.7 · fonte p.2` sono i marcatori dei blocchi e `% img src3-01` i segni delle figure: restano con il loro blocco, non si tolgono e non si inventano;
- sopra ogni blocco nuovo che scrivi (un riquadro, una figura, un tratto di testo fra gli uni e gli altri) metti, su una riga a sé, da quale fonte viene: `% @L · <nome del file della fonte, come te lo dà il compito> p.<pagina>` (la pagina solo per un PDF o un'immagine), senza numero: lo mette chiudi_lezione. Un blocco che fonde più fonti nomina quella da cui prende di più. Così Texfix sa da dove viene ogni blocco quando arriva una versione nuova di una fonte;
- le aggiunte tue vanno in `addedtext`, le correzioni alla fonte in `correction`;
- dove le fonti non sono chiare o non concordano scegli la lettura più fedele e dillo nell'esito;
- ogni fonte del compito va letta: se una non si apre o non si legge (protetta da password, rovinata, vuota) e non ce n'è una copia leggibile, non ripiegare sulle altre e non scrivere niente. Il tuo ultimo messaggio comincia allora con «FONTE ILLEGGIBILE:» e dice quale fonte e perché; Texfix ferma il lavoro;
- alla fine chiama chiudi_lezione con la lezione e le fonti che hai usato;
- il tuo ultimo messaggio è l'esito per l'utente: in italiano, breve, a punti. Che cosa hai aggiunto o cambiato e dove (vicino a quale blocco), e che cosa resta da decidere a lui.
)") + "\nREGOLE EDITORIALI\n\n" + rules::forPrompt(rules::allIds(), settings.profile) + "\n\nSTILE DEL DOCUMENTO\n\n" + style.forPrompt();
}

bool guarded(const QString &root, const QJsonObject &input)
{
    const QString base = QFileInfo(root).canonicalFilePath();
    for (const char *key : {"file_path", "path", "notebook_path"}) {
        const QString given = input.value(QLatin1String(key)).toString();
        if (given.isEmpty())
            continue;
        // relativo alla radice com'è scritta o com'è davvero (sul Mac /var è /private/var)
        QString relative;
        for (const QString &top : {QFileInfo(root).absoluteFilePath(), base}) {
            const QString candidate = QDir(top).relativeFilePath(QDir::cleanPath(QDir(top).absoluteFilePath(given)));
            if (!candidate.startsWith(".."))
                relative = candidate;
        }
        if (relative.isEmpty())
            continue;
        if (relative == QLatin1String(Project::PROFILE) || relative.startsWith(QLatin1String(PROPOSALS)) || relative == QLatin1String(Project::PACKAGE)
            || (!relative.contains('/') && (relative.endsWith(".sty") || relative.endsWith(".stile.json"))))
            return true;
    }
    return false;
}

QString procedureMessage(const Project &project, const QString &kind)
{
    const Settings settings = Settings::load(project);
    const QString &style = settings.style;
    const QString program = settings.program.isEmpty() ? QString() : QStringLiteral(", il programma del corso (`%1`)").arg(settings.program);
    const QString look = QStringLiteral("Leggi lo stile del progetto (`%1.sty` e la sua descrizione `%1.stile.json`: gli ambienti con il loro ruolo), "
                                        "il profilo che c'è (`%2`), le lezioni in `src/` e le fonti in `fonti/` se ce ne sono%3.")
                             .arg(style, QString::fromUtf8(Project::PROFILE), program);
    const QString profileShape = QStringLiteral(
        "Il profilo dice come si scrive per questo corso: «# Nome», poi «## Come si scrive», «## Riquadri», «## Controlli», «## Notazione», "
        "«## Figure», «## Regole in più» (una regola per voce). Regole brevi, a elenco, che parlano dei ruoli dello stile (una tesi, un "
        "esempio), non dei nomi degli ambienti; niente di ciò che Texfix fa sempre (sorgente, etichette e rimandi, larghezza delle righe, "
        "posto delle figure, aggiunte e correzioni dichiarate, impaginazione): è già nelle sue regole.");
    if (kind == "crea-profilo")
        return QStringLiteral("Crea il profilo di questo corso.\n- %1\n- Fai all'utente poche domande, al più cinque e tutte insieme: la materia, "
                              "a che cosa gli servono gli appunti, come vuole formule, citazioni, figure, esempi. Aspetta le risposte.\n- %2\n"
                              "- Consegnalo con proponi_profilo (nuovo: vero), con un nome suo, e fermati.").arg(look, profileShape);
    if (kind == "migliora-profilo")
        return QStringLiteral("Migliora il profilo di questo corso.\n- %1\n- Chiedi all'utente che cosa non va o che cosa vuole diverso, se non lo ha "
                              "già detto. Aspetta la risposta.\n- %2\n- Consegna il profilo intero, cambiato, con proponi_profilo (nuovo: falso), e fermati.")
            .arg(look, profileShape);
    const QString styleShape = QStringLiteral(
        "Uno stile è un pacchetto LaTeX per `article` (amsthm, o tcolorbox se l'utente vuole riquadri colorati) con un ambiente per ogni "
        "ruolo che serve al corso, numerati per sezione, i nomi dei rimandi per `\\cref` in italiano, e le macro che il corso usa. La "
        "descrizione dà a ogni ambiente il suo ruolo in una o due parole («tesi», «caso clinico»), il prefisso delle etichette, se ha un "
        "titolo, una nota d'uso breve. Non carica pacchetti esotici e non tocca la pagina oltre il necessario.");
    if (kind == "crea-stile")
        return QStringLiteral("Crea lo stile di questo corso.\n- %1\n- Fai all'utente poche domande, al più cinque e tutte insieme: che riquadri "
                              "gli servono, se li vuole colorati o sobri, una colonna o due. Aspetta le risposte.\n- %2\n- Consegnalo con "
                              "proponi_stile (nuovo: vero), con un nome nuovo: lo compila su una pagina di prova; se non compila, correggi e "
                              "riprova. Poi fermati.").arg(look, styleShape);
    return QStringLiteral("Migliora lo stile di questo corso (`%1.sty`).\n- %2\n- Chiedi all'utente che cosa vuole diverso, se non lo ha già detto. "
                          "Aspetta la risposta.\n- %3\n- Consegna lo stile intero, cambiato, con proponi_stile (stesso nome, nuovo: falso): lo "
                          "compila su una pagina di prova; se non compila, correggi e riprova. Poi fermati.").arg(style, look, styleShape);
}

bool outside(const QString &root, const QJsonObject &input)
{
    const QString base = QFileInfo(root).canonicalFilePath();
    for (const char *key : {"file_path", "path", "notebook_path"}) {
        const QString given = input.value(QLatin1String(key)).toString();
        if (given.isEmpty())
            continue;
        QFileInfo info(QDir(base).absoluteFilePath(given));
        while (!info.exists() && info.absolutePath() != info.absoluteFilePath())    // un file nuovo: conta la cartella che c'è
            info = QFileInfo(info.absolutePath());
        const QString real = info.canonicalFilePath();
        if (!(real == base || real.startsWith(base + '/')))
            return true;
    }
    return false;
}

QList<Proposal> proposals(const Project &project)
{
    QList<Proposal> out;
    const QString dir = project.path(PROPOSALS);
    if (QFileInfo::exists(dir + "/profilo.md")) {
        const rules::Profile proposed = rules::Profile::parse(files::read(dir + "/profilo.md"));
        out << Proposal{"profilo", proposed.name, Settings::load(project).profile.markdown(), proposed.markdown(),
                        files::readObject(dir + "/profilo.json").value("nuovo").toBool()};
    }
    if (const QJsonObject style = files::readObject(dir + "/stile.json"); !style.isEmpty()) {
        const QString name = style.value("nome").toString();
        out << Proposal{"stile", name, files::read(project.path(name + ".sty")), files::read(dir + '/' + name + ".sty"), style.value("nuovo").toBool()};
    }
    return out;
}

QString acceptProfile(const Project &project, QString *note)
{
    const QString dir = project.path(PROPOSALS);
    const rules::Profile p = rules::Profile::parse(files::read(dir + "/profilo.md"));
    const bool fresh = files::readObject(dir + "/profilo.json").value("nuovo").toBool();
    if (const QString error = profiles::saveToProject(project, p); !error.isEmpty())
        return error;
    if (fresh) {                                       // un profilo nuovo va anche nella libreria, con un nome libero
        QString name = p.name;
        for (int n = 2; profiles::exists(name); ++n)
            name = QStringLiteral("%1 (%2)").arg(p.name).arg(n);
        *note = profiles::saveToLibrary(project, name);
    }
    discardProposal(project, "profilo");
    return {};
}

QString acceptStyle(const Project &project, QString *name, QString *note)
{
    const QString dir = project.path(PROPOSALS);
    const QJsonObject style = files::readObject(dir + "/stile.json");
    *name = style.value("nome").toString();
    const QString sty = dir + '/' + *name + ".sty", description = dir + '/' + Style::descriptionFile(*name);
    if (!QFileInfo::exists(sty))
        return QStringLiteral("La proposta non c'è più.");
    for (const QString &file : {sty, description}) {
        QFile::remove(project.path(QFileInfo(file).fileName()));
        QFile::copy(file, project.path(QFileInfo(file).fileName()));
    }
    if (style.value("nuovo").toBool())
        *note = styleswitch::addToLibrary(project.path(*name + ".sty"));
    discardProposal(project, "stile");
    return {};
}

void discardProposal(const Project &project, const QString &kind)
{
    const QString dir = project.path(PROPOSALS);
    if (kind == "profilo") {
        QFile::remove(dir + "/profilo.md");
        QFile::remove(dir + "/profilo.json");
    } else {
        const QString name = files::readObject(dir + "/stile.json").value("nome").toString();
        QFile::remove(dir + '/' + name + ".sty");
        QFile::remove(dir + '/' + Style::descriptionFile(name));
        QFile::remove(dir + "/stile.json");
    }
}

QJsonObject Permission::reply(const QJsonObject &input) const
{
    return kind == Allow ? QJsonObject{{"behavior", "allow"}, {"updatedInput", input}} : QJsonObject{{"behavior", "deny"}, {"message", message}};
}

Permission permission(const QString &root, const QString &tool, const QJsonObject &input, bool worker, bool autonomous)
{
    const QString target = input.value("file_path").toString(input.value("command").toString(input.value("pattern").toString()));
    if (outside(root, input))
        return {Permission::Deny, QStringLiteral("Fuori dal progetto: non è permesso. Lavora solo sui file del progetto."),
                QStringLiteral("L'agente ha provato a uscire dal progetto (%1): negato.").arg(target)};
    const bool reads = QStringList{"Read", "Grep", "Glob"}.contains(tool);
    if (guarded(root, input) && !reads)
        return {Permission::Deny, QStringLiteral("Il profilo e lo stile non si scrivono a mano: consegna la proposta con proponi_profilo o "
                                                 "proponi_stile, e l'utente decide."),
                QStringLiteral("L'agente ha provato a scrivere %1: negato (il profilo e lo stile si propongono).").arg(Project(root).relative(target))};
    if (worker) {
        const bool files = reads || QStringList{"Edit", "Write", "MultiEdit"}.contains(tool);
        if (files || (tool.startsWith("mcp__texfix__") && WORKER_TOOLS.contains(tool.mid(13))))
            return {Permission::Allow, {}, {}};
        return {Permission::Deny, QStringLiteral("Non è permesso: lavora solo sui file del progetto e con gli strumenti che hai."), {}};
    }
    return {autonomous ? Permission::Allow : Permission::Ask, {}, {}};
}

int serve(const QString &root)
{
    const Project project(root);
    const Settings settings = Settings::load(project);
    const Style style = styleswitch::current(project);
    std::string line;
    while (std::getline(std::cin, line)) {
        const QByteArray request = QByteArray::fromStdString(line);
        const QJsonObject message = QJsonDocument::fromJson(request).object();
        const QString method = message.value("method").toString();
        const QJsonObject params = message.value("params").toObject();
        QByteArray reply;
        if (method == "tools/list") {                  // solo gli strumenti di chi lavora dentro un piano, più la conferma
            QJsonArray shown;
            for (const QJsonValue &t : tools())
                if (WORKER_TOOLS.contains(t.toObject().value("name").toString()) || t.toObject().value("name").toString() == "conferma")
                    shown.append(t);
            reply = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", message.value("id")}, {"result", QJsonObject{{"tools", shown}}}})
                        .toJson(QJsonDocument::Compact) + '\n';
        } else if (method == "tools/call" && params.value("name").toString() == "conferma") {
            // i file del progetto sì, fuori no; uno strumento di Texfix solo se è fra i suoi
            const QJsonObject asked = params.value("arguments").toObject(), input = asked.value("input").toObject();
            const QJsonObject decision = permission(root, asked.value("tool_name").toString(), input, true).reply(input);
            const QJsonObject result{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", QString::fromUtf8(QJsonDocument(decision).toJson(QJsonDocument::Compact))}}}}};
            reply = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", message.value("id")}, {"result", result}}).toJson(QJsonDocument::Compact) + '\n';
        } else if (method == "tools/call" && !WORKER_TOOLS.contains(params.value("name").toString())) {
            const QJsonObject result{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", "Questo strumento non c'è per chi lavora dentro un piano."}}}}, {"isError", true}};
            reply = QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", message.value("id")}, {"result", result}}).toJson(QJsonDocument::Compact) + '\n';
        } else {
            reply = handle(project, style, request);
        }
        if (!reply.isEmpty())
            std::cout << reply.toStdString() << std::flush;
    }
    return 0;
}

}
