#include "core/Concepts.h"
#include "core/Course.h"
#include "core/Words.h"
#include "core/Blocks.h"

#include "core/Files.h"
#include "core/NewLesson.h"
#include "core/Settings.h"
#include "core/Sources.h"
#include "core/TexSource.h"

#include <QDate>
#include <QLocale>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <atomic>
#include <future>

namespace tx::concepts {

namespace {
const char *const READ_PROMPT =
    R"(You read study material of a university course (usually in Italian): one lecture, one document or some pages. List its CONCEPTS: the units of content a student studies one at a time, such as a definition, a theorem with its proof, a derivation, a circuit with its analysis, a worked example, an exercise. Start from the sections of the material; split a section when it treats two different things, keep together what is one thing.
Only the content counts: ignore layout and style (spacing, colours, boxes, environments, macros, preamble, comments) and administrative notes.
Return only a JSON object:
{"concepts": [{"title": "<Italian, at most 8 words, plain words without formulas or symbols>", "what": "<Italian prose, one or two sentences, the way a good teacher would say it: what the passage explains or does and with what (the circuit, the result, the example); concise but natural, not telegraphic; a formula only when it is the point, in LaTeX between $...$>", "where": "<Italian: the section it belongs to>", "from": <first line, or page>, "to": <last line, or page>}]}
Concepts in reading order; every part of the material belongs to one of them.)";

const char *const UNITE_PROMPT =
    R"(You gather the concepts of several new sources of a university course (usually in Italian) into UNIFIED CONCEPTS. A concept is a unit of content (a definition, a derivation, a circuit with its analysis, an example, an exercise), with an id like A.4 (source A, concept 4) and, when known, the date the lecture explained it.
A unified concept is one thing a student studies: it gathers the versions of the same concept from different sources (the same definition, derivation, circuit, example), even with other words or another depth; not when one only uses or continues the other. Distinct concepts of one source stay distinct unified concepts.
For each unified concept: "name" (Italian, at most 8 words, plain words without formulas), "items" (the ids), "date" (GG/MM/AAAA: the day the course explained it, from its items' dates; the earliest when they differ; empty when none has a date), and only when its items come from more than one source: "note" (Italian prose, one or two natural sentences of at most 35 words: what each version has that the others lack, how they differ; a formula only when it is the point, in LaTeX between $...$) and "proposal": "one" when a single version is enough (the versions will be merged into one, with what each adds), "both" when they are really different treatments worth keeping side by side, "skip" when none is worth keeping.
Unified concepts in the order a student should read them; every concept id in exactly one of them. The ids are only for you: never write them in "note".
Return only a JSON object: {"units": [{"name": "...", "items": ["A.1", "B.3"], "date": "...", "note": "...", "proposal": "one"}]})";

const char *const MAP_PROMPT =
    R"(You place the new material of a university course. The course is made of UNITS (topics, one file each, whose lessons go by date) whose concepts have ids like L3.2; the new material has already been gathered into UNIFIED CONCEPTS with ids like U4, each with the date the lecture explained it when known.
1. "shared": every unified concept that the course already explains (the same definition, derivation, circuit, example), even with other words or another depth; not when one only uses or continues the other. For each: "name" (Italian, at most 8 words, plain words without formulas), "items" (the unified concept and the course concepts, at least two ids), "note" (Italian prose, one or two natural sentences of at most 35 words: what one version has that the other lacks, how they differ; not telegraphic, no lists of symbols; a formula only when it is the point, in LaTeX between $...$), "proposal": "one" when a single version is enough (then "keep": the id of the version whose place should host it, preferably the course's), "both" when they are really different treatments worth keeping, "skip" when the new version adds nothing.
2. "place": where every unified concept goes: into an existing unit ("into": its key, like "L3": it completes it) or into a new unit ("into": "new", with "title", Italian, at most 40 characters, and "after": the key of the unit it should follow, or "first", chosen so that the whole course reads in the most logical order, the order of THE COURSE PROGRAM when it is given; a new unit may follow another new one: "new:<its title>"). One entry per destination; unified concepts that belong together go in the same new unit even when they come from different sources; in reading order. Inside a unit the lessons go by date: a unified concept with a date goes in the lesson of its day. A unified concept without a date that only deepens a dated lesson of the same destination (a proof, an extension, an aside the course did not explain that day) goes also in "deepen": [{"unit": "<its id>", "of": "<GG/MM/AAAA of that lesson>"}]; one without a date that stands on its own stays a lesson without a date. "why": one natural Italian sentence, at most 18 words.
3. "skip": unified concepts with nothing to keep (title pages, indexes, administrative notes), with "why".
4. "order", only when another order of the units makes the course clearly more logical (prerequisites before what uses them, the order of THE COURSE PROGRAM when it is given): the whole sequence, existing keys like "L3" and new units as "new:<their title>". Leave it out when the order is already right; never move units only to move them.
5. NEW VERSIONS. A unified concept marked [from the NEW VERSION of «X»] comes from a source that replaces an old version of itself that the course already used: the course concepts marked [old version of «X»] were written from that old version, and the new version wins on content. When a course concept from the old version says the same thing, the unified concept goes in "skip" (why: it is already in the course, unchanged); when a course concept from the old version treats the same thing differently (corrected, extended, cut, reordered), it is "shared" with that course concept, "proposal": "update", "keep": the course id, and its "place" is that course unit; when it only matches other course concepts it is shared as usual; when it is new it is placed as usual. "gone": the course concepts marked as coming from an old version that the new version no longer contains at all, [{"concepts": [course ids], "why"}]; not the ones it only says differently.
Every unified concept is in exactly one entry of "place" or "skip"; a shared one too (its place is where it would go if kept).
The ids are only for you: never write them in "note" or "why" (name the material instead, like "l'argomento sui filtri" or "gli appunti del 20 ottobre").
Return only a JSON object: {"shared": [...], "place": [{"concepts": [ids], "into": "L3" | "new", "title": "...", "after": "...", "deepen": [{"unit": "U7", "of": "05/10/2026"}], "why": "..."}], "skip": [{"concepts": [ids], "why": "..."}], "order": ["L2", "new:...", "L1"], "gone": [{"concepts": [ids], "why": "..."}]})";

const char *const PROGRAM_PROMPT =
    R"(You read the program, index or outline of a university course (usually in Italian). List its topics in the order the course follows them: one entry per topic a student studies as one chapter, with its sub-items merged into it.
Return only a JSON object: {"topics": [{"title": "<Italian, at most 8 words, plain words without formulas>", "what": "<Italian, one short sentence: what it covers>"}]})";

QString hashOf(const QByteArray &bytes) { return QString::fromLatin1(files::sha1(bytes).left(16)); }

// La lettura, con o senza le date (la regola nuova cambia la domanda, e così la risposta tenuta).
QString readPrompt(bool dates)
{
    QString p = QString::fromUtf8(READ_PROMPT);
    if (dates)
        p.replace(QStringLiteral(R"("from": <first line, or page>)"),
                  QStringLiteral(R"("date": "<GG/MM/AAAA: the day the lecture explained it, when the material says it (a date at the top or before the passage, the day of the lecture); empty when it does not>", "from": <first line, or page>)"));
    return p;
}

// La risposta del modello, con gli id dati da Texfix in ordine.
Holder parse(Holder h, const QJsonObject &answer)
{
    int n = 0;
    for (const QJsonValue &v : answer.value("concepts").toArray()) {
        const QJsonObject c = v.toObject();
        if (c.value("title").toString().trimmed().isEmpty())
            continue;
        h.concepts << Concept{QStringLiteral("%1.%2").arg(h.key).arg(++n), c.value("title").toString().trimmed(), c.value("what").toString().trimmed(),
                              c.value("where").toString().trimmed(), c.value("from").toInt(), c.value("to").toInt(), c.value("date").toString().trimmed()};
    }
    if (h.concepts.isEmpty())
        h.failure = QStringLiteral("il modello non ha trovato concetti");
    return h;
}

// Chiede e tiene: la stessa domanda sullo stesso materiale non si ripaga.
QJsonObject askKept(const Project &project, Model &model, const QString &cacheKey, const QStringList &parts, const QString &tag, const QString &prompt)
{
    const QString cache = project.path("build/lavori/concetti/" + cacheKey + ".json");
    const QJsonObject kept = files::readObject(cache);
    if (!kept.value("concepts").toArray().isEmpty())
        return kept;
    QJsonObject answer;
    for (int attempt = 0; attempt < 2 && answer.value("concepts").toArray().isEmpty(); ++attempt) {
        const QString reply = model.ask("concepts", prompt, parts, tag);
        try {
            answer = Model::json(reply).toObject();
        } catch (const std::exception &) {
            answer = {};
        }
    }
    if (!answer.value("concepts").toArray().isEmpty())
        files::writeObject(cache, answer);
    return answer;
}
}

QString textOf(const Project &project, const QString &source)
{
    const texsource::Ref ref = texsource::parseSpec(source);
    const QString path = project.path(ref.path), kind = Pages::kindOf(ref.path);
    if (kind == "tex") {
        const QString document = files::read(path);
        return ref.date.isValid() ? texsource::workerText(document, ref.date, ref.nth) : texsource::body(document);
    }
    if (kind == "testo")
        return Pages::read(path, project.path("build/lavori/concetti/testi"), project.root()).text;
    return {};
}

QString extract(const QString &text, const QList<std::pair<int, int>> &ranges)
{
    const QStringList lines = text.split('\n');
    const int n = int(lines.size());
    int run = 0, longest = 0, runs = 0;                // la corsa più lunga di righe senza una vuota, e quante sono
    for (const QString &line : lines) {
        if (line.trimmed().isEmpty()) {
            run = 0;
        } else if (++run == 1) {
            ++runs;
        }
        longest = qMax(longest, run);
    }
    const bool paragraphs = runs > 1 && longest <= PARAGRAPH_LINES;   // un blocco solo: nessun paragrafo
    QList<bool> take(n, false);
    for (auto [from, to] : ranges) {
        if (from <= 0 || to <= 0) {                    // dove sta non si sa: tutto
            take.fill(true);
            break;
        }
        int a = qBound(1, from, n) - 1, b = qBound(a + 1, to, n) - 1;
        while (a < b && lines[a].trimmed().isEmpty())  // le righe vuote ai bordi non sono del concetto
            ++a;
        while (b > a && lines[b].trimmed().isEmpty())
            --b;
        if (lines[a].trimmed().isEmpty())              // solo righe vuote: niente
            continue;
        while (paragraphs && a > 0 && !lines[a - 1].trimmed().isEmpty())
            --a;                                       // dall'inizio del paragrafo
        while (paragraphs && b + 1 < n && !lines[b].trimmed().isEmpty() && !lines[b + 1].trimmed().isEmpty())
            ++b;                                       // fino alla sua fine
        for (int i = a; i <= b; ++i)
            take[i] = true;
    }
    QStringList out;
    bool gap = false;
    for (int i = 0; i < n; ++i) {
        if (take[i]) {
            if (gap && !out.isEmpty())
                out << QString();
            out << lines[i];
            gap = false;
        } else {
            gap = true;
        }
    }
    return out.join('\n');
}

Holder fromText(const Project &project, Model &model, const QString &key, const QString &name, const QString &source, const QString &text, bool course,
                bool dates, const QString &date)
{
    QStringList numbered;
    const QStringList lines = text.split('\n');
    for (qsizetype i = 0; i < lines.size(); ++i)
        numbered << QStringLiteral("%1| %2").arg(i + 1, 4).arg(lines[i]);
    const bool dated = dates && !course;               // del corso le date le dicono già i \lezione
    const QString prompt = readPrompt(dated);
    const QString body = QStringLiteral("MATERIAL «%1»%4 (%2 lines, numbered)\n%3").arg(name).arg(lines.size()).arg(numbered.join('\n'),
                                        dated && !date.isEmpty() ? QStringLiteral(", the lecture of %1").arg(date) : QString());
    Holder h = parse(Holder{key, name, source, course, {}, {}}, askKept(project, model, hashOf(prompt.toUtf8() + body.toUtf8()), {body}, key, prompt));
    for (Concept &c : h.concepts)                      // la data che si sa già vale dove il modello non ne dice un'altra
        if (dated && c.date.isEmpty())
            c.date = date;
    return h;
}

Holder fromPages(const Project &project, Model &model, const QString &key, const QString &name, const QString &source, const Pages &pages,
                 bool dates)
{
    QStringList parts;
    const QString prompt = readPrompt(dates);
    QByteArray seen = prompt.toUtf8();
    for (int p = 0; p < pages.count(); ++p) {
        parts << QStringLiteral("P%1").arg(p + 1) << pages.full.value(p);
        QFile f(pages.full.value(p));
        if (f.open(QIODevice::ReadOnly))
            seen += f.readAll();
    }
    parts << QStringLiteral("MATERIAL «%1»: %2 pages; \"from\" and \"to\" are pages.").arg(name).arg(pages.count());
    return parse(Holder{key, name, source, false, {}, {}}, askKept(project, model, hashOf(seen), parts, key, prompt));
}

QStringList program(const Project &project, Model &model)
{
    const QString file = Settings::load(project).program;
    if (file.isEmpty() || !QFileInfo::exists(project.path(file)))
        return {};
    QStringList parts;
    QByteArray seen = PROGRAM_PROMPT;
    const QString kind = Pages::kindOf(file), path = project.path(file);
    try {
        if (kind == "tex" || kind == "testo") {
            const QString text = kind == "tex" ? texsource::body(files::read(path))
                                               : Pages::read(path, project.path("build/lavori/concetti/programma"), project.root()).text;
            parts << "THE PROGRAM\n" + text;
            seen += text.toUtf8();
        } else if (kind == "pagine") {
            const Pages pages = Pages::read(path, project.path("build/lavori/concetti/programma"));
            for (int p = 0; p < pages.count(); ++p) {
                parts << QStringLiteral("P%1").arg(p + 1) << pages.full.value(p);
                QFile f(pages.full.value(p));
                if (f.open(QIODevice::ReadOnly))
                    seen += f.readAll();
            }
        } else {
            return {};
        }
    } catch (const std::runtime_error &) {           // un programma che non si legge: si va avanti senza
        return {};
    }
    const QString cache = project.path("build/lavori/concetti/programma-" + hashOf(seen) + ".json");
    QJsonObject answer = files::readObject(cache);
    if (answer.value("topics").toArray().isEmpty()) {
        try {
            answer = Model::json(model.ask("program", QString::fromUtf8(PROGRAM_PROMPT), parts, "programma")).toObject();
        } catch (const LimitReached &) {
            throw;
        } catch (const Stopped &) {
            throw;
        } catch (const std::exception &) {
            answer = {};
        }
        if (!answer.value("topics").toArray().isEmpty())
            files::writeObject(cache, answer);
    }
    QStringList out;
    for (const QJsonValue &v : answer.value("topics").toArray()) {
        const QJsonObject t = v.toObject();
        if (!t.value("title").toString().trimmed().isEmpty())
            out << QStringLiteral("%1. %2: %3").arg(out.size() + 1).arg(t.value("title").toString().trimmed(), t.value("what").toString().trimmed());
    }
    return out;
}

QJsonObject Unit::toJson() const
{
    QJsonObject out{{"id", id}, {"name", name}, {"items", QJsonArray::fromStringList(items)}, {"date", date}, {"note", note}, {"proposal", proposal}};
    if (!dateFrom.isEmpty())
        out["date_from"] = dateFrom;
    return out;
}

void inferDates(QList<Unit> &units, const QList<Holder> &fresh)
{
    auto holderOf = [](const QString &item) { return item.section('.', 0, 0); };
    for (const Holder &h : fresh) {
        if (h.concepts.isEmpty() || std::any_of(h.concepts.begin(), h.concepts.end(), [](const Concept &c) { return !c.date.isEmpty(); }))
            continue;                                  // dice le sue date (o non ha concetti): niente da dedurre
        QHash<QString, int> days;
        int joined = 0;
        for (const Unit &u : std::as_const(units)) {
            const bool mine = std::any_of(u.items.begin(), u.items.end(), [&](const QString &i) { return holderOf(i) == h.key; });
            const bool others = std::any_of(u.items.begin(), u.items.end(), [&](const QString &i) { return holderOf(i) != h.key; });
            if (!mine || !others)
                continue;
            ++joined;
            if (!u.date.isEmpty())
                ++days[u.date];
        }
        if (2 * joined < h.concepts.size() || days.isEmpty())
            continue;
        const auto best = std::max_element(days.begin(), days.end());
        if (best.value() * 5 < joined * 4)
            continue;                                  // giorni diversi: la fonte non è di uno solo
        for (Unit &u : units)
            if (u.date.isEmpty() && !u.items.isEmpty()
                && std::all_of(u.items.begin(), u.items.end(), [&](const QString &i) { return holderOf(i) == h.key; })) {
                u.date = best.key();
                u.dateFrom = h.name;
            }
    }
}

QList<Unit> unite(const Project &project, Model &model, const QList<Holder> &fresh, QString *failure, const QString &previous)
{
    QList<Unit> out;
    int n = 0;
    QHash<QString, QString> dateOf;
    QSet<QString> ids;
    for (const Holder &h : fresh)
        for (const Concept &c : h.concepts) {
            dateOf.insert(c.id, c.date);
            ids.insert(c.id);
        }
    if (fresh.size() < 2) {                            // una fonte sola: un'unità per concetto, senza modello
        for (const Holder &h : fresh)
            for (const Concept &c : h.concepts)
                out << Unit{QStringLiteral("U%1").arg(++n), c.title, {c.id}, c.date, {}, {}};
        return out;
    }
    QStringList request{"THE NEW SOURCES"};
    for (const Holder &h : fresh) {
        request << QStringLiteral("SOURCE %1: %2").arg(h.key, h.name);
        for (const Concept &c : h.concepts)
            request << QStringLiteral("- %1 %2: %3%4").arg(c.id, c.title, c.what, c.date.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(c.date));
    }
    auto holderOf = [](const QString &id) { return id.section('.', 0, 0); };
    auto check = [&](const QJsonObject &answer) -> QString {
        QHash<QString, int> seen;
        for (const QJsonValue &u : answer.value("units").toArray())
            for (const QJsonValue &id : u.toObject().value("items").toArray())
                ++seen[id.toString()];
        QStringList wrong;
        for (const QString &id : std::as_const(ids))
            if (seen.value(id) != 1)
                wrong << id;
        for (auto it = seen.begin(); it != seen.end(); ++it)
            if (!ids.contains(it.key()))
                wrong << it.key();
        return wrong.isEmpty() ? QString() : QStringLiteral("these ids are missing, repeated or unknown: %1").arg(wrong.join(", "));
    };
    // tenuta: le stesse fonti con le stesse decisioni non si richiedono
    const QString cache = project.path("build/lavori/concetti/uniti-" + hashOf((QString::fromUtf8(UNITE_PROMPT) + request.join('\n') + previous).toUtf8()) + ".json");
    QJsonObject answer = files::readObject(cache);
    QString problem = answer.isEmpty() ? QStringLiteral("-") : check(answer);
    for (int attempt = 0; attempt < 2 && !problem.isEmpty(); ++attempt) {
        QStringList parts{request.join('\n')};
        if (!previous.isEmpty())
            parts << "YOUR PREVIOUS UNIFIED CONCEPTS, WITH THE USER'S DECISIONS AND INSTRUCTIONS (they win over your own reading; what they do not mention stays as before)\n" + previous;
        if (problem != "-")
            parts << QStringLiteral("Your previous answer did not hold: %1. Answer again, with every concept id in exactly one unified concept.").arg(problem);
        try {
            answer = Model::json(model.ask("map", QString::fromUtf8(UNITE_PROMPT), parts, "concetti uniti")).toObject();
        } catch (const LimitReached &) {
            throw;
        } catch (const Stopped &) {                    // anche LimitPause
            throw;
        } catch (const std::exception &) {
            answer = {};
        }
        problem = answer.isEmpty() ? QStringLiteral("not a JSON object") : check(answer);
    }
    if (!problem.isEmpty()) {
        if (failure)
            *failure = QStringLiteral("i concetti delle fonti, messi insieme, non tornano (%1)").arg(problem);
        return {};
    }
    files::writeObject(cache, answer);
    for (const QJsonValue &v : answer.value("units").toArray()) {
        const QJsonObject u = v.toObject();
        Unit unit{QStringLiteral("U%1").arg(++n), u.value("name").toString().trimmed(), {}, u.value("date").toString().trimmed(), {}, {}};
        QSet<QString> from;
        for (const QJsonValue &id : u.value("items").toArray()) {
            unit.items << id.toString();
            from.insert(holderOf(id.toString()));
        }
        if (unit.date.isEmpty())                       // la data più antica delle sue parti, se il modello non la dice
            for (const QString &id : std::as_const(unit.items)) {
                const QDate d = course::dateOf(dateOf.value(id));
                if (d.isValid() && (unit.date.isEmpty() || d < course::dateOf(unit.date)))
                    unit.date = dateOf.value(id);
            }
        if (from.size() > 1) {                         // versioni di fonti diverse: che cosa le distingue, e che cosa farne
            unit.note = u.value("note").toString().trimmed();
            unit.proposal = QStringList{"one", "both", "skip"}.contains(u.value("proposal").toString()) ? u.value("proposal").toString() : QStringLiteral("one");
        }
        if (unit.name.isEmpty())
            unit.name = unit.items.value(0);
        out << unit;
    }
    return out;
}

QJsonObject map(Model &model, const QList<Holder> &course, const QList<Holder> &fresh, const QList<Unit> &units, QString *failure,
                const QString &previous, const QStringList &program, const QHash<QString, QString> &oldOf, const QHash<QString, QString> &versionOf)
{
    QStringList request;
    if (!program.isEmpty())
        request << "THE COURSE PROGRAM (the order the course follows)" << program << QString();
    request << QStringLiteral("THE COURSE, BY TOPICS");
    for (const Holder &h : course) {
        request << QStringLiteral("UNIT %1: %2").arg(h.key, h.name);
        for (const Concept &c : h.concepts)
            request << QStringLiteral("- %1 %2: %3").arg(c.id, c.title, c.what)
                           + (oldOf.contains(c.id) ? QStringLiteral(" [old version of «%1»]").arg(oldOf.value(c.id)) : QString());
    }
    if (course.isEmpty())
        request << "(no units yet)";
    // i concetti uniti, con ciò che dicono le loro parti e da quali fonti vengono
    QHash<QString, Concept> conceptOf;
    QHash<QString, QString> sourceName, sourceKey;
    for (const Holder &h : fresh) {
        sourceName.insert(h.key, h.name);
        for (const Concept &c : h.concepts) {
            conceptOf.insert(c.id, c);
            sourceKey.insert(c.id, h.key);
        }
    }
    bool dated = false;
    for (const Unit &u : units)
        dated = dated || !u.date.isEmpty();
    request << QString() << QStringLiteral("THE NEW MATERIAL, AS UNIFIED CONCEPTS%1").arg(dated ? QString() : QStringLiteral(" (no dates: leave \"deepen\" out)"));
    QSet<QString> fresh_ids, all_ids;
    for (const Holder &h : course)
        for (const Concept &c : h.concepts)
            all_ids.insert(c.id);
    for (const Unit &u : units) {
        QStringList whats, from, versions;
        for (const QString &id : u.items) {
            if (!conceptOf.value(id).what.isEmpty() && whats.size() < 2)
                whats << conceptOf.value(id).what;
            const QString key = sourceKey.value(id);
            if (!from.contains(sourceName.value(key)))
                from << sourceName.value(key);
            if (versionOf.contains(key) && !versions.contains(versionOf.value(key)))
                versions << versionOf.value(key);
        }
        request << QStringLiteral("- %1 %2%3: %4 (from %5)").arg(u.id, u.name, u.date.isEmpty() ? QString() : QStringLiteral(" [%1]").arg(u.date),
                                                              whats.join(" "), from.join(", "))
                       + (versions.isEmpty() ? QString() : QStringLiteral(" [from the NEW VERSION of «%1», which the course already used]").arg(versions.join("», «")));
        fresh_ids.insert(u.id);
        all_ids.insert(u.id);
    }
    // la risposta torna se ogni concetto unito ha un posto solo, e gli id esistono; altrimenti si chiede di nuovo, dicendo che cosa
    auto check = [&](const QJsonObject &answer) -> QString {
        QHash<QString, int> placed;
        for (const char *part : {"place", "skip"})
            for (const QJsonValue &e : answer.value(part).toArray())
                for (const QJsonValue &id : e.toObject().value("concepts").toArray())
                    ++placed[id.toString()];
        QStringList wrong;
        for (const QString &id : std::as_const(fresh_ids))
            if (placed.value(id) != 1)
                wrong << id;
        for (const QJsonValue &s : answer.value("shared").toArray())
            for (const QJsonValue &id : s.toObject().value("items").toArray())
                if (!all_ids.contains(id.toString()))
                    wrong << id.toString();
        if (answer.value("place").toArray().isEmpty() && !fresh_ids.isEmpty())
            return QStringLiteral("no place");
        return wrong.isEmpty() ? QString() : QStringLiteral("these ids are missing, repeated or unknown: %1").arg(wrong.join(", "));
    };
    QJsonObject answer;
    QString problem;
    for (int attempt = 0; attempt < 2; ++attempt) {
        QStringList parts{request.join('\n')};
        if (!previous.isEmpty())
            parts << "YOUR PREVIOUS MAP, WITH THE USER'S DECISIONS AND INSTRUCTIONS (they win over your own reading; what they do not mention stays as before)\n" + previous;
        if (!problem.isEmpty())
            parts << QStringLiteral("Your previous answer did not hold: %1. Answer again, with every unified concept in exactly one entry of place or skip.").arg(problem);
        const QString reply = model.ask("map", QString::fromUtf8(MAP_PROMPT), parts, "mappa");
        try {
            answer = Model::json(reply).toObject();
        } catch (const std::exception &) {
            answer = {};
        }
        problem = answer.isEmpty() ? QStringLiteral("not a JSON object") : check(answer);
        if (problem.isEmpty())
            return answer;
    }
    if (failure)
        *failure = QStringLiteral("la mappa dei concetti non torna (%1)").arg(problem);
    return answer;
}

QJsonObject Survey::toJson() const
{
    auto holders = [](const QList<Holder> &list) {
        QJsonArray out;
        for (const Holder &h : list) {
            QJsonArray concepts;
            for (const Concept &c : h.concepts)
                concepts.append(QJsonObject{{"id", c.id}, {"title", c.title}, {"what", c.what}, {"where", c.where}, {"from", c.from}, {"to", c.to}, {"date", c.date}});
            out.append(QJsonObject{{"key", h.key}, {"name", h.name}, {"source", h.source}, {"concepts", concepts}, {"failure", h.failure}});
        }
        return out;
    };
    QJsonObject unreadJson;
    for (auto it = unread.begin(); it != unread.end(); ++it)
        unreadJson.insert(it.key(), it.value());
    QJsonArray unitsJson;
    for (const Unit &u : units)
        unitsJson.append(u.toJson());
    return QJsonObject{{"course", holders(course)}, {"fresh", holders(fresh)}, {"units", unitsJson}, {"known", QJsonArray::fromStringList(known)},
                       {"map", map}, {"failure", failure}, {"unread", unreadJson}, {"cost", cost}};
}

Survey survey(const Project &project, const QString &quality, const QStringList &files, JobControl *control, const QString &previous,
              const QHash<QString, QString> &versions, const QString &previousUnits, bool dates)
{
    Survey out;
    Model model(quality, project.root(), control);
    // che cosa leggere: le lezioni del corso, e di ogni fonte ciò che il corso non contiene già tale e quale
    struct Job {
        QString key, name, source, text;
        Pages pages;
        bool course = false, isPages = false;
        QString date;                                  // la data che si sa già (una lezione di un .tex)
    };
    QList<Job> jobs;
    QHash<QString, QString> lessonName;
    const QList<Lesson> lessons = project.lessons();
    for (qsizetype i = 0; i < lessons.size(); ++i) {
        const QString key = QStringLiteral("L%1").arg(i + 1);
        const QString name = QStringLiteral("Argomento %1 · %2").arg(i + 1).arg(lessons[i].title);
        lessonName.insert(lessons[i].file, name);
        jobs << Job{key, name, lessons[i].file, files::read(project.path(lessons[i].file)), {}, true, false};
    }
    int letter = 0;
    auto nextKey = [&] {
        QString key;
        for (int n = letter++; ; n = n / 26 - 1) {
            key.prepend(QChar('A' + n % 26));
            if (n < 26)
                break;
        }
        return key;
    };
    for (const QString &file : files) {
        const QString path = project.path(file), base = QFileInfo(file).completeBaseName(), kind = Pages::kindOf(file);
        try {
            if (kind == "tex") {
                const QString document = files::read(path);
                const QList<newlesson::TexLecture> lectures = newlesson::texLectures(project, file);
                if (lectures.isEmpty()) {
                    jobs << Job{nextKey(), base, file, textOf(project, file), {}, false, false};
                    continue;
                }
                for (const newlesson::TexLecture &t : lectures) {
                    const QString name = QStringLiteral("%1 · %2%3").arg(base, words::day(t.lesson.date, false),
                                                                         t.lesson.nth > 1 ? QStringLiteral(" (la %1ª)").arg(t.lesson.nth) : QString());
                    if (!t.in.isEmpty())
                        out.known << QStringLiteral("%1: già nel corso, tale e quale (%2)").arg(name, lessonName.value(t.in));
                    else
                        jobs << Job{nextKey(), name, t.spec, textOf(project, t.spec), {}, false, false, course::dateText(t.lesson.date)};
                }
            } else if (kind == "testo") {
                jobs << Job{nextKey(), base, file, textOf(project, file), {}, false, false};
            } else if (kind == "pagine") {
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly))
                    throw std::runtime_error("non riesco ad aprire il file");
                Job job{nextKey(), base, file, {}, {}, false, true};
                job.pages = Pages::read(path, project.path("build/lavori/converti/" + hashOf(f.readAll()).left(12) + "/pagine"));
                jobs << job;
            }
        } catch (const std::exception &e) {            // un file che non si legge resta fuori, gli altri vanno avanti
            out.unread.insert(file, QString::fromUtf8(e.what()));
        }
    }
    // tutti insieme (Model ne fa girare al più PARALLEL)
    QList<Holder> read(jobs.size());
    std::vector<std::future<void>> running;
    std::atomic<int> done{0};
    for (qsizetype i = 0; i < jobs.size(); ++i)
        running.push_back(std::async(std::launch::async, [&, i] {
            const Job &j = jobs[i];
            try {
                read[i] = j.isPages ? fromPages(project, model, j.key, j.name, j.source, j.pages, dates)
                                    : fromText(project, model, j.key, j.name, j.source, j.text, j.course, dates, j.date);
            } catch (const Stopped &) {
                read[i] = Holder{j.key, j.name, j.source, j.course, {}, QStringLiteral("fermato")};
            } catch (const std::exception &e) {
                read[i] = Holder{j.key, j.name, j.source, j.course, {}, QString::fromUtf8(e.what())};
            }
            if (control)
                control->progress(0.85 * ++done / jobs.size(), QStringLiteral("leggo i concetti: %1").arg(j.name));
        }));
    for (auto &r : running)
        r.get();
    if (control)
        control->check();
    // una fonte nuova senza concetti resta fuori (con tutte le lezioni del suo .tex: il file è uno), le altre vanno avanti;
    // una lezione del corso che non si legge ferma la mappa, che senza di lei metterebbe le cose nel posto sbagliato
    for (const Holder &h : std::as_const(read))
        if (!h.course && !h.failure.isEmpty()) {
            const QString file = texsource::parseSpec(h.source).path;
            out.unread.insert(file, out.unread.contains(file) ? out.unread.value(file) + "; " + h.failure : h.failure);
        }
    for (const Holder &h : std::as_const(read)) {
        if (h.course) {
            if (!h.failure.isEmpty())
                out.failure += QStringLiteral("%1: %2. ").arg(h.name, h.failure);
            out.course << h;
        } else if (!out.unread.contains(texsource::parseSpec(h.source).path)) {
            out.fresh << h;
        }
    }
    auto limited = [control] {                         // il limite, o la rete che non torna: un motivo solo, non uno per file
        return control->pausedForConnection() ? QStringLiteral("Manca la connessione a internet: riprova quando torna. I concetti già letti restano.")
                                              : QStringLiteral("Limite di utilizzo di Claude raggiunto: si può riprendere %1. I concetti già letti restano.")
                                                    .arg(words::when(control->pausedUntil()));
    };
    if (control && control->pausedUntil().isValid())
        out.failure = limited();
    if (!out.fresh.isEmpty() && out.failure.isEmpty()) {
        if (control)
            control->progress(0.9, QStringLiteral("cerco le intersezioni"));
        // le versioni nuove: quali concetti del corso vengono dalla vecchia (i blocchi che la nominano, lei o una sua figlia)
        QHash<QString, QString> oldOf, versionOf;
        if (!versions.isEmpty()) {
            const sources::Map family = sources::map(project);
            QHash<QString, QString> nameOfBare;        // il nome nudo di una fonte della famiglia vecchia → il nome della versione
            for (auto it = versions.begin(); it != versions.end(); ++it) {
                const QString name = QFileInfo(it.key()).completeBaseName();
                for (const sources::Original &o : family.originals)
                    if (o.file == it.value()) {
                        nameOfBare.insert(files::bare(o.name), name);
                        for (int c : o.children)
                            nameOfBare.insert(files::bare(family.children[c].name), name);
                    }
                for (const Holder &h : std::as_const(out.fresh))
                    if (texsource::parseSpec(h.source).path == it.key())
                        versionOf.insert(h.key, name);
            }
            for (const Holder &h : std::as_const(out.course)) {
                const QStringList lines = files::read(project.path(h.source)).split('\n');
                // un blocco senza la fonte nel marcatore (le lezioni dell'agente di prima): è della versione vecchia se il
                // registro dice che la lezione viene solo dalla sua famiglia; se viene anche da altre, non si sa
                QString unnamed;
                const QStringList recorded = sources::usedIn(project, h.source);
                for (const QString &name : recorded) {
                    const QString version = nameOfBare.value(files::bare(name));
                    if (version.isEmpty() || (!unnamed.isEmpty() && unnamed != version)) {
                        unnamed.clear();
                        break;
                    }
                    unnamed = version;
                }
                QStringList from(lines.size());        // di ogni riga, la versione vecchia da cui viene il suo blocco (vuoto: altro)
                QString now;
                for (qsizetype i = 0; i < lines.size(); ++i) {
                    if (const auto m = blocks::markerOf(lines[i]))
                        now = m->source.isEmpty() ? unnamed : nameOfBare.value(files::bare(blocks::sourceName(m->source)));
                    from[i] = now;
                }
                for (const Concept &c : h.concepts)
                    for (int l = qMax(1, c.from); l <= qMin(int(lines.size()), qMax(c.from, c.to)); ++l)
                        if (!from[l - 1].isEmpty()) {
                            oldOf.insert(c.id, from[l - 1]);
                            break;
                        }
            }
        }
        QString failure;
        try {
            // il primo passo, le fonti fra loro; poi il secondo, i concetti uniti contro il corso
            if (control)
                control->progress(0.88, QStringLiteral("metto insieme i concetti delle fonti"));
            out.units = unite(project, model, out.fresh, &failure, previousUnits);
            inferDates(out.units, out.fresh);
            if (failure.isEmpty())
                out.map = map(model, out.course, out.fresh, out.units, &failure, previous, program(project, model), oldOf, versionOf);
        } catch (const LimitPause &) {
            failure = limited();
        } catch (const Stopped &) {
            throw;
        } catch (const std::exception &e) {           // il modello che non risponde: lo si dice, i concetti letti restano
            failure = QString::fromUtf8(e.what());
        }
        out.failure = failure;
    }
    out.cost = model.cost();
    files::writeObject(project.path("build/lavori/concetti/ultima-mappa.json"), out.toJson());
    return out;
}

}
