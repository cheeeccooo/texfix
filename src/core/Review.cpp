#include "core/Review.h"
#include "core/Prompts.h"
#include "core/Words.h"
#include "core/Blocks.h"
#include "core/Sources.h"

#include "core/Convert.h"
#include "core/Figures.h"
#include "core/Files.h"
#include "core/Snippets.h"
#include "core/Layout.h"
#include "core/Model.h"
#include "core/Pages.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <cmath>

namespace tx::review {

namespace {
const char *const DECLARED = "salvataggi/correzioni.json";


QString hashOf(const QString &text)
{
    return files::footprint(text.simplified().toUtf8());
}

// La riga (da 1) in cui `excerpt` compare, se compare una volta sola; altrimenti 0.
int lineOnce(const QString &text, const QString &excerpt)
{
    if (excerpt.isEmpty())
        return 0;
    const qsizetype at = text.indexOf(excerpt);
    if (at < 0 || text.indexOf(excerpt, at + 1) >= 0)
        return 0;
    return int(text.left(at).count('\n')) + 1;
}

// I file dei dubbi che possono parlare di una lezione: il suo, e quelli rimasti senza la loro lezione (dopo «Riorganizza
// per argomenti» i dubbi seguono il passo: valgono per il file che lo contiene).
QStringList doubtFiles(const Project &project, const QString &lesson)
{
    QStringList out{project.path(Convert::doubtsFile(lesson))};
    for (const QFileInfo &f : QDir(project.path("salvataggi/dubbi")).entryInfoList({"*.json"}, QDir::Files, QDir::Name))
        if (!QFile::exists(project.path("src/" + f.completeBaseName() + ".tex")) && !out.contains(f.absoluteFilePath()))
            out << f.absoluteFilePath();
    return out;
}

// Cambia un dubbio nel suo file. `change` restituisce il perché se non si può.
QString edit(const Project &project, const QString &lesson, const QString &id, const std::function<QString(QJsonObject &, QString &)> &change)
{
  for (const QString &path : doubtFiles(project, lesson)) {
    QJsonObject root = files::readObject(path);
    QJsonArray all = root.value("dubbi").toArray();
    for (qsizetype i = 0; i < all.size(); ++i) {
        QJsonObject doubt = all[i].toObject();
        if (doubt.value("id").toString() != id)
            continue;
        QString text = files::read(project.path(lesson));
        const QString before = text;
        if (const QString error = change(doubt, text); !error.isEmpty())
            return error;
        if (text != before && !files::write(project.path(lesson), text))
            return QStringLiteral("Non riesco a scrivere la lezione.");
        all[i] = doubt;
        root["dubbi"] = all;
        return files::writeObject(path, root) ? QString() : QStringLiteral("Non riesco a salvare la decisione.");
    }
  }
    return QStringLiteral("Questo dubbio non c'è più.");
}
}

QList<Doubt> doubts(const Project &project, const QString &lesson)
{
    QList<Doubt> out;
    const QString text = files::read(project.path(lesson));
    QStringList lines;                                 // spezzato solo se serve
    QList<int> depth;
    const QSet<QString> &drawings = snippets::drawingEnvironments();
    const bool hasDrawing = std::any_of(drawings.cbegin(), drawings.cend(), [&](const QString &e) { return text.contains("\\begin{" + e + '}'); });
    const QString own = project.path(Convert::doubtsFile(lesson));
    for (const QString &path : doubtFiles(project, lesson))
      for (const QJsonValue &v : files::readObject(path).value("dubbi").toArray()) {
        const QJsonObject o = v.toObject();
        if (path != own && !text.contains(o.value("ora").toString(o.value("latex").toString())))
            continue;                              // un dubbio rimasto senza lezione: è di chi ha il suo passo
        Doubt d;
        d.id = o.value("id").toString();
        d.lesson = lesson;
        d.what = o.value("what").toString();
        d.latex = o.value("ora").toString(o.value("latex").toString());
        d.source = o.value("source").toString();
        d.page = o.value("page").toInt();
        d.near = o.value("vicina").toInt();
        for (const QJsonValue &r : o.value("readings").toArray())
            d.readings << Reading{r.toObject().value("text").toString(), r.toObject().value("latex").toString()};
        d.open = o.value("stato").toString("aperto") != "deciso";
        d.pending = o.value("stato").toString() == "da_confermare";
        d.why = o.value("perche").toString();
        d.chosen = o.value("scelta").toInt(-1);
        d.how = o.value("come").toString();
        d.line = lineOnce(text, d.latex);
        if (d.line > 0 && hasDrawing) {               // la profondità dei disegni, una volta per lezione
            if (depth.isEmpty()) {
                lines = text.split('\n');
                depth = snippets::drawingDepths(lines);
            }
            d.code = d.line < depth.size() && depth[d.line - 1] > 0;
        }
        if (d.code) {
            QStringList all;
            for (const Reading &r : std::as_const(d.readings))
                all << r.latex;
            d.parts = snippets::differing(all);
            // un valore («\\SI{47}{\\kilo\\ohm}», «2») si legge; un pezzo di disegno (coordinate, collegamenti) no
            const bool values = std::all_of(d.parts.cbegin(), d.parts.cend(), [](const QString &p) {
                return !p.isEmpty() && p.size() <= 40 && !p.contains(QLatin1String("--")) && !p.contains('(');
            });
            if (!values)
                d.parts.clear();
        }
        out << d;
    }
    return out;
}

QString flag(const Project &project, const QString &lesson, const QString &what, const QString &source, const QString &passage,
             const QString &kept, const QList<Reading> &others)
{
    const QString text = files::read(project.path(lesson));
    if (passage.trimmed().isEmpty() || !lineOnce(text, passage))
        return QStringLiteral("Il passo non compare una volta sola nella lezione: copialo esatto, abbastanza lungo da essere unico.");
    const QString path = project.path(Convert::doubtsFile(lesson));
    QJsonObject all = files::readObject(path);
    QJsonArray list = all.value("dubbi").toArray();
    for (const QJsonValue &v : std::as_const(list))           // lo stesso dubbio sullo stesso passo non si apre due volte
        if (v.toObject().value("latex").toString() == passage && v.toObject().value("what").toString() == what)
            return {};
    QJsonArray readings{QJsonObject{{"text", kept}, {"latex", passage}}};
    for (const Reading &r : others)
        readings.append(QJsonObject{{"text", r.text}, {"latex", r.latex}});
    QSet<QString> ids;
    for (const QJsonValue &v : std::as_const(list))
        ids.insert(v.toObject().value("id").toString());
    int n = int(list.size()) + 1;
    while (ids.contains(QStringLiteral("%1-d%2").arg(QFileInfo(lesson).completeBaseName()).arg(n)))
        ++n;
    list.append(QJsonObject{{"id", QStringLiteral("%1-d%2").arg(QFileInfo(lesson).completeBaseName()).arg(n)}, {"source", source}, {"page", 0},
                            {"what", what}, {"latex", passage}, {"readings", readings}});
    all["dubbi"] = list;
    QDir().mkpath(QFileInfo(path).path());
    return files::writeObject(path, all) ? QString() : QStringLiteral("Non riesco a scrivere il dubbio.");
}

QString choose(const Project &project, const QString &lesson, const QString &id, int reading)
{
    return edit(project, lesson, id, [&](QJsonObject &doubt, QString &text) -> QString {
        const QJsonArray readings = doubt.value("readings").toArray();
        if (reading < 0 || reading >= readings.size())
            return QStringLiteral("Questa lettura non c'è.");
        const QString now = doubt.value("ora").toString(doubt.value("latex").toString());
        const QString wanted = readings[reading].toObject().value("latex").toString();
        if (!wanted.isEmpty() && wanted != now) {
            if (!lineOnce(text, now))
                return QStringLiteral("Non trovo il passo nel testo una volta sola: correggilo a mano nella lezione.");
            text.replace(now, wanted);
            doubt["ora"] = wanted;
        }
        doubt["stato"] = "deciso";
        doubt["scelta"] = reading;
        doubt["come"] = reading == 0 ? "confermata" : "scelta";
        return {};
    });
}

QString reopen(const Project &project, const QString &lesson, const QString &id, bool revert)
{
    return edit(project, lesson, id, [&](QJsonObject &doubt, QString &text) -> QString {
        const QString now = doubt.value("ora").toString(), original = doubt.value("latex").toString();
        if (revert && !now.isEmpty() && now != original) {
            if (!lineOnce(text, now))
                return QStringLiteral("Non trovo più il passo nel testo: non posso rimetterlo com'era.");
            text.replace(now, original);
            doubt.remove("ora");
        }
        doubt["stato"] = "aperto";
        doubt.remove("scelta");
        doubt.remove("come");
        doubt.remove("perche");
        return {};
    });
}

namespace {
// Un'aggiunta o una correzione dichiarata nel testo: l'ambiente (1) e ciò che c'è dentro (2).
const QRegularExpression &declaredEnvironment()
{
    static const QRegularExpression env(R"(\\begin\{(addedtext|correction)\}(.*?)\\end\{\1\})", QRegularExpression::DotMatchesEverythingOption);
    return env;
}
}

int declaredIn(const QString &text)
{
    int n = 0;
    for (auto it = declaredEnvironment().globalMatch(text); it.hasNext(); it.next())
        ++n;
    return n;
}

QList<Declared> declared(const Project &project, const QString &lesson)
{
    const QRegularExpression &env = declaredEnvironment();
    QList<Declared> out;
    const QJsonObject saved = files::readObject(project.path(DECLARED));
    QJsonArray kept;                               // l'impronta è del contenuto: vale anche se il pezzo ha cambiato file
    for (const QJsonValue &list : saved.value("tenute").toObject())
        for (const QJsonValue &h : list.toArray())
            kept.append(h);
    const QString text = files::read(project.path(lesson));
    for (auto it = env.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        Declared d{lesson, m.captured(1), m.captured(2).simplified(), hashOf(m.captured(2)), int(text.left(m.capturedStart()).count('\n')) + 1, "aperta"};
        if (kept.contains(d.hash))
            d.state = "tenuta";
        out << d;
    }
    for (const QJsonValue &v : saved.value("tolte").toArray()) {
        const QJsonObject o = v.toObject();
        if (o.value("lezione").toString() == lesson)
            out << Declared{lesson, o.value("tipo").toString(), o.value("testo").toString(), o.value("impronta").toString(), 0, "tolta"};
    }
    return out;
}

void keep(const Project &project, const QString &lesson, const QString &hash, bool on)
{
    QJsonObject saved = files::readObject(project.path(DECLARED));
    QJsonObject kept = saved.value("tenute").toObject();
    for (const QString &other : kept.keys()) {     // tolta ovunque fosse segnata
        QJsonArray l = kept.value(other).toArray();
        for (qsizetype i = l.size() - 1; i >= 0; --i)
            if (l[i].toString() == hash)
                l.removeAt(i);
        kept[other] = l;
    }
    QJsonArray list = kept.value(lesson).toArray();
    for (qsizetype i = list.size() - 1; i >= 0; --i)
        if (list[i].toString() == hash)
            list.removeAt(i);
    if (on)
        list.append(hash);
    kept[lesson] = list;
    saved["tenute"] = kept;
    files::writeObject(project.path(DECLARED), saved);
}

void keepAll(const Project &project, const QString &lesson)
{
    for (const Declared &d : declared(project, lesson))
        if (d.state == "aperta")
            keep(project, lesson, d.hash);
}

QString drop(const Project &project, const QString &lesson, const QString &hash)
{
    for (const Declared &d : declared(project, lesson)) {
        if (d.hash != hash || d.line == 0)
            continue;
        QStringList lines = files::read(project.path(lesson)).split('\n');
        int first = d.line - 1, last = first;
        while (last < lines.size() && !lines[last].contains("\\end{" + d.kind + "}"))
            ++last;
        if (last >= lines.size() || !lines[first].trimmed().startsWith("\\begin{"))
            return QStringLiteral("Non riesco a togliere questo pezzo: toglilo a mano nella lezione.");
        while (first > 0 && blocks::markerOf(lines[first - 1]))                         // il suo marcatore se ne va con lui
            --first;
        const QString removed = lines.mid(first, last - first + 1).join('\n');
        const QString before = first > 0 ? lines[first - 1] : QString();
        lines.remove(first, last - first + 1);
        if (!files::write(project.path(lesson), lines.join('\n')))
            return QStringLiteral("Non riesco a scrivere la lezione.");
        QJsonObject saved = files::readObject(project.path(DECLARED));
        QJsonArray dropped = saved.value("tolte").toArray();
        dropped.append(QJsonObject{{"lezione", lesson}, {"tipo", d.kind}, {"impronta", hash}, {"testo", d.text}, {"righe", removed},
                                   {"dopo_riga", first}, {"dopo", before}});
        saved["tolte"] = dropped;
        files::writeObject(project.path(DECLARED), saved);
        keep(project, lesson, hash, false);
        return {};
    }
    return QStringLiteral("Questo pezzo non c'è più nella lezione.");
}

QString restore(const Project &project, const QString &lesson, const QString &hash)
{
    QJsonObject saved = files::readObject(project.path(DECLARED));
    QJsonArray dropped = saved.value("tolte").toArray();
    for (qsizetype i = 0; i < dropped.size(); ++i) {
        const QJsonObject o = dropped[i].toObject();
        if (o.value("lezione").toString() != lesson || o.value("impronta").toString() != hash)
            continue;
        QStringList lines = files::read(project.path(lesson)).split('\n');
        // dov'era: dopo la riga che lo precedeva, cercata vicino al posto di prima; se non c'è più, in fondo
        int at = qMin(o.value("dopo_riga").toInt(), int(lines.size()));
        const QString before = o.value("dopo").toString();
        if (at > 0 && lines.value(at - 1) != before) {
            const qsizetype found = lines.indexOf(before);
            at = before.trimmed().isEmpty() || found < 0 ? at : int(found) + 1;
        }
        const QStringList back = o.value("righe").toString().split('\n');
        for (qsizetype k = 0; k < back.size(); ++k)
            lines.insert(at + k, back[k]);
        if (!files::write(project.path(lesson), lines.join('\n')))
            return QStringLiteral("Non riesco a scrivere la lezione.");
        dropped.removeAt(i);
        saved["tolte"] = dropped;
        files::writeObject(project.path(DECLARED), saved);
        return {};
    }
    return QStringLiteral("Questo pezzo non è fra quelli tolti.");
}

Counts counts(const Project &project, const QString &lesson)
{
    Counts c;
    for (const Doubt &d : doubts(project, lesson))
        c.doubts += d.open;
    for (const Declared &d : declared(project, lesson))
        c.declared += d.state == "aperta";
    return c;
}

}

namespace tx::review {

namespace {
QString snapshotPath(const Project &project, const QString &id) { return project.path("salvataggi/dubbi/prima/" + id + ".tex"); }

// Le pagine di una fonte più vicine a un passo: quelle che hanno più parole sue, pesate per quanto sono rare nella fonte
// (una parola che sta in ogni pagina non dice niente). Le parole di almeno cinque lettere, fuori dai comandi LaTeX.
QList<int> closestPages(const QStringList &pages, const QString &passage, int count)
{
    static const QRegularExpression command(R"(\\[A-Za-z]+|%[^\n]*)"), word(R"(\p{L}{5,})", QRegularExpression::UseUnicodePropertiesOption);
    auto wordsOf = [](const QString &text) {
        QSet<QString> out;
        for (auto it = word.globalMatch(text); it.hasNext();)
            out.insert(it.next().captured(0).toLower());
        return out;
    };
    const QSet<QString> wanted = wordsOf(QString(passage).remove(command));
    QList<QSet<QString>> words;
    QHash<QString, int> frequency;                     // in quante pagine sta una parola del passo
    for (const QString &page : pages) {
        words << wordsOf(page);
        for (const QString &w : wanted)
            frequency[w] += words.last().contains(w);
    }
    QList<std::pair<double, int>> scored;
    for (qsizetype i = 0; i < words.size(); ++i) {
        double score = 0;
        for (const QString &w : wanted)
            if (words[i].contains(w))
                score += std::log(double(pages.size() + 1) / frequency.value(w));
        if (score > 0)
            scored << std::pair{-score, int(i)};
    }
    std::sort(scored.begin(), scored.end());
    QList<int> out;
    for (qsizetype i = 0; i < qMin<qsizetype>(count, scored.size()); ++i)
        out << scored[i].second;
    return out;
}
}

QString startCorrection(const Project &project, const QString &lesson, const QString &id)
{
    return edit(project, lesson, id, [&](QJsonObject &doubt, QString &text) -> QString {
        if (!files::write(snapshotPath(project, id), text))
            return QStringLiteral("Non riesco a ricordare com'era la lezione.");
        doubt["stato"] = "da_confermare";
        doubt["come"] = "corretta";
        doubt.remove("scelta");
        return {};
    });
}

Change change(const Project &project, const QString &lesson, const QString &id)
{
    Change out;
    bool ok = false;
    const QStringList before = files::read(snapshotPath(project, id), &ok).split('\n');
    if (!ok)
        return out;
    const QStringList after = files::read(project.path(lesson)).split('\n');
    // le righe che c'erano e non ci sono più, e quelle nuove, nell'ordine in cui stanno
    QHash<QString, int> balance;
    for (const QString &line : after)
        ++balance[line];
    for (const QString &line : before)
        if (--balance[line] < 0 && !line.trimmed().isEmpty())
            out.before << line.trimmed();
    balance.clear();
    for (const QString &line : before)
        ++balance[line];
    for (const QString &line : after)
        if (--balance[line] < 0 && !line.trimmed().isEmpty())
            out.after << line.trimmed();
    return out;
}

QString confirm(const Project &project, const QString &lesson, const QString &id)
{
    const QString error = edit(project, lesson, id, [&](QJsonObject &doubt, QString &) -> QString {
        if (doubt.value("stato").toString() != "da_confermare")
            return QStringLiteral("Questo dubbio non aspetta una conferma.");
        doubt["stato"] = "deciso";
        return {};
    });
    if (error.isEmpty())
        QFile::remove(snapshotPath(project, id));
    return error;
}

QString decide(const Project &project, const Settings &settings, Model &model, const QString &lesson, const QString &id)
{
    Doubt doubt;
    for (const Doubt &d : doubts(project, lesson))
        if (d.id == id)
            doubt = d;
    if (doubt.id.isEmpty())
        return QStringLiteral("Questo dubbio non c'è più.");
    // la fonte: la pagina in immagine, o il testo. Un dubbio senza pagina è su tutta la fonte (ciò che la sua versione
    // nuova non ha più): di un PDF le pagine più vicine al passo, in testo, senza disegnarle tutte
    QStringList parts;
    int near = 0;
    const QString found = sources::find(project, doubt.source);
    const QString source = found.isEmpty() ? QString() : project.path(found);
    if (!source.isEmpty() && doubt.page <= 0 && source.endsWith(".pdf", Qt::CaseInsensitive)) {
        const QStringList texts = Pages::pageTexts(source);
        const QList<int> best = closestPages(texts, doubt.latex + "\n" + doubt.what, 3);
        for (int p : best)
            parts << QStringLiteral("Page %1 of %2 (its text):\n%3").arg(p + 1).arg(doubt.source, texts[p].left(6000));
        near = best.isEmpty() ? 0 : best.first() + 1;
        if (best.isEmpty())
            parts << QStringLiteral("%1 has no text to read (a scan): decide from the passage alone, and say so.").arg(doubt.source);
    } else if (!source.isEmpty()) {
        try {
            const Pages pages = Pages::read(source, project.path("build/lavori/dubbi/" + doubt.source));
            if (pages.isText)
                parts << "SOURCE TEXT:\n" + pages.text.left(20000);
            else if (!pages.full.value(doubt.page - 1).isEmpty())
                parts << QStringLiteral("The page of the source:") << pages.full.value(doubt.page - 1);
        } catch (const std::exception &) {
        }
    }
    const QStringList lines = files::read(project.path(lesson)).split('\n');
    QStringList readings;
    for (int i = 0; i < doubt.readings.size(); ++i)
        readings << QStringLiteral("%1. %2 → `%3`").arg(i).arg(doubt.readings[i].text, doubt.readings[i].latex);
    parts << QStringLiteral("The doubt: %1\nAs written now: `%2`\nCandidate readings:\n%3\n\nThe LaTeX around it:\n```latex\n%4\n```")
                 .arg(doubt.what, doubt.latex, readings.join('\n'), lines.mid(qMax(0, doubt.line - 8), 16).join('\n'));
    const QString system = prompts::decide(settings);
    const QJsonObject answer = Model::json(model.ask("decide", system, parts, id)).toObject();
    const QString wanted = answer.value("latex").toString(), why = answer.value("why").toString().trimmed();
    if (wanted.isEmpty())
        return QStringLiteral("Il modello non ha saputo decidere.");
    return edit(project, lesson, id, [&](QJsonObject &o, QString &text) -> QString {
        const QString now = o.value("ora").toString(o.value("latex").toString());
        if (wanted != now) {
            if (!lineOnce(text, now))
                return QStringLiteral("Non trovo il passo nel testo una volta sola: va corretto a mano.");
            text.replace(now, wanted);
            o["ora"] = wanted;
        }
        o["stato"] = "da_confermare";              // la lettura è scritta, ma il dubbio aspetta la conferma
        o["come"] = "modello";
        o["perche"] = wanted == now ? QStringLiteral("Nessuna modifica. %1").arg(why) : why;
        if (near > 0)
            o["vicina"] = near;
        o.remove("scelta");
        return {};
    });
}


QList<Shown> shown(const Project &project, const Settings &settings, const QString &section, bool summary, const QString &only)
{
    QList<Shown> out;
    for (const Lesson &lesson : project.lessons()) {
        if (!only.isEmpty() && lesson.file != only)
            continue;
        Shown s;
        s.lesson = lesson;
        s.pieces = course::pieces(files::read(project.path(lesson.file)));
        if (section == "dubbi") {
            for (const Doubt &d : doubts(project, lesson.file)) {
                s.open += d.open;
                if (d.open || summary)
                    s.doubts << d;
            }
        } else {
            for (const Declared &d : declared(project, lesson.file)) {
                s.open += d.state == "aperta";
                if (d.state == "aperta" || summary)
                    s.declared << d;
            }
        }
        out << s;                                      // anche senza niente: chi mostra aggiunge gli avvisi della compilazione
    }
    return out;
}

Summary summarize(const Project &project, const Settings &settings, const QString &lesson, const QString &text, const QString &compiled,
                  const QString &said)
{
    Summary out;
    for (const Doubt &d : doubts(project, lesson)) {
        ++out.doubts;
        out.doubtsOpen += d.open;
    }
    for (const Declared &d : declared(project, lesson)) {
        ++out.declared;
        out.declaredOpen += d.state == "aperta";
    }
    out.figures = int(blocks::figuresIn(text).size());
    out.figuresOpen = figures::pending(project, lesson);
    out.moves = int(layout::moves(project, lesson).size());
    out.movesOpen = layout::toReview(project, lesson);
    out.paginate = compiled == "good" && layout::needed(project, lesson);
    using words::plural;
    // la compilazione, poi ciò che resta da rivedere
    if (compiled == "bad")
        out.status = QStringLiteral("Non compila") + (said.isEmpty() ? QString() : ": " + said) + '.';
    else if (compiled == "warn")
        out.status = QStringLiteral("Compila") + (said.isEmpty() ? QString() : ", con " + said) + '.';
    else if (compiled == "good")
        out.status = QStringLiteral("Compila senza problemi.");
    else
        out.status = QStringLiteral("Non ancora compilata.");
    {
        QStringList left;
        if (out.doubtsOpen)
            left << plural(out.doubtsOpen, "dubbio", "dubbi");
        if (out.declaredOpen)
            left << plural(out.declaredOpen, "aggiunta o correzione", "aggiunte o correzioni");
        if (out.figuresOpen)
            left << plural(out.figuresOpen, "figura", "figure");
        if (out.movesOpen)
            left << plural(out.movesOpen, "mossa di impaginazione", "mosse di impaginazione");
        if (!left.isEmpty())
            out.status += QStringLiteral(" Da rivedere: ") + left.join(", ") + '.';
        else if (compiled == "good")
            out.status += QStringLiteral(" Niente da rivedere.");
    }
    return out;
}

}
