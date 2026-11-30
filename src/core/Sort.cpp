#include "core/Sort.h"
#include "core/Prompts.h"
#include "core/Blocks.h"

#include "core/Concepts.h"
#include "core/Files.h"
#include "core/NewLesson.h"
#include "core/Pages.h"
#include "core/Sources.h"
#include "core/Plans.h"
#include "core/Review.h"
#include "core/TexSource.h"
#include "core/Tools.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

namespace tx::sort {

namespace {

// Due file con gli stessi byte.
bool sameBytes(const QString &a, const QString &b)
{
    QFile x(a), y(b);
    return x.size() == y.size() && x.open(QIODevice::ReadOnly) && y.open(QIODevice::ReadOnly) && x.readAll() == y.readAll();
}

QString settingsLine(const Settings &settings)
{
    const QList<std::pair<QString, QString>> keys{{"scrittura", "Scrittura"}, {"qualita", "Qualità"}, {"figure_scansioni", "Figure delle scansioni"},
                                                  {"figure_tex", "Figure dei .tex"}, {"impaginazione", "Impaginazione"}};
    QStringList parts;
    for (const auto &[key, name] : keys)
        for (const Settings::Choice &c : Settings::choices(key))
            if (c.value == settings.value(key))
                parts << QStringLiteral("%1: %2").arg(name, c.label);
    return parts.join(" · ");
}

QString holderOf(const QString &id) { return id.section('.', 0, 0); }

// Il piano dei due passi tradotto ai concetti delle fonti, su cui lavora ciò che segue (pezzi, conversione, agente, stima).
// Un concetto unito diventa le sue parti (niente se l'utente lo salta); «una versione sola» fra fonti diverse diventa un
// gruppo in comune fra le sue parti (le fonde l'agente, con ciò che ognuna aggiunge); una destinazione si divide per
// lezione: le unità dello stesso giorno insieme (\lezione con la data), ogni approfondimento a sé (in fondo alla lezione del
// suo giorno), quelle senza data insieme (una lezione senza data).
QJsonObject flatten(const QJsonObject &document)
{
    const QJsonArray uniti = document.value("uniti").toArray();
    if (uniti.isEmpty())
        return document;
    QHash<QString, QJsonObject> unitOf;
    for (const QJsonValue &v : uniti)
        unitOf.insert(v.toObject().value("id").toString(), v.toObject());
    auto raw = [&](const QString &id) -> QStringList {
        if (!unitOf.contains(id))
            return {id};
        const QJsonObject u = unitOf.value(id);
        if (u.value("valore").toString() == "skip")
            return {};
        QStringList out;
        for (const QJsonValue &item : u.value("items").toArray())
            out << item.toString();
        return out;
    };
    auto expand = [&](const QJsonArray &ids) {
        QStringList out;
        for (const QJsonValue &id : ids)
            for (const QString &r : raw(id.toString()))
                if (!out.contains(r))
                    out << r;
        return QJsonArray::fromStringList(out);
    };
    QJsonObject out = document;
    QJsonObject unitNames, unitParts;                  // il concetto di una fonte → il nome del concetto unito, e le sue parti
    for (const QJsonObject &u : std::as_const(unitOf))
        for (const QJsonValue &item : u.value("items").toArray()) {
            unitNames.insert(item.toString(), u.value("name"));
            unitParts.insert(item.toString(), u.value("items"));
        }
    out["nomi_uniti"] = unitNames;
    out["parti_uniti"] = unitParts;
    QJsonArray shared;
    for (const QJsonValue &v : document.value("comuni").toArray()) {
        QJsonObject g = v.toObject();
        g["items"] = expand(g.value("items").toArray());
        if (unitOf.contains(g.value("ospite").toString()))
            g["ospite"] = raw(g.value("ospite").toString()).value(0);
        shared.append(g);
    }
    for (const QJsonObject &u : std::as_const(unitOf))
        if (u.value("valore").toString() == "one" && u.value("items").toArray().size() > 1)
            shared.append(QJsonObject{{"name", u.value("name")}, {"items", u.value("items")}, {"note", u.value("note")}, {"proposta", "one"},
                                      {"valore", "one"}, {"ospite", u.value("items").toArray().first()}});
    out["comuni"] = shared;
    QJsonArray destinations;
    for (const QJsonValue &v : document.value("destinazioni").toArray()) {
        const QJsonObject d = v.toObject();
        QHash<QString, QString> deepenOf;              // unità → il giorno della lezione che approfondisce
        for (const QJsonValue &e : d.value("deepen").toArray())
            deepenOf.insert(e.toObject().value("unit").toString(), e.toObject().value("of").toString());
        QList<std::pair<QString, QJsonObject>> parts;  // la chiave della lezione → la destinazione per lei
        for (const QJsonValue &idValue : d.value("concepts").toArray()) {
            const QString id = idValue.toString();
            const QStringList ids = raw(id);
            if (ids.isEmpty())
                continue;
            const QJsonObject u = unitOf.value(id);
            // approfondimento è solo un concetto senza data (come chiede il prompt): uno con la data è della lezione del suo giorno
            const bool deep = deepenOf.contains(id) && !deepenOf.value(id).isEmpty() && u.value("date").toString().isEmpty();
            const QString key = deep ? "approfondimento:" + id : "data:" + u.value("date").toString();
            auto at = std::find_if(parts.begin(), parts.end(), [&](const auto &p) { return p.first == key; });
            if (at == parts.end()) {
                QJsonObject part = d;
                part.remove("deepen");
                part["concepts"] = QJsonArray();
                part["date"] = deep ? deepenOf.value(id) : u.value("date").toString();
                if (deep)
                    part["approfondimento"] = u.value("name").toString(id);
                parts.append({key, part});
                at = parts.end() - 1;
            }
            QJsonArray concepts = at->second.value("concepts").toArray();
            for (const QString &r : ids)
                concepts.append(r);
            at->second["concepts"] = concepts;
        }
        for (const auto &[key, part] : std::as_const(parts))
            destinations.append(part);
    }
    out["destinazioni"] = destinations;
    QJsonArray skipped;
    for (const QJsonValue &v : document.value("salta").toArray()) {
        QJsonObject e = v.toObject();
        e["concepts"] = expand(e.value("concepts").toArray());
        e["tieni"] = expand(e.value("tieni").toArray());
        skipped.append(e);
    }
    out["salta"] = skipped;
    // i concetti saltati al primo passo: anche fuori dalle destinazioni, non vanno da nessuna parte
    return out;
}

// Un nome di file da un titolo: niente barre né caratteri che danno noia.
QString fileSafe(const QString &title)
{
    QString out = title;
    static const QRegularExpression bad(R"([/\\:*?"<>|]+)");
    out.replace(bad, " ");
    return out.simplified().left(60);
}
}

Outcome plan(const Project &project, const Settings &settings, const QStringList &files, JobControl *control, const QJsonObject &previous)
{
    Outcome out;
    // senza modello: doppioni, versioni nuove, file che non si leggono
    QStringList survey, known;
    QJsonArray versions;
    QHash<QString, QString> decidedVersion;            // fonte → ciò che l'utente ha scelto prima: porta, nuovo, salta
    for (const QJsonValue &v : previous.value("versioni").toArray())
        decidedVersion.insert(v.toObject().value("fonte").toString(), v.toObject().value("valore").toString());
    QHash<QString, QString> replacing;                 // le versioni nuove che prendono il posto della vecchia: file → originale
    for (const QString &rel : files) {
        const QString name = QFileInfo(rel).fileName(), path = project.path(rel), kind = Pages::kindOf(name);
        if (!QFileInfo::exists(path)) {
            out.unread.insert(rel, QStringLiteral("il file non c'è più"));
            continue;
        }
        const sources::Version version = sources::versionOf(project, rel);
        if (!version.used.isEmpty() && version.identical) {
            known << QStringLiteral("%1: è già fra le fonti usate, uguale").arg(name);
            continue;
        }
        // una versione nuova si legge tutta: la mappa sa quali concetti del corso vengono dalla vecchia, salta ciò che è
        // uguale, corregge ciò che è cambiato, mette il nuovo dove va e dice ciò che non c'è più
        if (!version.used.isEmpty()) {
            const QString value = decidedVersion.value(rel, QStringLiteral("porta"));
            versions.append(QJsonObject{{"fonte", rel}, {"usata", version.used}, {"valore", value}, {"letta", value},
                                        {"titolo", QStringLiteral("%1 è la versione nuova di %2").arg(name, QFileInfo(version.used).fileName())}});
            if (value == "salta")
                continue;
            if (value == "porta")
                replacing.insert(rel, version.used);
        }
        if (const Lesson owner = newlesson::namedBy(project, rel); !owner.file.isEmpty()) {   // rimasto in arrivo da un lavoro di prima
            known << QStringLiteral("%1: è già la lezione %2, i suoi blocchi vengono da lì").arg(name).arg(owner.number);
            continue;
        }
        if (kind == "altro") {
            out.unread.insert(rel, QStringLiteral("Texfix non sa leggere questo tipo di file"));
            continue;
        }
        survey << rel;
    }

    // il resto lo legge il modello: i concetti, e la mappa
    concepts::Survey s;
    if (!survey.isEmpty()) {
        QString instructions = previous.isEmpty() ? QString() : previousPlan(previous);
        const QHash<QString, QString> chosen = newlesson::chosenLessons(project);   // «Aggiungi materiale a questo argomento…»
        for (const QString &rel : std::as_const(survey))
            if (const QString target = chosen.value(rel); !target.isEmpty())
                for (const Lesson &lesson : project.lessons())
                    if (lesson.file == target)
                        instructions += QStringLiteral("\nTHE USER ADDED THE MATERIAL «%1» TO THE UNIT «%2»: its concepts go there, unless one clearly belongs elsewhere.")
                                            .arg(QFileInfo(rel).completeBaseName(), lesson.title);
        s = concepts::survey(project, settings.quality, survey, control, instructions, replacing, previous.isEmpty() ? QString() : previousUnits(previous),
                             settings.dates != "no");
        out.cost = s.cost;
        known += s.known;
        for (auto it = s.unread.begin(); it != s.unread.end(); ++it)   // restano in arrivo, non riconosciuti, con il perché
            out.unread.insert(it.key(), it.value());
        if (!s.failure.isEmpty() && (s.map.isEmpty() || s.fresh.isEmpty())) {
            out.failure = s.failure.trimmed();
            for (const QString &rel : std::as_const(survey))
                if (!out.unread.contains(rel))
                    out.unread.insert(rel, out.failure);
            if (versions.isEmpty() && known.isEmpty())
                return out;
        }
    }
    if (s.fresh.isEmpty() && versions.isEmpty() && known.isEmpty()) {
        QStringList why;
        for (auto it = out.unread.begin(); it != out.unread.end(); ++it)
            why << QStringLiteral("%1 (%2)").arg(QFileInfo(it.key()).fileName(), it.value());
        out.failure = why.isEmpty() ? QStringLiteral("Non c'è materiale da aggiungere.") : QStringLiteral("Non so leggere: %1.").arg(why.join("; "));
        return out;
    }

    // il piano: le fonti e le lezioni, i concetti che servono, le decisioni
    QJsonArray sources, course;
    QJsonObject concepts;
    QSet<QString> needed;                              // i concetti del corso che il piano nomina
    for (const char *part : {"shared", "gone"})
        for (const QJsonValue &v : s.map.value(part).toArray())
            for (const QJsonValue &id : v.toObject().value(QLatin1String(part) == QLatin1String("shared") ? "items" : "concepts").toArray())
                needed.insert(id.toString());
    for (const concepts::Holder &h : std::as_const(s.course)) {
        course.append(QJsonObject{{"key", h.key}, {"name", h.name}, {"source", h.source}});
        for (const concepts::Concept &c : h.concepts)  // le righe servono a ciò che la versione nuova non ha più: un dubbio su quel passo
            if (needed.contains(c.id))
                concepts.insert(c.id, QJsonObject{{"title", c.title}, {"what", c.what}, {"from", c.from}, {"to", c.to}});
    }
    for (const concepts::Holder &h : std::as_const(s.fresh)) {
        const texsource::Ref ref = texsource::parseSpec(h.source);
        const bool pages = Pages::kindOf(ref.path) == "pagine";
        sources.append(QJsonObject{{"key", h.key}, {"name", h.name}, {"source", h.source}, {"file", QFileInfo(ref.path).completeBaseName()}, {"pagine", pages}});
        for (const concepts::Concept &c : h.concepts)     // da dove a dove: anche per la stima
            concepts.insert(c.id, QJsonObject{{"title", c.title}, {"what", c.what}, {"from", c.from}, {"to", c.to}, {"date", c.date}});
    }
    // il primo passo: i concetti uniti, con le decisioni prese prima se il gruppo è lo stesso. Anche fra i concetti, per
    // nome: il secondo passo (comuni, destinazioni, salta) parla di loro
    QHash<QString, QString> decidedUnit;
    for (const QJsonValue &v : previous.value("uniti").toArray()) {
        QStringList items;
        for (const QJsonValue &id : v.toObject().value("items").toArray())
            items << id.toString();
        items.sort();
        decidedUnit.insert(items.join(','), v.toObject().value("valore").toString());
    }
    QJsonArray units;
    for (const concepts::Unit &u : std::as_const(s.units)) {
        QStringList sorted = u.items;
        sorted.sort();
        QString what;
        for (const QString &id : u.items)
            if (what.isEmpty())
                what = concepts.value(id).toObject().value("what").toString();
        QJsonObject unit = u.toJson();                 // nel piano la proposta si chiama così, con la scelta accanto
        unit.remove("proposal");
        unit["proposta"] = u.proposal;
        unit["valore"] = u.proposal.isEmpty() ? QString() : decidedUnit.value(sorted.join(','), u.proposal);
        units.append(unit);
        concepts.insert(u.id, QJsonObject{{"title", u.name}, {"what", what}, {"date", u.date}, {"items", QJsonArray::fromStringList(u.items)}});
    }
    // le sigle dei concetti sono del modello: in ciò che legge l'utente diventano il nome della lezione o della fonte
    QHash<QString, QString> spoken;
    static const QRegularExpression lessonName(R"(^(Lezione|Argomento) (\d+) · )");
    for (const concepts::Holder &h : std::as_const(s.course)) {
        const auto m = lessonName.match(h.name);
        spoken.insert(h.key, m.hasMatch() ? (m.captured(1) == "Lezione" ? QStringLiteral("la lezione %1") : QStringLiteral("l'argomento %1")).arg(m.captured(2)) : h.name);
    }
    for (const concepts::Holder &h : std::as_const(s.fresh))
        spoken.insert(h.key, h.name);
    auto plain = [&](const QJsonValue &value) {
        static const QRegularExpression id(R"(\b(L\d+|[A-Z]{1,2})\.\d+\b)"), unit(R"(\bU\d+\b)");
        QString text = value.toString();
        for (auto m = unit.match(text); m.hasMatch(); m = unit.match(text, m.capturedStart() + 1))
            if (concepts.contains(m.captured(0)))
                text.replace(m.capturedStart(), m.capturedLength(), "«" + concepts.value(m.captured(0)).toObject().value("title").toString() + "»");
        for (auto m = id.match(text); m.hasMatch(); m = id.match(text, m.capturedStart() + 1))
            if (spoken.contains(m.captured(1)))
                text.replace(m.capturedStart(), m.capturedLength(), spoken.value(m.captured(1)));
        return text;
    };
    // le decisioni prese prima restano, se il gruppo è lo stesso
    QHash<QString, QString> decided;
    for (const QJsonValue &v : previous.value("comuni").toArray()) {
        QStringList items;
        for (const QJsonValue &id : v.toObject().value("items").toArray())
            items << id.toString();
        items.sort();
        decided.insert(items.join(','), v.toObject().value("valore").toString());
    }
    QJsonArray shared;
    for (const QJsonValue &v : s.map.value("shared").toArray()) {
        const QJsonObject g = v.toObject();
        QStringList items;
        for (const QJsonValue &id : g.value("items").toArray())
            items << id.toString();
        QString host = g.value("keep").toString();
        if (!items.contains(host)) {                   // l'ospite di «una versione sola»: quella del corso, o la prima
            host = items.value(0);
            for (const QString &id : std::as_const(items))
                if (id.startsWith('L')) {
                    host = id;
                    break;
                }
        }
        QStringList sorted = items;
        sorted.sort();
        const QString proposal = QStringList{"one", "both", "skip", "update"}.contains(g.value("proposal").toString()) ? g.value("proposal").toString() : QStringLiteral("one");
        shared.append(QJsonObject{{"name", plain(g.value("name"))}, {"items", QJsonArray::fromStringList(items)}, {"note", plain(g.value("note"))},
                                  {"proposta", proposal}, {"valore", decided.value(sorted.join(','), proposal)}, {"ospite", host}});
    }
    // ciò che la versione nuova non ha più: per ogni passo un dubbio nella lezione («Lo tengo», «Lo tolgo»), se l'utente non dice di lasciarlo
    QHash<QString, QString> decidedGone;
    for (const QJsonValue &v : previous.value("tolti").toArray()) {
        QStringList ids;
        for (const QJsonValue &id : v.toObject().value("concepts").toArray())
            ids << id.toString();
        decidedGone.insert(ids.join(','), v.toObject().value("valore").toString());
    }
    QJsonArray gone;
    for (const QJsonValue &v : s.map.value("gone").toArray()) {
        QStringList ids;
        for (const QJsonValue &id : v.toObject().value("concepts").toArray())
            if (concepts.contains(id.toString()) && id.toString().startsWith('L'))
                ids << id.toString();
        if (!ids.isEmpty())
            gone.append(QJsonObject{{"concepts", QJsonArray::fromStringList(ids)}, {"why", plain(v.toObject().value("why"))},
                                    {"valore", decidedGone.value(ids.join(','), QStringLiteral("chiedi"))}});
    }
    QJsonArray destinations;
    for (const QJsonValue &v : s.map.value("place").toArray()) {
        const QJsonObject p = v.toObject();
        destinations.append(QJsonObject{{"into", p.value("into")}, {"title", p.value("title")}, {"after", p.value("after")}, {"concepts", p.value("concepts")},
                                        {"deepen", p.value("deepen")}, {"why", plain(p.value("why"))}, {"fare", true}, {"nota", ""}});
    }
    // l'ordine nuovo degli argomenti, se il modello ne propone uno: per nome, con il posto che aveva ognuno
    QJsonArray order;
    {
        QHash<QString, QString> unitName;
        for (const QJsonValue &v : course)
            unitName.insert(v.toObject().value("key").toString(), v.toObject().value("name").toString());
        for (const QJsonValue &v : s.map.value("order").toArray()) {
            const QString key = v.toString().trimmed();
            if (key.startsWith("new:"))
                order.append(QJsonObject{{"key", key}, {"title", key.mid(4).trimmed()}});
            else if (unitName.contains(key))
                order.append(QJsonObject{{"key", key}, {"title", unitName.value(key).section(" · ", 1).trimmed()}});
        }
        QStringList now, proposed;
        for (const QJsonValue &v : course)
            now << v.toObject().value("key").toString();
        for (const QJsonValue &v : order)
            if (!v.toObject().value("key").toString().startsWith("new:"))
                proposed << v.toObject().value("key").toString();
        if (proposed == now.mid(0, proposed.size()) && proposed.size() == now.size())
            order = {};                                // gli argomenti di prima restano come sono: niente da proporre
    }
    QStringList unread, inPlan;                        // un file che non si legge non è nel piano: resta in arrivo, con «Riprova»
    for (auto it = out.unread.begin(); it != out.unread.end(); ++it)
        unread << QStringLiteral("%1 (%2)").arg(QFileInfo(it.key()).fileName(), it.value());
    for (const QString &rel : files)
        if (!out.unread.contains(rel))
            inPlan << rel;

    QStringList summary{QStringLiteral("Il materiale nuovo, per concetti: prima ciò che compare in più punti, poi dove va ciò che resta di quei file, "
                                       "poi ciò che è tutto nuovo.")};
    if (!s.failure.isEmpty())
        summary << QStringLiteral("Attenzione: %1").arg(s.failure.trimmed());
    QJsonObject document{{"titolo", "Aggiungi materiale"}, {"riepilogo", summary.join("\n\n")}, {"stato", "piano"}, {"tipo", "materiale"},
                         {"formato", "concetti"}, {"versione_formato", 2}, {"file", QJsonArray::fromStringList(inPlan)},
                         {"fonti", sources}, {"corso", course}, {"concetti", concepts}, {"uniti", units}, {"comuni", shared}, {"destinazioni", destinations},
                         {"salta", [&] {
                             QJsonArray out;
                             for (const QJsonValue &v : s.map.value("skip").toArray())
                                 out.append(QJsonObject{{"concepts", v.toObject().value("concepts")}, {"why", plain(v.toObject().value("why"))}});
                             return out;
                         }()}, {"gia", QJsonArray::fromStringList(known)}, {"versioni", versions}, {"tolti", gone},
                         {"illeggibili", QJsonArray::fromStringList(unread)}, {"commento", ""}, {"nota_scaletta", ""}, {"programma", settings.program}, {"impostazioni", settingsLine(settings)},
                         {"ordine", QJsonObject{{"proposta", order}, {"valore", !order.isEmpty()}}},
                         {"costo", out.cost}, {"sezioni", QJsonArray()},
                         {"domande", QJsonArray()}};
    const Estimate guess = estimate(project, document, settings.quality);   // ciò che il piano farà, con le medie imparate
    document["stima"] = guess.total();
    document["stima_parti"] = QJsonObject{{"lezioni", guess.lessons}, {"agente", guess.agent}};
    out.plan = plans::newId(project);
    if (!plans::save(project, out.plan, document)) {
        out.failure = QStringLiteral("Non riesco a scrivere il piano.");
        out.plan.clear();
    }
    return out;
}

QString previousUnits(const QJsonObject &document)
{
    QStringList lines;
    for (const QJsonValue &v : document.value("uniti").toArray()) {
        const QJsonObject u = v.toObject();
        if (u.value("valore") == u.value("proposta"))
            continue;
        QStringList items;
        for (const QJsonValue &id : u.value("items").toArray())
            items << id.toString();
        const QString value = u.value("valore").toString();
        lines << QStringLiteral("- unified «%1» (%2): USER wants %3").arg(u.value("name").toString(), items.join(", "),
                                                                           value == "one" ? QStringLiteral("one version, merging what each adds")
                                                                           : value == "both" ? QStringLiteral("to keep all the versions") : QStringLiteral("to skip it"));
    }
    if (!document.value("nota_uniti").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about how the sources were gathered: %1").arg(document.value("nota_uniti").toString().trimmed());
    return lines.join('\n');
}

QString previousPlan(const QJsonObject &document)
{
    QStringList lines;
    for (const QJsonValue &v : document.value("comuni").toArray()) {
        const QJsonObject g = v.toObject();
        if (g.value("valore") == g.value("proposta"))
            continue;
        QStringList items;
        for (const QJsonValue &id : g.value("items").toArray())
            items << id.toString();
        const QString value = g.value("valore").toString();
        lines << QStringLiteral("- shared «%1» (%2): USER wants %3").arg(g.value("name").toString(), items.join(", "),
                                                                          value == "update" ? QStringLiteral("the new version to correct the course, in %1").arg(g.value("ospite").toString())
                                                                          : value == "one" ? QStringLiteral("one version, in %1").arg(g.value("ospite").toString())
                                                                          : value == "both" ? QStringLiteral("to keep all of them") : QStringLiteral("to skip the new ones"));
    }
    for (const QJsonValue &v : document.value("destinazioni").toArray()) {
        const QJsonObject d = v.toObject();
        QStringList ids;
        for (const QJsonValue &id : d.value("concepts").toArray())
            ids << id.toString();
        const QString where = d.value("into").toString() == "new" ? QStringLiteral("new unit «%1»").arg(d.value("title").toString()) : d.value("into").toString();
        if (!d.value("fare").toBool())
            lines << QStringLiteral("- %1 (%2): USER: not now, leave these concepts out").arg(where, ids.join(", "));
        if (!d.value("nota").toString().trimmed().isEmpty())
            lines << QStringLiteral("- %1 (%2): USER: %3").arg(where, ids.join(", "), d.value("nota").toString().trimmed());
    }
    const QJsonObject concepts = document.value("concetti").toObject();
    for (const QJsonValue &v : document.value("salta").toArray())
        for (const QJsonValue &id : v.toObject().value("tieni").toArray())
            lines << QStringLiteral("- skipped «%1» (%2): USER: do not skip it, place it like the other new concepts")
                         .arg(concepts.value(id.toString()).toObject().value("title").toString(), id.toString());
    if (!document.value("nota_scaletta").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about the outline of the course (which units, how they are split, their order): %1").arg(document.value("nota_scaletta").toString().trimmed());
    if (!document.value("commento").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about the whole plan: %1").arg(document.value("commento").toString().trimmed());
    return lines.join('\n');
}

Prepared prepare(const Project &project, const QJsonObject &plan)
{
    const QJsonObject document = flatten(plan);
    Prepared out;
    int number = newlesson::nextNumber(project);
    const int lastFile = newlesson::lastFile(project);

    QHash<QString, QJsonObject> sources;               // la chiave di una fonte → la fonte
    for (const QJsonValue &v : document.value("fonti").toArray())
        sources.insert(v.toObject().value("key").toString(), v.toObject());
    QHash<QString, QString> lessonOf;                  // la chiave di una lezione del corso → il suo file
    for (const QJsonValue &v : document.value("corso").toArray())
        lessonOf.insert(v.toObject().value("key").toString(), v.toObject().value("source").toString());
    const QJsonObject concepts = document.value("concetti").toObject();
    auto lessonName = [&](const QString &file) {
        for (const Lesson &l : project.lessons())
            if (l.file == file)
                return QStringLiteral("lezione %1").arg(l.number);
        return QFileInfo(file).completeBaseName();
    };
    struct Integration {                               // ciò che va in una lezione del corso: un compito solo
        QStringList sources, named, notes;
    };
    QMap<QString, Integration> integrations;
    auto titleOf = [&](const QString &id) { return concepts.value(id).toObject().value("title").toString(); };

    // i doppioni di una fonte usata si tolgono per primi: dopo, una versione nuova al posto della vecchia li farebbe diversi
    for (const QJsonValue &v : document.value("file").toArray()) {
        const QString file = v.toString();
        if (!QFileInfo::exists(project.path(file)))
            continue;
        const sources::Version version = sources::versionOf(project, file);
        if (!version.used.isEmpty() && version.identical) {
            QFile::remove(project.path(file));
            out.done << QStringLiteral("tolto %1, già fra le fonti usate").arg(QFileInfo(file).fileName());
        }
    }
    // le versioni nuove (la mappa le ha già confrontate con il corso). Saltata: resta in arrivo e i suoi concetti non vanno da
    // nessuna parte. Al posto della vecchia: la vecchia si toglie, con le figlie che venivano solo da lei, prima di fare i pezzi
    // nuovi (che prendono i loro nomi). Le versioni vecchie non si tengono: «Annulla tutto il lavoro» le rimette
    QSet<QString> skippedFiles;
    QStringList versionNames;
    for (const QJsonValue &v : document.value("versioni").toArray()) {
        const QJsonObject version = v.toObject();
        const QString source = version.value("fonte").toString(), used = version.value("usata").toString();
        if (version.value("valore").toString() == "salta") {
            skippedFiles.insert(source);
            continue;
        }
        if (version.value("valore").toString() != "porta" || version.value("letta").toString("porta") != "porta")
            continue;                                  // smistata come materiale a sé: la vecchia resta
        versionNames << QFileInfo(source).fileName();
        if (!QFileInfo::exists(project.path(used)))
            continue;
        const QStringList dropped = sources::replace(project, used, source);
        out.done << QStringLiteral("%1 prende il posto della versione di prima%2").arg(QFileInfo(source).fileName(),
                     dropped.isEmpty() ? QString() : QStringLiteral(" (tolte anche le sue %1 fonti figlie)").arg(dropped.size()));
    }
    // ciò che la versione nuova non ha più: un dubbio nella lezione, sul suo passo («Lo tengo», «Lo tolgo»)
    QHash<QString, QStringList> goneTitles;            // lezione → i concetti che l'agente non deve toccare
    for (const QJsonValue &v : document.value("tolti").toArray()) {
        if (versionNames.isEmpty() || v.toObject().value("valore").toString("chiedi") != "chiedi")
            continue;
        for (const QJsonValue &idValue : v.toObject().value("concepts").toArray()) {
            const QString id = idValue.toString(), lesson = lessonOf.value(holderOf(id));
            const QJsonObject c = concepts.value(id).toObject();
            if (lesson.isEmpty() || c.value("from").toInt() <= 0)
                continue;
            QStringList lines = concepts::extract(files::read(project.path(lesson)), {{c.value("from").toInt(), c.value("to").toInt()}}).split('\n');
            // il titolo, la data e i marcatori dei blocchi non si tolgono
            while (!lines.isEmpty() && (headingIn(lines.first()).found || lessonIn(lines.first()).found || blocks::markerOf(lines.first())
                                        || lines.first().trimmed().isEmpty()))
                lines.removeFirst();
            const QString passage = lines.join('\n').trimmed(), title = c.value("title").toString(), names = versionNames.join(", ");
            if (passage.isEmpty())
                continue;
            const QString failure = review::flag(project, lesson,
                QStringLiteral("«%1» non è più nella versione nuova di %2: lo togli dalla lezione?").arg(title, names), names, passage,
                QStringLiteral("Lo tengo"), {review::Reading{QStringLiteral("Lo tolgo"), QStringLiteral("% Tolto: «%1», che la versione nuova di %2 non ha più.").arg(title, names)}});
            if (failure.isEmpty())
                goneTitles[lesson] << "«" + title + "»";
            else
                out.done << QStringLiteral("«%1» non è più nella versione nuova di %2, ma non trovo il suo passo nella %3: guardalo tu").arg(title, names, lessonName(lesson));
        }
    }

    // i concetti in comune: chi resta fuori dal suo posto, chi va in una lezione del corso
    QSet<QString> excluded;
    for (auto it = concepts.begin(); it != concepts.end(); ++it)        // i concetti di una versione saltata
        if (sources.contains(holderOf(it.key())) && skippedFiles.contains(texsource::parseSpec(sources.value(holderOf(it.key())).value("source").toString()).path))
            excluded.insert(it.key());
    QHash<QString, QStringList> intoCourse;            // lezione del corso → concetti nuovi da portarci (una versione sola)
    QHash<QString, QStringList> courseNotes;           // lezione del corso → che cosa aggiungono
    QHash<QString, QStringList> updateNotes;           // lezione del corso → che cosa cambia la versione nuova di una sua fonte
    QHash<QString, QStringList> joinHost;              // concetto nuovo ospite → altri concetti nuovi che si fondono con lui
    QHash<QString, QString> sharedNotes;               // concetto nuovo ospite → che cosa dire all'agente che li fonde
    for (const QJsonValue &v : document.value("comuni").toArray()) {
        const QJsonObject g = v.toObject();
        const QString value = g.value("valore").toString(), host = g.value("ospite").toString();
        QStringList fresh;
        for (const QJsonValue &id : g.value("items").toArray())
            if (sources.contains(holderOf(id.toString())) && !excluded.contains(id.toString()))
                fresh << id.toString();
        if (value == "skip") {
            for (const QString &id : std::as_const(fresh))
                excluded.insert(id);
        } else if (value == "one" || value == "update") {
            if (value == "update" && lessonOf.contains(holderOf(host)) && !fresh.isEmpty())
                updateNotes[holderOf(host)] << QStringLiteral("«%1» (nella lezione: %2): %3").arg(g.value("name").toString(), titleOf(host), g.value("note").toString());
            for (const QString &id : std::as_const(fresh)) {
                if (id == host)
                    continue;
                excluded.insert(id);
                if (lessonOf.contains(holderOf(host))) {
                    intoCourse[holderOf(host)] << id;
                    if (value == "one")
                        courseNotes[holderOf(host)] << QStringLiteral("«%1» c'è già (%2): porta solo ciò che aggiunge, %3")
                                                           .arg(g.value("name").toString(), titleOf(host), g.value("note").toString());
                } else {
                    joinHost[host] << id;
                    sharedNotes[host] = QStringLiteral("«%1» è in più fonti: una versione sola, con ciò che ognuna aggiunge (%2)")
                                            .arg(g.value("name").toString(), g.value("note").toString());
                }
            }
        }
    }

    // un file per ciò che va in un posto: le righe (o le pagine) dei suoi concetti, fonte per fonte; i pezzi di testo e di
    // .tex in un .tex solo, con le macro di tutti; le pagine ritagliate in un PDF per fonte
    int pieceCount = 0;
    // i concetti uniti di un pezzo (i concetti presi dalle fonti `keys`), con le altre fonti originali dello stesso concetto
    const QJsonObject unitNames = document.value("nomi_uniti").toObject(), unitParts = document.value("parti_uniti").toObject();
    auto originalOf = [&](const QString &key) {
        return QFileInfo(texsource::parseSpec(sources.value(key).value("source").toString()).path).fileName();
    };
    auto unitsOf = [&](const QStringList &ids, const QStringList &keys) {
        QList<sources::UnitRef> out;
        for (const QString &id : ids) {
            if (!keys.contains(holderOf(id)) || !unitNames.contains(id))
                continue;
            const QString name = unitNames.value(id).toString();
            if (std::any_of(out.begin(), out.end(), [&](const sources::UnitRef &u) { return u.name == name; }))
                continue;
            QStringList also;
            for (const QJsonValue &part : unitParts.value(id).toArray())
                if (const QString key = holderOf(part.toString()); !keys.contains(key) && sources.contains(key) && !also.contains(originalOf(key)))
                    also << originalOf(key);
            out << sources::UnitRef{name, also};
        }
        return out;
    };
    auto piecesOf = [&](const QStringList &ids, const QString &title, QString *failure) -> QStringList {
        QMap<QString, QList<std::pair<int, int>>> ranges;
        QStringList order;
        for (const QString &id : ids) {
            const QString key = holderOf(id);
            if (!sources.contains(key))
                continue;
            if (!ranges.contains(key))
                order << key;
            ranges[key] << std::pair{concepts.value(id).toObject().value("from").toInt(), concepts.value(id).toObject().value("to").toInt()};
        }
        auto conceptsOf = [&](const QString &key) {   // i titoli dei concetti presi da una fonte
            QStringList out;
            for (const QString &id : ids)
                if (holderOf(id) == key && !out.contains(titleOf(id)))
                    out << titleOf(id);
            return out;
        };
        QStringList made, texts;                       // texts: le fonti che finiscono nel .tex (non le pagine)
        QString texBody, texHead;
        for (const QString &key : std::as_const(order)) {
            const QJsonObject src = sources.value(key);
            const QString source = src.value("source").toString(), path = texsource::parseSpec(source).path;
            if (src.value("pagine").toBool()) {
                const QString work = project.path(QStringLiteral("build/lavori/smistamento/pezzo%1").arg(++pieceCount));
                QDir(work).removeRecursively();
                QDir().mkpath(work);
                QStringList parts;
                QSet<int> taken;
                for (auto [from, to] : ranges.value(key))
                    for (int p = qMax(1, from); p <= qMax(from, to); ++p) {
                        if (taken.contains(p))
                            continue;
                        taken.insert(p);
                        const QString one = work + QStringLiteral("/p%1.pdf").arg(p, 4, 10, QChar('0'));
                        if (path.endsWith(".pdf", Qt::CaseInsensitive)
                                ? tools::run("pdfseparate", {"-f", QString::number(p), "-l", QString::number(p), project.path(path), one}, work, 120000).ok
                                : tools::imageToPdf(project.path(path), one))
                            parts << one;
                    }
                std::sort(parts.begin(), parts.end());
                const QString target = project.path(sources::freshName(project, QStringLiteral("%1 · %2.pdf").arg(src.value("file").toString(), fileSafe(title))));
                if (!Pages::unite(parts, target, work)) {
                    *failure = parts.isEmpty() ? QStringLiteral("Non riesco a ritagliare le pagine di %1 (pdfseparate di poppler non le separa).").arg(src.value("name").toString())
                                               : QStringLiteral("Non riesco a rimettere insieme le pagine di %1.").arg(src.value("name").toString());
                    return {};
                }
                made << project.relative(target);
                sources::remember(project, made.last(), {sources::Parent{QFileInfo(path).fileName(), {}, sources::pageRanges(QList<int>(taken.begin(), taken.end())), conceptsOf(key)}}, title, unitsOf(ids, {key}));
                continue;
            }
            if (Pages::kindOf(path) == "tex")
                for (const QString &macro : texsource::macros(texsource::preamble(files::read(project.path(path)))))
                    if (!texHead.contains(macro))
                        texHead += macro + '\n';
            QString text;
            try {
                text = concepts::textOf(project, source);
            } catch (const std::exception &e) {         // una fonte sparita o illeggibile: si dice, non si cade
                *failure = QStringLiteral("Non riesco a leggere %1: %2").arg(src.value("name").toString(), QString::fromUtf8(e.what()));
                return {};
            }
            texBody += QStringLiteral("% da %1\n%2\n\n").arg(src.value("name").toString(), concepts::extract(text, ranges.value(key)));
            texts << key;
        }
        if (!texBody.isEmpty()) {
            const QString base = texts.size() == 1 ? sources.value(texts.first()).value("file").toString() : QStringLiteral("insieme");
            const QString target = project.path(sources::freshName(project, QStringLiteral("%1 · %2.tex").arg(base, fileSafe(title))));
            // i genitori anche dentro il pezzo, in cima: chi lo apre sa da dove viene
            QList<sources::Parent> parents;
            QStringList names;
            for (const QString &key : std::as_const(texts)) {
                const QString name = QFileInfo(texsource::parseSpec(sources.value(key).value("source").toString()).path).fileName();
                if (const qsizetype at = names.indexOf(name); at >= 0) {       // due lezioni dello stesso .tex: un genitore solo
                    parents[at].concepts += conceptsOf(key);
                    continue;
                }
                names << name;
                parents << sources::Parent{name, {}, {}, conceptsOf(key)};
            }
            const QString head = QStringLiteral("% Pezzo preparato da Texfix con %1, per «%2».\n").arg(names.join(", "), title);
            files::write(target, head + texHead + "\\begin{document}\n" + texBody + "\\end{document}\n");
            made.prepend(project.relative(target));
            sources::remember(project, made.first(), parents, title, unitsOf(ids, texts));
        }
        return made;
    };

    // le destinazioni: in una lezione che c'è (l'agente) o una lezione nuova (la conversione, o l'agente se mescola pagine e testi)
    struct Fuse {
        QStringList named, notes, sources, concepts;   // concepts: che cosa prendere dalle fonti, per l'agente
        QString title;
        int number;
        QString date;
        Convert::Wanted where;
    };
    QList<Fuse> fuses;
    QStringList destinations;                          // i titoli dei posti del piano: ciò che non è di uno va negli altri
    QHash<QString, QStringList> groups;                // per argomento: i titoli dei nuovi che vanno nello stesso posto, in ordine
    QHash<QString, QString> afterOf;                   // titolo di un nuovo → il suo «dopo» (anche «new:<titolo>»: dopo un altro nuovo)
    for (const QJsonValue &v : document.value("destinazioni").toArray())
        if (const QJsonObject d = v.toObject(); d.value("fare").toBool() && d.value("into").toString() == "new")
            afterOf.insert(d.value("title").toString().trimmed(), d.value("after").toString());
    // il posto vero di un nuovo che segue un altro nuovo: quello in cima alla catena
    auto rootAfter = [&](QString after) {
        for (int guard = 0; after.startsWith("new:") && guard < 50; ++guard)
            after = afterOf.value(after.mid(4).trimmed());
        return after;
    };
    for (const QJsonValue &v : document.value("destinazioni").toArray())
        if (const QJsonObject d = v.toObject(); d.value("fare").toBool()) {
            const bool fresh = d.value("into").toString() == "new";
            if (const QString name = fresh ? d.value("title").toString().trimmed() : lessonName(lessonOf.value(d.value("into").toString())); !destinations.contains(name))
                destinations << name;                  // una destinazione divisa per lezioni è una sola
            if (fresh && !d.value("title").toString().trimmed().isEmpty() && !groups[rootAfter(d.value("after").toString())].contains(d.value("title").toString().trimmed()))
                groups[rootAfter(d.value("after").toString())] << d.value("title").toString().trimmed();
        }
    // le pagine di una fonte e le righe vicine portano anche concetti di altri posti: l'agente prende solo i suoi
    // per l'agente, un concetto si chiama con il nome unito: le versioni di fonti diverse sono una cosa sola
    auto spokenOf = [&](const QString &id) { return unitNames.value(id).toString(titleOf(id)); };
    auto onlyThese = [&](const QStringList &ids, const QString &here) {
        QStringList what, others;
        for (const QString &id : ids)
            if (!what.contains("«" + spokenOf(id) + "»"))
                what << "«" + spokenOf(id) + "»";
        for (const QString &d : std::as_const(destinations))
            if (d != here && !d.isEmpty())
                others << "«" + d + "»";
        QStringList out{QStringLiteral("Sono questi concetti, in quest'ordine: %1.").arg(what.join("; "))};
        if (!others.isEmpty())
            out << QStringLiteral("Le fonti possono contenere anche altro (le pagine sono intere): ciò che non è fra questi concetti va in "
                                  "%1, e qui non si scrive.").arg(others.join(", "));
        for (const QString &id : ids)
            if (sharedNotes.contains(id))
                out << sharedNotes.value(id) + '.';
        return out;
    };
    for (const QJsonValue &v : document.value("destinazioni").toArray()) {
        const QJsonObject d = v.toObject();
        QStringList ids;
        for (const QJsonValue &id : d.value("concepts").toArray())
            if (!excluded.contains(id.toString())) {
                ids << id.toString();
                ids += joinHost.value(id.toString());  // le altre versioni nuove dello stesso concetto vengono con lui
            }
        if (ids.isEmpty())
            continue;
        const bool fresh = d.value("into").toString() == "new";
        const QString title = fresh ? d.value("title").toString().trimmed() : titleOf(ids.first());
        QString failure;
        if (!d.value("fare").toBool()) {               // non ora: i pezzi restano in arrivo, da smistare un'altra volta
            piecesOf(ids, title.isEmpty() ? QStringLiteral("da smistare") : title, &failure);
            if (!failure.isEmpty())
                return Prepared{{}, {}, {}, {}, failure, {}};
            continue;
        }
        const QStringList made = piecesOf(ids, title.isEmpty() ? QStringLiteral("lezione nuova") : title, &failure);
        if (!failure.isEmpty())
            return Prepared{{}, {}, {}, {}, failure, {}};
        const QStringList named = newlesson::forAgent(project, made);
        QStringList notes;
        if (!d.value("nota").toString().trimmed().isEmpty())
            notes << d.value("nota").toString().trimmed();
        const QString date = d.value("date").toString(), deepening = d.value("approfondimento").toString();
        if (!fresh) {
            Integration &into = integrations[lessonOf.value(d.value("into").toString())];
            into.sources += made;
            into.named += named;
            into.notes += onlyThese(ids, lessonName(lessonOf.value(d.value("into").toString())));
            QStringList what;
            for (const QString &id : std::as_const(ids))
                if (!what.contains("«" + spokenOf(id) + "»"))
                    what << "«" + spokenOf(id) + "»";
            into.notes << (!deepening.isEmpty()
                               ? QStringLiteral("Approfondimento della lezione del %2: %1. In fondo a quella lezione dell'argomento, come "
                                                "`\\approfondimento{%3}` (se la lezione non c'è, in un pezzo nuovo `\\lezione{}{%2}`, al suo posto in ordine di data).")
                                     .arg(what.join(", "), date, deepening)
                           : !date.isEmpty()
                               ? QStringLiteral("Della lezione del %2: %1. Nel pezzo `\\lezione{…}{%2}` dell'argomento; se non c'è, in un pezzo "
                                                "nuovo `\\lezione{}{%2}`, al suo posto in ordine di data.").arg(what.join(", "), date)
                               : QStringLiteral("Senza data: %1. Dove la logica dell'argomento lo vuole, o in un pezzo `\\lezione{}{}` in fondo.").arg(what.join(", ")));
            if (!notes.isEmpty())
                into.notes << "Istruzioni dell'utente: " + notes.join("; ");
            continue;
        }
        const int n = number++;
        Convert::Wanted where{n, date};
        where.deepening = deepening;
        {                                              // un argomento nuovo: dopo quale (o in testa, o in fondo)
            where.title = title.isEmpty() ? QStringLiteral("Argomento %1").arg(n) : title;
            const QString after = rootAfter(d.value("after").toString());
            where.after = after == "first" ? QStringLiteral("^") : lessonOf.value(after);
            where.group = groups.value(after);         // con gli altri nuovi dello stesso posto, nell'ordine del piano
            where.rank = int(where.group.indexOf(where.title));
        }
        // versioni di fonti diverse da fondere in una: le fonde l'agente, che sa che cosa aggiunge ognuna (la conversione le
        // trascriverebbe tutte e due)
        const bool joined = std::any_of(ids.begin(), ids.end(), [&](const QString &id) { return joinHost.contains(id); });
        if (made.size() == 1 && notes.isEmpty() && !joined) {
            if (made.first().endsWith(".pdf", Qt::CaseInsensitive))   // pagine intere: possono portare concetti di altri posti
                where.only = onlyThese(ids, title).join(' ');
            out.sources << made.first();
            out.wanted.insert(made.first(), where);
        } else {
            fuses << Fuse{named, notes, made, onlyThese(ids, title), title, n, date, where};
        }
    }
    // le versioni sole nelle lezioni del corso: l'agente porta ciò che aggiungono
    for (auto it = intoCourse.begin(); it != intoCourse.end(); ++it) {
        QString failure;
        const QStringList made = piecesOf(it.value(), QStringLiteral("per %1").arg(it.key()), &failure);
        if (!failure.isEmpty())
            return Prepared{{}, {}, {}, {}, failure, {}};
        Integration &into = integrations[lessonOf.value(it.key())];
        into.sources += made;
        into.named += newlesson::forAgent(project, made);
        if (!courseNotes.value(it.key()).isEmpty())
            into.notes << QStringLiteral("Sono concetti che la lezione ha già: %1.").arg(courseNotes.value(it.key()).join("; "));
        if (!updateNotes.value(it.key()).isEmpty())
            into.notes << QStringLiteral("Correzioni dalla versione nuova di una fonte della lezione: la versione nuova vince sul contenuto. Correggi i passi "
                                         "della lezione che trattano questi concetti secondo la fonte nuova (che cosa è giusto, che cosa c'è e che cosa no); "
                                         "ciò che non cambia non si riscrive, e la forma della lezione resta (titoli, riquadri, notazione, etichette, rimandi). "
                                         "Non è un errore della fonte: non dichiararla come correzione. Se un passo da correggere è uno che l'utente ha già "
                                         "deciso (lo strumento dubbi dice i dubbi decisi), scrivi la versione della fonte nuova e chiama segnala_dubbio con il "
                                         "passo com'è ora e com'era: decide l'utente. I concetti: %1.").arg(updateNotes.value(it.key()).join("; "));
    }
    for (auto it = goneTitles.begin(); it != goneTitles.end(); ++it)
        if (integrations.contains(it.key()))
            integrations[it.key()].notes << QStringLiteral("Non toccare i passi di %1: la versione nuova della fonte non li ha più, e Texfix chiede "
                                                            "all'utente se toglierli.").arg(it.value().join(", "));
    for (auto it = integrations.begin(); it != integrations.end(); ++it)
        it->notes.removeDuplicates();
    for (auto it = integrations.begin(); it != integrations.end(); ++it)
        out.tasks << Task{QStringLiteral("integra"), it.key(), QStringLiteral("Aggiunte alla %1").arg(lessonName(it.key())), it->sources,
                          prompts::integrate(it.key(), it->named) + '\n' + it->notes.join('\n')};
    int next = lastFile + int(out.sources.size());
    for (const Fuse &f : std::as_const(fuses)) {
        const QString file = QStringLiteral("src/src%1.tex").arg(++next);
        out.tasks << Task{QStringLiteral("fondi"), file, (f.where.title.isEmpty() ? f.title : f.where.title)
                              + (!f.where.deepening.isEmpty() ? QStringLiteral(" · approfondimento «%1»").arg(f.where.deepening)
                                 : !f.date.isEmpty() ? QStringLiteral(" · lezione del %1").arg(f.date) : QString()), f.sources,
                          prompts::fuse(file, f.number, f.date, f.named, f.where.title)
                              + "\n- " + f.concepts.join("\n- ")
                              + (f.notes.isEmpty() ? QString() : "\nIstruzioni dell'utente: " + f.notes.join("; "))};
        out.placements.insert(file, QJsonObject{{"argomento", f.where.topic}, {"titolo", f.where.title}, {"dopo", f.where.after},
                                                {"gruppo", QJsonArray::fromStringList(f.where.group)}, {"posto", f.where.rank},
                                                {"approfondimento", f.where.deepening}});
    }
    // l'ordine nuovo degli argomenti, se l'utente l'ha tenuto: si applica alla fine del lavoro, quando ci sono tutti
    if (const QJsonObject order = document.value("ordine").toObject(); order.value("valore").toBool())
        for (const QJsonValue &v : order.value("proposta").toArray()) {
            const QString key = v.toObject().value("key").toString();
            if (key.startsWith("new:"))
                out.order << key;
            else if (const QString file = lessonOf.value(key); !file.isEmpty())
                out.order << file;
        }
    // le fonti smistate (tutto ciò che contenevano è in un pezzo, nel corso o saltato) vanno fra le usate; i doppioni si tolgono
    QSet<QString> read;
    for (const QJsonObject &src : std::as_const(sources))
        read.insert(texsource::parseSpec(src.value("source").toString()).path);
    for (const QJsonValue &v : document.value("file").toArray()) {
        const QString file = v.toString();
        if (!QFileInfo::exists(project.path(file)) || skippedFiles.contains(file))
            continue;                                  // una versione saltata resta in arrivo
        bool sorted = read.contains(file);
        if (!sorted && Pages::kindOf(file) == "tex") {         // un .tex con solo lezioni già nel corso
            const QList<newlesson::TexLecture> lectures = newlesson::texLectures(project, file);
            sorted = !lectures.isEmpty() && std::all_of(lectures.begin(), lectures.end(), [](const newlesson::TexLecture &t) { return !t.in.isEmpty(); });
        }
        if (!sorted) {                                 // già diventato una lezione: va con le sue fonti
            if (const Lesson owner = newlesson::namedBy(project, file); !owner.file.isEmpty()) {
                sources::archive(project, file);
                out.done << QStringLiteral("%1 è già in «%2»: va fra le fonti usate").arg(QFileInfo(file).fileName(), owner.title);
            }
            continue;
        }
        sources::archive(project, file);
        out.done << QStringLiteral("%1 smistato per concetti: l'originale va fra le fonti usate").arg(QFileInfo(file).fileName());
    }
    return out;
}


namespace {
// le medie (in dollari, a qualità normale) delle conversioni della vecchia app: una pagina, cento righe di LaTeX, cento
// di testo; un compito dell'agente costa quanto la conversione di ciò che legge, più una base (legge la lezione, compila).
// Una lezione nuova ha in più un costo fisso, misurato con il modello vero il 23/11/2026 (una fonte di 15 righe: 0,09 $
// contro 0,01 stimati): il prompt della trascrizione con regole e stile, la verifica, la scaletta e il titolo, un giro sulle righe
// Una parte di un piano dell'agente (un ritocco a una lezione), misurata lo stesso giorno: 0,10 $ per una sezione di cinque
// voci (stimata 0,95 con la base dei compiti e una pagina per voce); qui con un po' di margine.
// Un argomento nuovo fuso dall'agente da più fonti, misurato il 29/11/2026 (due fonti della stessa lezione, 220-290 righe di
// .tex e tre pagine a mano): 0,48-0,64 $, circa metà di ciò che costerebbe la conversione della stessa lettura, più poco.
// Lo stesso rapporto per la lettura dei compiti nelle lezioni del corso (non ancora misurati: AGENT_BASE resta).
constexpr double PAGE = 0.12, TEX_LINES = 0.23, TEXT_LINES = 0.08, AGENT_BASE = 0.35, LESSON_BASE = 0.08, PLAN_PART = 0.10, PLAN_ENTRY = 0.02,
                 AGENT_READ = 0.5, FUSE_BASE = 0.05;
// le correzioni imparate valgono per questo modo di stimare: cambiato il modo, ripartono
constexpr int ESTIMATE_FORMAT = 2;

QString estimatesFile() { return files::dataDir() + "/stime.json"; }

// le correzioni imparate dai lavori di prima, per qualità: {"normale": {"lessons": 1.3, "agent": 0.8}}
QJsonObject learned()
{
    const QJsonObject all = files::readObject(estimatesFile());
    return all.value("versione").toInt() == ESTIMATE_FORMAT ? all : QJsonObject{};
}
}

bool setField(const Project &project, const QString &quality, const QString &id, const QString &list, int index, const QString &key,
              const QJsonValue &value)
{
    static const QHash<QString, QStringList> values{{"comuni", {"one", "both", "skip", "update"}}, {"versioni", {"porta", "nuovo", "salta"}},
                                                    {"tolti", {"chiedi", "tieni"}}, {"uniti", {"one", "both", "skip"}}};
    QJsonObject plan = plans::load(project, id);
    QJsonArray items = plan.value(list).toArray();
    if (index < 0 || index >= items.size() || !QStringList{"comuni", "destinazioni", "versioni", "salta", "tolti", "uniti"}.contains(list))
        return false;
    // le parti da saltare che l'utente tiene: solo concetti di quella voce
    const auto keeps = [&] {
        const QJsonArray concepts = items.at(index).toObject().value("concepts").toArray();
        const QJsonArray ids = value.toArray();
        return std::all_of(ids.begin(), ids.end(), [&](const QJsonValue &c) { return concepts.contains(c); });
    };
    // una data dedotta si toglie (il concetto resta senza data)
    const bool undated = list == "uniti" && key == "date" && value.toString().isEmpty() && items.at(index).toObject().contains("date_from");
    const bool allowed = (key == "valore" && values.value(list).contains(value.toString())) || (list == "destinazioni" && (key == "fare" || key == "nota"))
                         || (list == "salta" && key == "tieni" && keeps()) || undated;
    if (!allowed)
        return false;
    QJsonObject item = items.at(index).toObject();
    item[key] = value;
    if (undated) {                                     // anche nei concetti del piano, che il piano legge per le lezioni
        item.remove("date_from");
        QJsonObject concepts = plan.value("concetti").toObject();
        QJsonObject c = concepts.value(item.value("id").toString()).toObject();
        c["date"] = QString();
        concepts[item.value("id").toString()] = c;
        plan["concetti"] = concepts;
    }
    items[index] = item;
    plan[list] = items;
    if (key != "nota") {                               // ciò che «Avvia» farà è cambiato: la stima lo segue
        const Estimate guess = estimate(project, plan, quality);
        plan["stima"] = guess.total();
        plan["stima_parti"] = QJsonObject{{"lezioni", guess.lessons}, {"agente", guess.agent}};
    }
    return plans::save(project, id, plan);
}

Estimate estimate(const Project &project, const QJsonObject &twoSteps, const QString &quality)
{
    const QJsonObject plan = flatten(twoSteps);
    const double factor = quality == "veloce" ? 0.45 : quality == "massima" ? 2.5 : 1.0;
    QHash<QString, QJsonObject> sources;
    for (const QJsonValue &v : plan.value("fonti").toArray())
        sources.insert(v.toObject().value("key").toString(), v.toObject());
    QSet<QString> course;
    for (const QJsonValue &v : plan.value("corso").toArray())
        course.insert(v.toObject().value("key").toString());
    const QJsonObject concepts = plan.value("concetti").toObject();
    // quanto costa leggere e scrivere dei concetti del materiale nuovo, come li legge la conversione: le righe, e le pagine
    // una volta sola per fonte (prepare ritaglia ogni pagina una volta); `files` quanti pezzi ne fa prepare (i testi in un
    // .tex solo, le pagine in un PDF per fonte)
    auto cost = [&](const QJsonArray &ids, int *files = nullptr) {
        double out = 0;
        QHash<QString, QSet<int>> pages;
        bool text = false;
        for (const QJsonValue &v : ids) {
            const QString id = v.toString();
            const QJsonObject c = concepts.value(id).toObject(), source = sources.value(holderOf(id));
            if (source.isEmpty())                      // un concetto del corso: non si riscrive
                continue;
            const int from = c.value("from").toInt(), to = qMax(from, c.value("to").toInt());
            if (source.value("pagine").toBool()) {
                for (int p = qMax(1, from); p <= to; ++p)
                    pages[holderOf(id)].insert(p);
            } else {
                text = true;
                out += (Pages::kindOf(source.value("source").toString()) == "tex" ? TEX_LINES : TEXT_LINES) * (to - from + 1) / 100.0;
            }
        }
        for (const QSet<int> &taken : std::as_const(pages))
            out += PAGE * taken.size();
        if (files)
            *files = int(pages.size()) + (text ? 1 : 0);
        return out;
    };
    // i concetti nuovi da fondere in uno (una versione sola fra fonti diverse, fuori dal corso): l'agente, non la conversione
    QSet<QString> joined;
    for (const QJsonValue &v : plan.value("comuni").toArray()) {
        const QJsonObject g = v.toObject();
        if (g.value("valore").toString() == "one" && !course.contains(holderOf(g.value("ospite").toString())) && g.value("items").toArray().size() > 1)
            for (const QJsonValue &id : g.value("items").toArray())
                joined.insert(id.toString());
    }
    Estimate e;
    QSet<QString> touched;                             // le lezioni del corso che l'agente tocca: un compito ciascuna
    for (const QJsonValue &v : plan.value("destinazioni").toArray()) {
        const QJsonObject d = v.toObject();
        if (!d.value("fare").toBool(true))
            continue;
        const QJsonArray ids = d.value("concepts").toArray();
        if (d.value("into").toString() == "new") {     // come in prepare: un pezzo solo, senza istruzioni né fusioni, lo converte
            int files = 0;
            const double reading = cost(ids, &files);
            const bool fuse = files > 1 || !d.value("nota").toString().trimmed().isEmpty()
                              || std::any_of(ids.begin(), ids.end(), [&](const QJsonValue &id) { return joined.contains(id.toString()); });
            if (fuse)
                e.agent += FUSE_BASE + AGENT_READ * reading;
            else
                e.lessons += LESSON_BASE + reading;
        } else {
            e.agent += AGENT_READ * cost(ids);
            touched.insert(d.value("into").toString());
        }
    }
    for (const QJsonValue &v : plan.value("comuni").toArray()) {        // una versione sola, in una lezione del corso
        const QJsonObject g = v.toObject();
        const QString host = holderOf(g.value("ospite").toString());
        if ((g.value("valore").toString() == "one" || g.value("valore").toString() == "update") && course.contains(host)) {
            e.agent += AGENT_READ * cost(g.value("items").toArray());
            touched.insert(host);
        }
    }
    e.agent += AGENT_BASE * touched.size();
    if (plan.value("formato").toString() != "concetti")   // un piano dell'agente: un compito per sezione con voci da fare
        for (const QJsonValue &s : plan.value("sezioni").toArray()) {
            int entries = 0;
            for (const QJsonValue &v : s.toObject().value("voci").toArray())
                entries += v.toObject().value("fare").toBool() ? 1 : 0;
            if (entries > 0)
                e.agent += PLAN_PART + PLAN_ENTRY * entries;
        }
    const QJsonObject correction = learned().value(quality.isEmpty() ? QStringLiteral("normale") : quality).toObject();
    e.lessons *= factor * correction.value("lessons").toDouble(1.0);
    e.agent *= factor * correction.value("agent").toDouble(1.0);
    return e;
}

void learn(const QString &quality, const Estimate &estimated, const Estimate &spent)
{
    QJsonObject all = learned();
    const QString key = quality.isEmpty() ? QStringLiteral("normale") : quality;
    QJsonObject mine = all.value(key).toObject();
    // a metà strada fra la correzione di prima e quella che questo lavoro chiede: un lavoro strano non sposta tutto
    auto adjust = [&](const char *part, double guessed, double real) {
        if (guessed < 0.02 || real <= 0)
            return;
        const double before = mine.value(QLatin1String(part)).toDouble(1.0);
        const double ratio = qBound(0.2, real / guessed, 5.0);
        mine[QLatin1String(part)] = qBound(0.1, before * (0.5 + 0.5 * ratio), 10.0);
    };
    adjust("lessons", estimated.lessons, spent.lessons);
    adjust("agent", estimated.agent, spent.agent);
    all[key] = mine;
    all["versione"] = ESTIMATE_FORMAT;
    files::writeObject(estimatesFile(), all);
}

}
