#include "core/Fix.h"
#include "core/Settings.h"
#include "core/Prompts.h"
#include "core/Blocks.h"

#include "core/Compiler.h"
#include "core/Figures.h"
#include "core/Files.h"
#include "core/Job.h"
#include "core/Rules.h"
#include "core/Snippets.h"
#include "core/Words.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <tuple>

using RE = QRegularExpression;

namespace tx::fix {

namespace {

// Una tabella (`tabular`) che tocca le righe first..last (da 0): dalla riga che la apre a quella che la chiude, la più
// vicina che comincia prima della fine; {-1, -1} se non c'è. TeX la dice come un disegno: una riga senza parole
std::pair<int, int> tableAround(const QStringList &lines, int first, int last)
{
    static const RE begin(R"(^\s*\\begin\{tabular\})");
    for (int i = qMin(int(lines.size()) - 1, last); i >= qMax(0, first - 12); --i) {
        if (!begin.match(lines[i]).hasMatch())
            continue;
        int depth = 0;
        for (int k = i; k < lines.size(); ++k) {
            depth += environmentBalance(uncommented(lines[k]), {"tabular"});
            if (depth <= 0)
                return k >= first ? std::pair{i, k} : std::pair{-1, -1};
        }
        return {-1, -1};
    }
    return {-1, -1};
}
struct Measure {
    int errors = 0, rows = 0;
    QList<Issue> issues;                               // quelli della lezione
    bool better(const Measure &than) const { return errors < than.errors || (errors == than.errors && rows < than.rows); }
};

Measure measure(const Project &project, const QString &file, JobControl *control, QString *failure = nullptr)
{
    const BuildResult built = Compiler::compileSync(project, file, control);
    if (failure)
        *failure = built.failure;
    Measure m;
    for (const Issue &issue : built.issues) {
        if (issue.kind == Issue::Error) {              // un errore conta anche se il log non sa di quale file è
            ++m.errors;
            m.issues << issue;
        } else if (issue.file == file) {
            ++m.rows;
            m.issues << issue;
        }
    }
    return m;
}

// Una riga di struttura che porta testo e comincia un paragrafo: `\item …`, `\paragraph{Titolo.} …` con il testo dopo.
// Nei paragrafi la si prende (un avviso su una voce d'elenco di una riga è un avviso su quella riga), ma non la si
// attraversa salendo: la voce prima è un altro paragrafo.
bool head(const QString &line)
{
    static const RE item(R"(^\s*\\item\b(\[[^\]]*\])?\s*\S)"), title(R"(^\s*\\(sub)?paragraph\*?\{.*\}\s*\S)");
    return item.match(line).hasMatch() || title.match(line).hasMatch();
}

// Un riquadro con il titolo, `\begin{remarkbox}[Titolo]`: il titolo è testo che va a capo e può restare troppo vuoto.
// Conta come testo solo quando l'avviso comincia lì.
bool titled(const QString &line)
{
    static const RE re(R"(^\s*\\begin\{[^}]+\}\[[^\]]*\p{L})", RE::UseUnicodePropertiesOption);
    return re.match(line).hasMatch();
}

// Il titolo di un paragrafo da solo sulla sua riga, `\paragraph{Titolo.}`: nel PDF sta in neretto all'inizio della prima
// riga del testo che segue, ed è suo.
bool runIn(const QString &line)
{
    static const RE re(R"(^\s*\\(sub)?paragraph\*?\{.*\}\s*(%.*)?$)");
    return re.match(line).hasMatch();
}

// La formula in display che contiene le righe first..last (da 1), dall'apertura alla chiusura; {0, 0} se non c'è.
std::pair<int, int> display(const QStringList &lines, int first, int last)
{
    static const RE open = snippets::displayEdge(true), close = snippets::displayEdge(false);
    first = qBound(1, first, int(lines.size()));
    last = qBound(first, last, int(lines.size()));
    int o = 0;
    for (int i = last; i >= qMax(1, last - 40) && !o; --i) {
        if (open.match(lines[i - 1]).hasMatch())
            o = i;
        else if (i < first && close.match(lines[i - 1]).hasMatch())
            break;                                     // una formula chiusa prima dell'avviso: l'avviso è fuori
    }
    if (!o)
        return {0, 0};
    for (int i = o; i <= qMin(int(lines.size()), o + 60); ++i) {
        const QString line = i == o ? lines[i - 1].mid(open.match(lines[i - 1]).capturedEnd()) : lines[i - 1];
        if (close.match(line).hasMatch())
            return i >= first ? std::pair<int, int>{o, i} : std::pair<int, int>{0, 0};
    }
    return {0, 0};
}

QString said(const Measure &m)
{
    return Compiler::said(m.errors, m.rows);
}

// Prova un testo nuovo per la lezione: resta se migliora, altrimenti torna quello di prima. what: che cosa prova, per
// chi guarda il lavoro (un passo che copre la sua compilazione).
bool attempt(const Project &project, const QString &file, const QString &text, Measure &current, JobControl *control, const QString &what)
{
    const QString path = project.path(file), before = files::read(path);
    if (text == before)
        return false;
    Step step(control, what, true);
    files::write(path, text);
    try {
        const Measure now = measure(project, file, control);
        if (now.better(current)) {
            step.done(QStringLiteral("migliora: %1 → %2").arg(said(current), said(now)));
            current = now;
            return true;
        }
        step.done(QStringLiteral("non migliora (%1): torna com'era").arg(said(now)));
    } catch (...) {
        files::write(path, before);                    // fermato a metà di una prova: la lezione torna com'era
        throw;
    }
    files::write(path, before);
    return false;
}


// Le sostituzioni esatte di una risposta: applicate solo se il testo vecchio c'è una volta sola e non tocca un marcatore.
QString applyReplacements(QString text, const QJsonArray &list)
{
    for (const QJsonValue &v : list) {
        const QString old = v.toObject().value("old").toString(), fresh = v.toObject().value("new").toString();
        if (old.isEmpty() || blocks::carriesMarks(old) || text.count(old) != 1)
            continue;
        text.replace(old, fresh);
    }
    return text;
}
}

std::pair<int, int> paragraph(const QStringList &allLines, int first, int last)
{
    // ciò che sta dentro una formula in display o un disegno non è testo: per questa ricerca vale come una riga vuota
    static const RE open = snippets::displayEdge(true, {"cases"}), close = snippets::displayEdge(false, {"cases"});
    QStringList lines = allLines;
    const QList<int> depth = snippets::drawingDepths(allLines);
    bool inside = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        QString &line = lines[i];
        const bool opens = open.match(line).hasMatch(), closes = close.match(line).hasMatch();
        if (inside || opens || depth[i] > 0 || depth[i + 1] > 0)
            line.clear();
        inside = (inside || opens) && !closes;
    }
    first = qBound(1, first, int(lines.size()));
    last = qBound(first, last, int(lines.size()));
    // pura struttura: una riga di struttura senza testo suo
    auto pure = [&](int i) { return blocks::endsParagraph(lines[i - 1]) && !head(lines[i - 1]); };
    int a = first, b = last;
    if (!titled(lines[a - 1]))
        while (a <= b && pure(a))                       // l'avviso può cominciare su una riga di struttura
            ++a;
    // il testo dopo una formula in display continua il paragrafo, e TeX lo fa cominciare alla riga che la chiude
    if (a > b && a <= lines.size() && close.match(allLines[b - 1]).hasMatch() && !pure(a))
        b = a;
    if (a > b)
        return {0, 0};
    for (int i = a + 1; i <= b; ++i)                    // TeX chiude il paragrafo alla voce dopo: lì finisce
        if (head(lines[i - 1]) || titled(lines[i - 1])) {
            b = i - 1;
            break;
        }
    while (b > a && pure(b))
        --b;
    if (!head(lines[a - 1]) && !titled(lines[a - 1])) {
        while (a > 1 && !blocks::endsParagraph(lines[a - 2]))
            --a;
        if (a > 1 && (head(lines[a - 2]) || runIn(lines[a - 2])))   // la riga della voce, o del titolo del paragrafo, è sua
            --a;
    }
    while (b < lines.size() && !blocks::endsParagraph(lines[b]))
        ++b;
    return {a, b};
}

Result lesson(const Project &project, const Settings &settings, Model &model, const QString &file, JobControl *control)
{
    Result result;
    const QString path = project.path(file);
    Measure current = measure(project, file, control, &result.failure);
    if (!result.failure.isEmpty())
        return result;
    result.errorsBefore = current.errors;
    result.rowsBefore = current.rows;
    auto log = [&](const QString &line) {
        if (control)
            control->log(QFileInfo(file).fileName() + ": " + line);
    };

    // prima, senza modello, i pacchetti che mancano: un ambiente o un comando comune usato senza la riga «% package:» (un
    // circuito, una tabella con \toprule) dà centinaia di errori che il modello non sistema nel testo
    if (current.errors > 0) {
        static const QRegularExpression environment(R"(Environment (\w+) undefined)"), command(R"(\\(toprule|midrule|bottomrule|cmidrule)\b)");
        QStringList lines = files::read(path).split('\n');
        const QStringList asked = Settings::packagesAsked(lines.join('\n'));
        QList<std::pair<QString, QRegularExpression>> missing;   // il pacchetto, e dove lo si usa la prima volta
        for (const Issue &issue : std::as_const(current.issues))
            if (const auto m = environment.match(issue.text); m.hasMatch())
                if (const QString package = Settings::packageFor(m.captured(1)); !package.isEmpty())
                    missing << std::pair{package, QRegularExpression("\\\\begin\\{" + m.captured(1) + "\\}")};
        if (const auto m = command.match(lines.join('\n')); m.hasMatch())
            missing << std::pair{Settings::packageFor(m.captured(1)), command};
        bool changed = false;
        QSet<QString> done;
        for (const auto &[package, use] : std::as_const(missing)) {
            if (asked.contains(package) || done.contains(package))
                continue;
            done.insert(package);
            for (int k = 0; k < lines.size(); ++k)
                if (use.match(lines[k]).hasMatch()) {
                    lines.insert(k, indentOf(lines[k]) + "% package: " + package);
                    changed = true;
                    break;
                }
        }
        if (changed && attempt(project, file, lines.join('\n'), current, control, QStringLiteral("Chiedo i pacchetti che mancano (%1)").arg(said(current))))
            log(QStringLiteral("errori rimasti %1").arg(current.errors));
    }

    // gli errori: il modello, due giri al più
    for (int round = 0; round < 2 && current.errors > 0; ++round) {
        const QStringList lines = files::read(path).split('\n');
        QStringList cards;
        for (const Issue &issue : std::as_const(current.issues)) {
            if (issue.kind != Issue::Error || cards.size() >= 8)
                continue;
            const int at = issue.file == file ? issue.line : 0;
            cards << QStringLiteral("Error: %1%2\n```latex\n%3\n```")
                         .arg(issue.text, at ? QStringLiteral(" (line %1)").arg(at) : QString(),
                              at ? lines.mid(qMax(0, at - 7), 13).join('\n') : lines.mid(0, 40).join('\n'));
        }
        try {
            const QJsonArray fixes = Model::json(model.ask(round ? "fix2" : "fix", prompts::fixErrors(), {cards.join("\n\n")}, QFileInfo(file).completeBaseName())).toArray();
            if (!attempt(project, file, applyReplacements(lines.join('\n'), fixes), current, control,
                         QStringLiteral("Provo le correzioni del modello (%1)").arg(said(current))))
                break;
            log(QStringLiteral("errori rimasti %1").arg(current.errors));
        } catch (const std::exception &) {
            rethrowStops();
            break;
        }
    }

    // le righe: prima i disegni più larghi della colonna, ridotti alla sua larghezza, tutti insieme in una compilazione
    // (uno per uno se insieme non migliora). Uno già ridotto (dall'impaginazione, o a mano) non si tocca
    if (current.errors == 0 && current.rows > 0) {
        static const RE wrap(R"(\\(resizebox|scalebox|adjustbox)(?![A-Za-z]))");
        const QStringList lines = files::read(path).split('\n');
        QList<std::pair<int, int>> spans;
        QHash<int, double> over;                       // di quanto sporge ogni disegno (dalla sua prima riga), in punti
        for (const Issue &issue : std::as_const(current.issues)) {
            if (issue.kind != Issue::WideLine || !issue.text.isEmpty())   // la riga di un disegno non ha parole nel log
                continue;
            // TeX dà la riga dove comincia o dove finisce il paragrafo del disegno: anche quella prima e quella dopo. Una
            // tabella troppo larga si riduce allo stesso modo
            auto span = figures::drawingAround(lines, issue.line - 1, issue.lastLine + 1);
            if (span.first < 0)
                span = tableAround(lines, issue.line - 1, issue.lastLine - 1);
            if (span.first < 0 || !lines[span.first].trimmed().startsWith("\\begin{")
                || !lines[span.second].trimmed().startsWith("\\end{") || wrap.match(lines[span.first]).hasMatch()
                || (span.first > 0 && wrap.match(lines[span.first - 1]).hasMatch()))
                continue;
            static const RE wide(R"(([\d.]+)pt too wide)");
            over[span.first] = qMax(over.value(span.first), wide.match(issue.amount).captured(1).toDouble());
            if (!spans.contains(span))
                spans << span;
        }
        auto fitted = [&](const QString &text, const QList<std::pair<int, int>> &which) {
            QStringList changed = text.split('\n');
            QList<std::pair<int, int>> bottomUp = which;   // dal basso: le righe aggiunte non spostano quelle sopra
            std::sort(bottomUp.begin(), bottomUp.end(), std::greater<>());
            for (const auto &[a, b] : std::as_const(bottomUp)) {
                const QStringList fitted = figures::fitToColumn(changed.mid(a, b - a + 1).join('\n'), indentOf(changed[a])).split('\n');
                changed = changed.mid(0, a) + fitted + changed.mid(b + 1);
            }
            return changed.join('\n');
        };
        const int before = current.rows;
        const QString what = QStringLiteral("Riduco alla larghezza della colonna %1");
        if (!spans.isEmpty() && !attempt(project, file, fitted(lines.join('\n'), spans), current, control,
                                         what.arg(words::plural(int(spans.size()), "disegno o tabella", "disegni o tabelle")))
            && spans.size() > 1) {
            std::sort(spans.begin(), spans.end(), std::greater<>());   // dal basso: quelli sopra restano dove sono
            for (const auto &span : std::as_const(spans))
                attempt(project, file, fitted(files::read(path), {span}), current, control,
                        what.arg(QStringLiteral("ciò che comincia alla riga %1").arg(span.first + 1)));
        }
        result.byMoves += before - current.rows;
        // ridotto a meno di tre quarti le scritte vengono piccole: si dice quali, da ridisegnare più stretti
        static const RE column(R"(TEXFIX pagina: .*colonna ([\d.]+)pt)");
        const double width = column.match(files::read(Compiler::pdfOf(project, file).chopped(4) + ".log")).captured(1).toDouble();
        const QStringList now = files::read(path).split('\n');
        QList<std::pair<int, int>> topDown = spans;
        std::sort(topDown.begin(), topDown.end());
        int shift = 0;                                 // ogni riduzione sopra aggiunge due righe (quella che apre, quella che chiude)
        for (const auto &[a, b] : std::as_const(topDown)) {
            const double scale = width > 0 ? width / (width + over.value(a)) : 1;
            const bool kept = a + shift < now.size() && now[a + shift].contains("larghezza della colonna");   // la riduzione è rimasta
            if (scale < 0.75 && kept)
                result.small << QStringLiteral("%1 riga %2 (%3%)").arg(QFileInfo(file).fileName()).arg(a + shift + 1).arg(qRound(scale * 100));
            if (kept)
                shift += 2;
        }
    }

    // le righe: poi le formule in display troppo larghe, spezzate a un segno di relazione o a un +
    if (current.errors == 0) {
        for (int pass = 0; pass < 12 && current.rows > 0; ++pass) {
            bool fixed = false;
            for (const Issue &issue : std::as_const(current.issues)) {
                if (issue.kind != Issue::WideLine)
                    continue;
                const QStringList lines = files::read(path).split('\n');
                // il display che tocca l'avviso: da \[ a \], su una riga o su più
                int open = -1, close = -1;
                for (int i = qMin(int(lines.size()), issue.lastLine + 1) - 1; i >= qMax(0, issue.line - 12) && open < 0; --i)
                    if (lines[i].contains("\\["))
                        open = i;
                for (int i = qMax(0, open); open >= 0 && i < lines.size() && i <= open + 14 && close < 0; ++i)
                    if (lines[i].contains("\\]"))
                        close = i;
                if (open < 0 || close < 0 || close < issue.line - 2)
                    continue;
                const QString before = lines[open].left(lines[open].indexOf("\\[")), after = lines[close].mid(lines[close].indexOf("\\]") + 2);
                const QString block = lines.mid(open, close - open + 1).join('\n');
                const qsizetype a = block.indexOf("\\[") + 2, b = block.lastIndexOf("\\]");
                if (!before.trimmed().isEmpty() || !after.trimmed().isEmpty() || b <= a)
                    continue;                          // un display in mezzo a una riga di testo: non si tocca
                const QString split = splitDisplay(block.mid(a, b - a));
                if (split.isEmpty())
                    continue;
                QStringList piece;
                for (const QString &row : split.split('\n'))
                    piece << before + row;
                const QStringList changed = lines.mid(0, open) + piece + lines.mid(close + 1);
                if (attempt(project, file, changed.join('\n'), current, control, QStringLiteral("Spezzo una formula troppo larga (riga %1)").arg(open + 1))) {
                    fixed = true;
                    ++result.byMoves;
                    break;
                }
            }
            if (!fixed)
                break;
        }
    }

    // le righe: prima spezzare il paragrafo a una fine di frase, misurando
    if (current.errors == 0) {
        for (int pass = 0; pass < 12 && current.rows > 0; ++pass) {
            bool fixed = false;
            for (const Issue &issue : std::as_const(current.issues)) {
                if (issue.kind == Issue::Error)
                    continue;
                const QStringList lines = files::read(path).split('\n');
                const auto [a, b] = paragraph(lines, issue.line, issue.lastLine);
                if (!a)
                    continue;
                static const RE sentenceEnd(R"((?<=[.;:!?])\s+(?=\p{Lu}))", RE::UseUnicodePropertiesOption);
                const QString indent = RE(R"(^\s*)").match(lines[a - 1]).captured(0);
                const QString text = lines.mid(a - 1, b - a + 1).join('\n');
                int tried = 0;
                for (auto it = sentenceEnd.globalMatch(text); it.hasNext() && tried < 4 && !fixed; ++tried) {
                    const auto m = it.next();
                    if (text.left(m.capturedStart()).count('$') % 2)   // dentro una formula non si spezza
                        continue;
                    if (titled(lines[a - 1]) && m.capturedStart() < lines[a - 1].size())
                        continue;                      // né nel titolo di un riquadro

                    const QString split = text.left(m.capturedStart()) + "\n\n" + indent + text.mid(m.capturedEnd());
                    const QStringList changed = lines.mid(0, a - 1) + split.split('\n') + lines.mid(b);
                    fixed = attempt(project, file, changed.join('\n'), current, control,
                                    QStringLiteral("Divido il paragrafo delle righe %1–%2 a una fine di frase").arg(a).arg(b));
                }
                if (fixed) {
                    ++result.byMoves;
                    break;                             // le righe sono cambiate: si riparte dagli avvisi nuovi
                }
            }
            if (!fixed)
                break;
        }
    }

    // poi il modello: il paragrafo riscritto in più varianti. Le righe di un paragrafo dipendono solo dal suo testo: in una
    // compilazione si prova una variante di ogni carta, e per ognuna resta la prima che lascia pulito il suo paragrafo. Al
    // secondo giro il modello vede che cosa TeX ha fatto delle varianti che non sono bastate (la riga che non riempiva)
    QHash<QString, QStringList> tried;                 // il testo vecchio di una carta → le varianti provate, con l'esito
    for (int round = 0; round < 2 && current.errors == 0 && current.rows > 0; ++round) {
        const QStringList lines = files::read(path).split('\n');
        QStringList cards;
        QList<std::pair<int, int>> seen;
        for (const Issue &issue : std::as_const(current.issues)) {
            if (issue.kind == Issue::Error || cards.size() >= 6)
                continue;
            auto span = paragraph(lines, issue.line, issue.lastLine);
            if (!span.first && issue.kind == Issue::WideLine)
                span = display(lines, issue.line, issue.lastLine);   // una formula troppo larga che non si è spezzata da sola
            if (!span.first || seen.contains(span))
                continue;
            seen << span;
            const QString src = lines.mid(span.first - 1, span.second - span.first + 1).join('\n');
            QString card = QStringLiteral("Card %1 (%2: %3)\nriga: %4\nsrc:\n```latex\n%5\n```")
                               .arg(cards.size() + 1).arg(issue.kind == Issue::WideLine ? "Overfull" : "Underfull", issue.amount, issue.text, src);
            for (auto it = tried.cbegin(); it != tried.cend(); ++it)
                if (src.contains(it.key().trimmed()))
                    card += "\nAlready tried for this card, and the line TeX still could not set in each:\n" + it.value().join('\n');
            cards << card;
        }
        if (cards.isEmpty())
            break;
        struct Proposal {
            QString old;
            QStringList variants;
            bool solved = false;
        };
        QList<Proposal> proposals;
        try {
            const QJsonArray answer = Model::json(model.ask(round ? "fix3" : "fix2", prompts::fixRows(settings), {cards.join("\n\n")},
                                                            QFileInfo(file).completeBaseName() + " righe")).toArray();
            const QString text = files::read(path);
            for (const QJsonValue &p : answer) {
                Proposal proposal{p.toObject().value("old").toString(), {}};
                for (const QJsonValue &v : p.toObject().value("new").toArray())
                    if (v.toString() != proposal.old && !v.toString().isEmpty())
                        proposal.variants << v.toString();
                // il testo vecchio una volta sola, senza marcatori né segni di figura
                if (!proposal.old.isEmpty() && !blocks::carriesMarks(proposal.old) && text.count(proposal.old) == 1 && !proposal.variants.isEmpty())
                    proposals << proposal;
            }
        } catch (const std::exception &) {
            rethrowStops();
            break;
        }
        const int before = current.rows;
        for (int k = 0; k < 6 && current.errors == 0 && current.rows > 0; ++k) {
            // la variante k di ogni carta ancora aperta, tutte insieme; dove cade ognuna (righe da 1)
            const QString text = files::read(path);
            QList<std::tuple<qsizetype, int, int>> placed;   // la carta, la prima e l'ultima riga della variante
            QList<std::pair<qsizetype, qsizetype>> order;    // dove sta il testo vecchio, la carta
            for (qsizetype c = 0; c < proposals.size(); ++c)
                if (!proposals[c].solved && k < proposals[c].variants.size() && text.count(proposals[c].old) == 1)
                    order << std::pair{text.indexOf(proposals[c].old), c};
            if (order.isEmpty())
                break;
            std::sort(order.begin(), order.end());
            auto compose = [&](const QSet<qsizetype> &which) {
                QString out;
                qsizetype at = 0;
                for (const auto &[start, c] : std::as_const(order)) {
                    out += text.mid(at, start - at);
                    const QString &piece = which.contains(c) ? proposals[c].variants[k] : proposals[c].old;
                    const int first = int(out.count('\n')) + 1;
                    out += piece;
                    if (which.contains(c))
                        placed << std::tuple{c, first, int(out.count('\n')) + 1};
                    at = start + proposals[c].old.size();
                }
                return out + text.mid(at);
            };
            QSet<qsizetype> all;
            for (const auto &[start, c] : std::as_const(order))
                all.insert(c);
            const QString trial = compose(all);
            const QList<std::tuple<qsizetype, int, int>> spans = placed;
            Measure now;
            {
                Step step(control, QStringLiteral("Provo %1 del modello").arg(words::plural(int(all.size()), "riscrittura", "riscritture")), true);
                files::write(path, trial);
                try {
                    now = measure(project, file, control);
                } catch (...) {
                    files::write(path, text);
                    throw;
                }
                files::write(path, text);
                step.done(said(now));
            }
            // un avviso è di una variante se il suo paragrafo comincia lì (o alla chiusura della formula appena prima,
            // dove TeX fa ricominciare il paragrafo dopo un display)
            const QStringList trialLines = trial.split('\n');
            static const RE closeDisplay = snippets::displayEdge(false);
            QSet<qsizetype> winners;
            bool unplaced = false;                     // un errore senza riga: non si sa di quale variante
            for (const Issue &issue : std::as_const(now.issues))
                unplaced = unplaced || (issue.kind == Issue::Error && issue.line == 0);
            for (const auto &[c, s, e] : spans) {
                QStringList left;
                for (const Issue &issue : std::as_const(now.issues))
                    if ((issue.line >= s && issue.line <= e)
                        || (issue.line == s - 1 && s > 1 && closeDisplay.match(trialLines[s - 2]).hasMatch()))
                        left << (issue.kind == Issue::Error ? QStringLiteral("error: %1").arg(issue.text)
                                                            : QStringLiteral("%1 (%2): %3").arg(issue.kind == Issue::WideLine ? "Overfull" : "Underfull", issue.amount, issue.text));
                if (left.isEmpty() && !unplaced)
                    winners.insert(c);
                else
                    tried[proposals[c].old] << QStringLiteral("- variant: %1\n  TeX: %2").arg(proposals[c].variants[k], left.isEmpty() ? QStringLiteral("an error") : left.join("; "));
            }
            if (winners.isEmpty())
                continue;
            for (qsizetype c : std::as_const(winners))
                proposals[c].solved = true;
            placed.clear();
            if (winners == all && now.better(current)) {   // la prova è già la lezione con le varianti buone
                files::write(path, trial);
                current = now;
            } else if (!attempt(project, file, compose(winners), current, control,
                                QStringLiteral("Tengo %1 del modello").arg(words::plural(int(winners.size()), "riscrittura", "riscritture")))) {
                for (qsizetype c : std::as_const(winners))
                    proposals[c].solved = false;
            }
        }
        result.byModel += before - current.rows;
    }
    result.errorsAfter = current.errors;
    result.rowsAfter = current.rows;
    log(QStringLiteral("errori %1 → %2, righe fuori misura %3 → %4").arg(result.errorsBefore).arg(result.errorsAfter).arg(result.rowsBefore).arg(result.rowsAfter));
    return result;
}

QList<Result> lessons(const Project &project, const Settings &settings, Model &model, const QStringList &files, JobControl *control,
                      const std::function<void(int, const Result &)> &done)
{
    std::vector<Result> out(files.size());             // ogni thread scrive solo la sua
    parallelFor(int(files.size()), [&](int i) {
        const Site here(files[i]);
        out[i] = lesson(project, settings, model, files[i], control);
        if (done)
            done(i, out[i]);
    });
    return QList<Result>(out.begin(), out.end());
}

}

namespace tx::fix {

QString splitDisplay(const QString &content)
{
    QString body = content.trimmed();
    if (body.isEmpty() || body.contains("\\begin{") || body.contains('&') || body.contains("\\\\") || body.contains("\\tag") || body.contains("\\label"))
        return {};
    QString tail;                                      // la punteggiatura in fondo resta in fondo
    while (!body.isEmpty() && QStringLiteral(".,;:").contains(body.back())) {
        tail.prepend(body.back());
        body.chop(1);
    }
    while (body.endsWith("\\,") || body.endsWith("\\;") || body.endsWith("\\ ") || body.endsWith(' ')) {
        tail.prepend(body.endsWith(' ') ? QString() : body.right(2));
        body.chop(body.endsWith(' ') ? 1 : 2);
    }
    // i punti fuori da graffe e parentesi: i segni di relazione, e i + e −
    static const QStringList relations{"\\leq", "\\geq", "\\le", "\\ge", "\\neq", "\\ne", "\\approx", "\\simeq", "\\sim", "\\equiv", "\\implies",
                                       "\\iff", "\\Rightarrow", "\\Leftrightarrow", "\\to", "\\propto"};
    QList<qsizetype> rel, plus;
    int depth = 0;
    for (qsizetype i = 0; i < body.size(); ++i) {
        const QChar c = body[i];
        if (c == '{' || c == '(' || c == '[')
            ++depth;
        else if (c == '}' || c == ')' || c == ']')
            --depth;
        else if (c == '\\') {
            const QStringView rest = QStringView(body).mid(i);
            if (rest.startsWith(QLatin1String("\\left"))) {
                ++depth;
                i += 5;                                // \left( : la parentesi non conta due volte
                continue;
            }
            if (rest.startsWith(QLatin1String("\\right"))) {
                --depth;
                i += 6;
                continue;
            }
            bool found = false;
            for (const QString &r : relations) {
                if (rest.startsWith(r) && !(i + r.size() < body.size() && body[i + r.size()].isLetter())) {
                    if (depth == 0 && i > 0)
                        rel << i;
                    i += r.size() - 1;
                    found = true;
                    break;
                }
            }
            if (!found)                                // un comando qualunque: si salta il suo nome
                while (i + 1 < body.size() && body[i + 1].isLetter())
                    ++i;
        } else if (depth == 0 && i > 0 && (c == '=' || c == '<' || c == '>')) {
            rel << i;
        } else if (depth == 0 && i > 0 && (c == '+' || c == '-')) {
            const QChar before = body[i - 1];          // un segno dopo un altro segno, o un apice, non è un punto in cui spezzare
            if (before != '^' && before != '_' && before != '=' && before != '{' && before != '(')
                plus << i;
        }
    }
    if (depth != 0)
        return {};
    if (rel.size() >= 2) {
        QStringList rows{body.left(rel[0]).trimmed() + " &" + body.mid(rel[0], rel[1] - rel[0]).trimmed()};
        for (qsizetype k = 1; k < rel.size(); ++k)
            rows << "&" + body.mid(rel[k], (k + 1 < rel.size() ? rel[k + 1] : body.size()) - rel[k]).trimmed();
        return "\\begin{align*}\n    " + rows.join(" \\\\\n    ") + tail + "\n\\end{align*}";
    }
    // una relazione sola (o nessuna): a capo al + o al − più vicino alla metà, dopo la relazione
    qsizetype best = -1;
    const qsizetype from = rel.isEmpty() ? 0 : rel[0];
    for (qsizetype p : plus)
        if (p > from + 1 && (best < 0 || qAbs(p - body.size() / 2) < qAbs(best - body.size() / 2)))
            best = p;
    if (best < 0)
        return {};
    return "\\begin{multline*}\n    " + body.left(best).trimmed() + " \\\\\n    " + body.mid(best).trimmed() + tail + "\n\\end{multline*}";
}

}
