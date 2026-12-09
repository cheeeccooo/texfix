#include "core/Layout.h"
#include "core/Figures.h"

#include "core/Blocks.h"
#include "core/Compiler.h"
#include "core/Files.h"
#include "core/Job.h"
#include "core/Snippets.h"
#include "core/SyncTex.h"
#include "core/Tools.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <optional>
#include <QThread>
#include <atomic>
#include <thread>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QRegularExpression>

namespace tx::layout {

namespace {
// Una prova sulla lezione: scrive `candidate` e chiede a `judge` se regge (di solito compila e guarda dove cadono le cose);
// se no, o se qualcosa si rompe (anche «Ferma»), la lezione torna `previous`. Vero se la prova resta.
bool attempt(const QString &path, const QString &previous, const QString &candidate, const std::function<bool()> &judge)
{
    files::write(path, candidate);
    bool good = false;
    try {
        good = judge();
    } catch (...) {
        files::write(path, previous);
        throw;
    }
    if (!good)
        files::write(path, previous);
    return good;
}

const char *const REGISTRY = "salvataggi/impaginazione.json";

QJsonObject registry(const Project &project) { return files::readObject(project.path(REGISTRY)); }
// Solo la voce della lezione `file`, nel registro come è adesso: più lezioni si impaginano insieme, e ognuna riscrive
// solo la sua (sotto il lucchetto di files::updateObject).
void saveRegistry(const Project &project, const QString &file, const QJsonObject &o)
{
    files::updateObject(project.path(REGISTRY), [&](QJsonObject &now) {
        if (o.contains(file))
            now[file] = o.value(file);
        else
            now.remove(file);
    });
}

// La lezione senza ciò che vi scrive il programma per ricordare: le righe dell'impaginazione, e il segno di una figura
// («% img src4-02» in fondo alla riga del suo \begin). Così dare il segno alle figure non cambia la lezione da impaginare.
QStringList withoutSigns(const QStringList &lines)
{
    QStringList out;
    for (const QString &line : lines)
        if (!line.trimmed().endsWith(QLatin1String("% impaginazione")))
            out << blocks::withoutFigureSign(line);
    return out;
}
// L'impronta della lezione senza le mosse dell'impaginazione: cambia solo se cambia il contenuto.
QString contentHash(const QString &text)
{
    return files::footprint(withoutSigns(text.split('\n')).join('\n').toUtf8(), 16);
}

// La lezione com'era quando è stata misurata (senza le mosse), con la sua impronta nel nome: quando cambia dice da dove.
// Si tengono le ultime, perché annullare una scelta può riportare il registro a un'impronta di prima. Sono fra ciò che si
// rifà: se manca, la lezione si considera cambiata tutta.
QString measuredPath(const Project &project, const QString &file, const QString &hash)
{
    return project.path(QStringLiteral("build/impaginazione/%1/misurata-%2.tex").arg(QFileInfo(file).completeBaseName(), hash));
}
// La lezione è misurata così com'è: l'impronta nel registro, il testo accanto (con le mosse: changedBlocks vi guarda gli
// a capo che c'erano).
void stamp(const Project &project, const QString &file, QJsonObject *entry, const QString &text)
{
    const QString hash = contentHash(text);
    (*entry)["impronta"] = hash;
    entry->remove("da_rifare");
    const QString path = measuredPath(project, file, hash);
    files::write(path, text);
    const QDir dir = QFileInfo(path).dir();
    const QStringList all = dir.entryList({"misurata-*.tex"}, QDir::Files, QDir::Time);
    for (qsizetype i = 12; i < all.size(); ++i)
        QFile::remove(dir.filePath(all[i]));
}

// L'impronta della lezione così com'è, mosse comprese: le pagine in piccolo del «dopo» si fanno da questo testo.
QString textHash(const QString &text)
{
    return files::footprint(text.toUtf8(), 16);
}


// Una riga in cui finisce una formula in display (gli stessi ambienti che conosce core/Fix).
const QRegularExpression &displayEnd()
{
    static const QRegularExpression re = snippets::displayEdge(false);
    return re;
}

// La riga in cui mettere l'a capo pagina per portare il blocco in cima: prima del suo marcatore e dei titoli che lo aprono.
int groupStart(const QStringList &lines, const blocks::Block &block)
{
    int at = (block.marker ? block.marker : block.line) - 1;           // indice da 0
    while (at > 0) {
        const QString above = lines[at - 1].trimmed();
        // un \paragraph solo sulla sua riga è il titolo di ciò che segue
        if (above.isEmpty() || blocks::opens(above) || above.startsWith("\\paragraph"))
            --at;
        else
            break;
    }
    while (at < lines.size() && lines[at].trimmed().isEmpty())
        ++at;
    return at;
}

QString nameOf(const Placed &p, const Style &style) { return blockName(style, p.kind, p.title); }

QJsonObject toJson(const Move &m)
{
    return {{"blocco", m.block}, {"che_cosa", m.what}, {"vuoto", m.hole}, {"stato", m.state}, {"segno", m.sign}, {"dopo", m.after}, {"fino", m.until}, {"origine", m.origin.isEmpty() ? m.state : m.origin}, {"invariata", m.same}};
}

// Un'unità che non si spezza (una figura, un riquadro che lo stile dice intero) sta tutta dove sta la sua ultima riga:
// la sua prima riga può lasciare un segno in fondo alla colonna di prima (lo spazio che la precede), e non vuol dire niente.
bool unbreakable(const Style &style, const QString &kind)
{
    if (kind == "figura")
        return true;
    const Style::Environment *env = style.environment(kind);
    return env && !env->breaks;
}

// Dove sta il testo nelle pagine di una lezione compilata, e dove cade una sua riga.
struct Geometry {
    QString pdf;
    double textTop = 0, textHeight = 1, pageWidth = 1, pageHeight = 1;
    bool twoColumns = false;
    bool written = false;                              // l'area del testo l'ha scritta il documento (texfix.sty, nel log)
};
Geometry geometryOf(const Project &project, const Style &style, const QString &lesson)
{
    Geometry g;
    g.pdf = Compiler::pdfOf(project, lesson);
    g.twoColumns = style.twoColumns();
    static const QRegularExpression size(R"(Page size:\s+([\d.]+) x ([\d.]+))"), text(R"(TEXFIX pagina: alto (-?[\d.]+)pt, testo ([\d.]+)pt)");
    // la misura della pagina: pdfinfo è un processo, e l'impaginazione la chiede a ogni prova; si ricorda per PDF
    static QMutex lock;
    static QHash<QString, std::pair<double, double>> sizes;
    const QFileInfo info(g.pdf);
    const QString key = QStringLiteral("%1 %2 %3").arg(g.pdf).arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size());
    std::optional<std::pair<double, double>> known;
    {
        const QMutexLocker locked(&lock);
        if (const auto it = sizes.constFind(key); it != sizes.cend())
            known = *it;
    }
    if (!known) {
        const auto s = size.match(tools::run("pdfinfo", {g.pdf}, project.root()).text);
        known = std::pair{qMax(1.0, s.captured(1).toDouble()), qMax(1.0, s.captured(2).toDouble())};
        const QMutexLocker locked(&lock);
        if (sizes.size() > 1000)
            sizes.clear();
        sizes.insert(key, *known);
    }
    g.pageWidth = known->first;
    g.pageHeight = g.textHeight = known->second;
    if (const auto m = text.match(files::read(g.pdf.chopped(4) + ".log")); m.hasMatch()) {
        g.textTop = m.captured(1).toDouble() * 72.0 / 72.27;
        g.textHeight = qMax(1.0, m.captured(2).toDouble() * 72.0 / 72.27);
        g.written = true;
    }
    return g;
}
struct Where {
    bool ok = false;
    int slot = 0;                                      // la pagina, o la colonna
    double bottom = 0;                                 // quanto è scesa la riga nella colonna, fra 0 e 1
};
// Un segno dentro l'area del testo (non intestazione né piè di pagina), e dove sta: pagina o colonna, e quanto è sceso.
bool inText(const Geometry &g, const synctex::Spot &s) { return s.y >= g.textTop - 2 && s.y + s.height <= g.textTop + g.textHeight + 2; }
Where whereOf(const Geometry &g, const synctex::Spot &s)
{
    return {true, g.twoColumns ? s.page * 2 + (s.x > g.pageWidth / 2 ? 1 : 0) : s.page, qBound(0.0, (s.y + s.height - g.textTop) / g.textHeight, 1.0)};
}
// Il segno che una riga lascia nel testo. Una riga durante la quale la pagina si chiude si prende anche l'intestazione e il
// piè di pagina: quei segni, fuori dall'area del testo, non contano.
synctex::Spot spotOf(const Project &project, const Geometry &g, const QString &lesson, int line)
{
    for (const synctex::Spot &s : synctex::allToPdf(project.root(), g.pdf, lesson, line))
        if (inText(g, s))
            return s;
    return {};
}
Where whereIs(const Project &project, const Geometry &g, const QString &lesson, int line)
{
    const synctex::Spot s = spotOf(project, g, lesson, line);
    if (!s.ok)
        return {};
    return whereOf(g, s);
}
// Dove finisce ciò che una riga lascia nel PDF: il suo segno più avanti (una formula lascia anche, in fondo alla colonna di
// prima, lo spazio che la precede).
Where whereEnds(const Project &project, const Geometry &g, const QString &lesson, int line)
{
    Where best;
    for (const synctex::Spot &s : synctex::allToPdf(project.root(), g.pdf, lesson, line)) {
        if (!inText(g, s))
            continue;
        const Where w = whereOf(g, s);
        if (!best.ok || w.slot > best.slot || (w.slot == best.slot && w.bottom > best.bottom))
            best = w;
    }
    return best;
}
// Dove comincia ciò che una riga lascia nel PDF: il suo segno più indietro. Una riga del sorgente che va su due colonne
// SyncTeX non la elenca per forza dall'inizio: whereIs può dire la colonna dopo.
Where whereStarts(const Project &project, const Geometry &g, const QString &lesson, int line)
{
    Where best;
    for (const synctex::Spot &s : synctex::allToPdf(project.root(), g.pdf, lesson, line)) {
        if (!inText(g, s))
            continue;
        const Where w = whereOf(g, s);
        if (!best.ok || w.slot < best.slot || (w.slot == best.slot && w.bottom < best.bottom))
            best = w;
    }
    return best;
}
// Il segno più alto che le righe di un'unità lasciano nel PDF: per ciò che non si spezza è l'unità stessa (il disegno, il
// riquadro), dovunque siano finiti gli spazi che la precedono.
synctex::Spot tallest(const Project &project, const Geometry &g, const QString &lesson, int line, int lastLine)
{
    synctex::Spot best;
    const int step = qMax(1, (lastLine - line + 1) / 24);
    for (int k = line; k <= lastLine; k += step)
        for (const synctex::Spot &s : synctex::allToPdf(project.root(), g.pdf, lesson, k))
            if ((!best.ok || s.height > best.height) && inText(g, s))
                best = s;
    return best;
}
// Dove comincia un'unità: per ciò che non si spezza, dove sta lei per intero (`lastLine`: la riga che la chiude).
Where unitWhere(const Project &project, const Style &style, const Geometry &g, const QString &lesson, const QString &kind, int line, int lastLine)
{
    if (!unbreakable(style, kind))
        return whereIs(project, g, lesson, line);
    const synctex::Spot s = tallest(project, g, lesson, line, lastLine);
    return s.ok ? whereOf(g, s) : whereIs(project, g, lesson, line);
}
}

namespace {
const char *const CLOSE_SIGN = "}% impaginazione";    // la riga che chiude la misura di una figura

// La riga di una mossa nella lezione: il marcatore del blocco (at), dove finisce il blocco (end, al marcatore dopo), e la
// riga del segno (sign), prima del blocco per un a capo o un allungamento (above), dentro per uno spezzamento o una misura
// (wraps: una riga apre, una chiude). -1 dove non c'è.
struct SignAt {
    int at = -1, end = 0, sign = -1;
    bool above = false, wraps = false;
};
SignAt findSign(const QStringList &lines, const QString &block, const QString &written, bool inside = false)
{
    SignAt out;
    for (int k = 0; k < lines.size() && out.at < 0; ++k)
        if (const auto m = blocks::markerOf(lines[k]); m && m->id == block)
            out.at = k;
    if (out.at < 0)
        return out;
    out.above = !inside && (written.trimmed().startsWith("\\newpage") || written.trimmed().startsWith("\\enlargethispage"));
    out.wraps = written.contains("\\scalebox");
    out.end = out.at + 1;
    while (out.end < lines.size() && !blocks::markerOf(lines[out.end]))
        ++out.end;
    for (int k = out.above ? qMax(0, out.at - 10) : out.at; k < (out.above ? out.at : out.end) && out.sign < 0; ++k)
        if (lines[k].trimmed() == written.trimmed())
            out.sign = k;
    return out;
}
// Toglie la riga della mossa (e quella che chiude una misura); delle due righe vuote attorno ne resta una.
void removeSign(QStringList &lines, const SignAt &at)
{
    if (at.sign < 0)
        return;
    lines.removeAt(at.sign);
    for (int k = at.sign; at.wraps && k < at.end - 1 && k < lines.size(); ++k)
        if (lines[k].trimmed() == QLatin1String(CLOSE_SIGN)) {
            lines.removeAt(k);
            break;
        }
    if (!at.above && at.sign < lines.size() && at.sign > 0 && lines[at.sign].trimmed().isEmpty() && lines[at.sign - 1].trimmed().isEmpty())
        lines.removeAt(at.sign);
}

// Le mosse di più righe o che spostano un blocco:
// - lo spazio verticale, `\vspace{-1mm} % impaginazione` prima di alcune formule di un riquadro: la stessa riga più volte;
// - lo spostamento di una figura vicino a dove se ne parla: al suo posto resta una riga per rimetterla (placeholder).
// Dove vanno le righe di una mossa dentro il blocco lo dice `after`: il testo della riga dopo cui va (uno spezzamento),
// o «+N» per riga, la riga (contata dal marcatore, nel testo senza la mossa) prima della quale va.
QString placeholder(const QString &block) { return QStringLiteral("% qui stava %1, spostato vicino a dove se ne parla % impaginazione").arg(block); }
bool relocation(const QString &written) { return written.startsWith(QLatin1String("% qui stava ")); }

// Il blocco dal suo marcatore all'ultima riga sua, [first, end) da 0: senza le righe vuote, i titoli e le mosse che
// aprono il blocco dopo.
std::pair<int, int> spanOf(const QStringList &lines, const QString &block)
{
    int at = -1;
    for (int k = 0; k < lines.size() && at < 0; ++k)
        if (const auto m = blocks::markerOf(lines[k]); m && m->id == block)
            at = k;
    if (at < 0)
        return {-1, -1};
    int end = at + 1;
    while (end < lines.size() && !blocks::markerOf(lines[end]))
        ++end;
    auto opensNext = [](const QString &line) { return blocks::opens(line) && !line.trimmed().startsWith(QLatin1String("\\label")); };
    while (end - 1 > at && (lines[end - 1].trimmed().isEmpty() || opensNext(lines[end - 1])
                            || lines[end - 1].trimmed().endsWith(QLatin1String("% impaginazione"))))
        --end;
    return {at, end};
}

// Un blocco che si sposta (una figura): dal marcatore a dove si chiude il suo ambiente, con la didascalia e l'etichetta
// che lo seguono. Il testo dopo, anche senza un marcatore suo, resta dov'è.
std::pair<int, int> unitSpan(const QStringList &lines, const QString &block)
{
    const auto [at, end] = spanOf(lines, block);
    int k = at + 1;
    while (at >= 0 && k < end && lines[k].trimmed().isEmpty())
        ++k;
    if (at < 0 || k >= end || !lines[k].trimmed().startsWith(QLatin1String("\\begin")))
        return {at, end};
    int depth = 0, j = k;
    for (; j < lines.size(); ++j) {
        depth += environmentBalance(lines[j]);
        if (depth <= 0)
            break;
    }
    int last = qMin(j + 1, int(lines.size()));
    while (last < lines.size() && (lines[last].trimmed().startsWith(QLatin1String("\\caption")) || lines[last].trimmed().startsWith(QLatin1String("\\label")))) {
        int open = braceBalance(lines[last]);
        ++last;
        while (open > 0 && last < lines.size())
            open += braceBalance(lines[last++]);
    }
    return {at, last};
}

// Toglie un blocco dalle righe (e una delle due righe vuote che restano attorno); restituisce le sue righe.
QStringList cut(QStringList &lines, int at, int end, const QString &leave = {})
{
    const QStringList body = lines.mid(at, end - at);
    lines.remove(at, end - at);
    if (!leave.isEmpty())
        lines.insert(at, leave);
    else if (at > 0 && at < lines.size() && lines[at].trimmed().isEmpty() && lines[at - 1].trimmed().isEmpty())
        lines.removeAt(at);
    return body;
}

// Mette le righe dopo la riga `after` (da 0), fra righe vuote.
void paste(QStringList &lines, int after, const QStringList &body)
{
    QStringList put = body;
    if (after + 1 >= lines.size() || !lines[after + 1].trimmed().isEmpty())
        put << QString();
    if (!lines[after].trimmed().isEmpty())
        put.prepend(QString());
    for (qsizetype i = put.size() - 1; i >= 0; --i)
        lines.insert(after + 1, put[i]);
}

// Toglie la mossa dalle righe: la riga (o le righe) che ha scritto, o rimette il blocco spostato. Falso se non c'era.
bool unapply(QStringList &lines, const QString &block, const QString &written, const QString &after)
{
    if (relocation(written)) {
        if (lines.indexOf(written) < 0)
            return false;
        const auto [at, end] = unitSpan(lines, block);
        if (at < 0)
            return false;
        const QStringList body = cut(lines, at, end);
        const int p = int(lines.indexOf(written));
        lines.removeAt(p);
        for (qsizetype i = body.size() - 1; i >= 0; --i)   // dov'era, con le righe vuote che aveva attorno
            lines.insert(p, body[i]);
        return true;
    }
    if (after.startsWith('+')) {                           // le righe dentro il blocco, anche più di una
        const auto [at, end] = spanOf(lines, block);
        bool any = false;
        for (int k = end - 1; at >= 0 && k > at; --k)
            if (lines[k].trimmed() == written.trimmed()) {
                lines.removeAt(k);
                any = true;
            }
        return any;
    }
    const SignAt found = findSign(lines, block, written, !after.isEmpty());
    if (found.sign < 0)
        return false;
    removeSign(lines, found);
    return true;
}
}

QList<Placed> measure(const Project &project, const Style &style, const QString &lesson, JobControl *control, QString *failure)
{
    QList<Placed> out;
    const BuildResult built = Compiler::compileSync(project, lesson, control);
    if (failure)
        *failure = built.failure.isEmpty() && built.hasErrors() ? QStringLiteral("La lezione ha errori di compilazione: prima vanno sistemati.") : built.failure;
    if (!built.failure.isEmpty() || built.hasErrors())
        return out;
    const Geometry geometry0 = geometryOf(project, style, lesson);   // una volta: la pagina e l'area del testo
    const double pageHeight = geometry0.pageHeight;
    // su due colonne ciò che conta è la colonna: la prima e la seconda di ogni pagina, in fila
    auto slot = [&](const synctex::Spot &s) { return whereOf(geometry0, s).slot; };
    const QStringList lines = files::read(project.path(lesson)).split('\n');

    // dove cade una riga del sorgente; se quella non lascia segno nel PDF, una vicina. Le righe vuote (e i commenti) non
    // contano: SyncTeX le mette dove comincia ciò che le segue, magari nella colonna dopo
    auto spot = [&](int line, int step, int until) {
        for (int k = 0; k < 4 && line >= 1 && line <= lines.size() && line != until + step; line += step) {
            if (const QString t = lines[line - 1].trimmed(); t.isEmpty() || t.startsWith('%'))
                continue;
            ++k;
            if (control)
                control->check();
            const synctex::Spot s = spotOf(project, geometry0, lesson, line);
            if (s.ok)
                return s;
        }
        return synctex::Spot();
    };
    struct Raw {
        Placed placed;
        double y = 0;
    };
    QList<Raw> raw;
    double textTop = pageHeight, textBottom = 0;
    for (const blocks::Block &block : blocks::parse(lines.join('\n'), style.units())) {
        const bool unit = block.kind != "testo";
        const synctex::Spot first = spot(block.line, +1, block.endLine);
        const synctex::Spot last = spot(unit && block.endLine > block.line ? block.endLine - 1 : block.endLine, -1, block.line);
        if (!first.ok || !last.ok)
            continue;
        textTop = qMin(textTop, first.y);
        textBottom = qMax(textBottom, last.y + last.height);
        // ciò che non si spezza sta tutto dove sta la sua fine
        if (unbreakable(style, block.kind)) {
            const synctex::Spot whole = tallest(project, geometry0, lesson, block.line, block.endLine);
            if (whole.ok)
                raw << Raw{Placed{block.id, block.kind, block.title, block.line, slot(whole), slot(whole), 0}, whole.y};
            continue;
        }
        raw << Raw{Placed{block.id, block.kind, block.title, block.line, slot(first), slot(last), 0}, first.y};
    }
    // dove sta il testo nella pagina lo dice il documento stesso, nel log (texfix.sty); senza, ciò che si è visto
    if (geometry0.written) {
        textTop = geometry0.textTop;
        textBottom = textTop + geometry0.textHeight;
    }
    const double textHeight = qMax(1.0, textBottom - textTop);
    for (Raw &r : raw) {
        r.placed.top = qBound(0.0, (r.y - textTop) / textHeight, 1.0);
        out << r.placed;
    }
    return out;
}

bool needed(const Project &project, const QString &file)
{
    const QString text = files::read(project.path(file));
    if (!blocks::hasMarkers(text) && !text.trimmed().isEmpty())
        return true;                                   // nessun marcatore: non è mai stata misurata davvero
    const QJsonObject entry = registry(project).value(file).toObject();
    return entry.value("da_rifare").toBool() || entry.value("impronta").toString() != contentHash(text);
}

bool known(const Project &project, const QString &file) { return registry(project).contains(file); }

QList<Move> moves(const Project &project, const QString &file)
{
    QList<Move> out;
    QHash<QString, int> where;
    const QStringList lines = files::read(project.path(file)).split('\n');
    for (int i = 0; i < lines.size(); ++i)
        if (const auto m = blocks::markerOf(lines[i]))
            where.insert(m->id, i + 1);
    for (const QJsonValue &v : registry(project).value(file).toObject().value("mosse").toArray()) {
        const QJsonObject o = v.toObject();
        out << Move{file, o.value("blocco").toString(), o.value("che_cosa").toString(), o.value("vuoto").toDouble(), o.value("stato").toString(),
                    where.value(o.value("blocco").toString()), o.value("segno").toString(QString::fromUtf8(SIGN)), o.value("dopo").toString(), o.value("fino").toString(), o.value("origine").toString(o.value("stato").toString()), o.value("invariata").toBool()};
    }
    return out;
}

int toReview(const Project &project, const QString &file)
{
    int n = 0;
    for (const Move &m : moves(project, file))
        n += m.pending();
    return n;
}

namespace {
// Spezzare un riquadro in un punto scelto: l'ultima cucitura (una riga vuota fra due paragrafi, al primo livello del
// riquadro) prima del punto in cui il riquadro passa alla colonna dopo. Resta se, ricompilata, ciò che segue la
// cucitura comincia nella colonna nuova e il vuoto lasciato è piccolo. Scrive la mossa in `move` e dice se è rimasta.
bool breakInside(const Project &project, const Style &style, const QString &file, const QString &blockId, JobControl *control, Move *move)
{
    const QString path = project.path(file), before = files::read(path);
    QStringList lines = before.split('\n');
    blocks::Block block;
    for (const blocks::Block &b : blocks::parse(before, style.units()))
        if (b.id == blockId)
            block = b;
    const Style::Environment *env = style.environment(block.kind);
    if (block.id.isEmpty() || !env || !env->breaks || style.breakCommand.isEmpty() || block.endLine - block.line < 4)
        return false;
    // il PDF dev'essere quello di queste righe: una prova fatta prima (l'a capo, poi tolto) l'ha lasciato diverso
    if (Compiler::compileSync(project, file, control).hasErrors())
        return false;
    const Geometry g = geometryOf(project, style, file);
    const Where start = whereStarts(project, g, file, block.line);
    if (!start.ok)
        return false;
    // la prima riga del riquadro che finisce nella colonna dopo (le colonne crescono con le righe: si cerca a metà). Una
    // riga del sorgente può essere un paragrafo intero a cavallo delle due colonne: è lei che passa, e la cucitura giusta
    // è quella prima di lei; contata dove comincia, si spezzerebbe dopo e la colonna nuova resterebbe quasi vuota
    int low = block.line, high = block.endLine - 1;
    while (low < high) {
        if (control)
            control->check();
        const int middle = (low + high) / 2;
        Where w;
        for (int line = middle; line >= low && !w.ok; --line)      // una riga che non lascia segno: quella prima
            if (const QString t = lines[line - 1].trimmed(); !t.isEmpty() && !t.startsWith('%'))
                w = whereEnds(project, g, file, line); // una riga vuota SyncTeX la mette dove comincia ciò che segue: la
                                                       // cucitura su cui cade già il salto sembrerebbe oltre, e si
                                                       // spezzerebbe alla cucitura prima lasciando un vuoto
        if (w.ok && w.slot > start.slot)
            high = middle;
        else
            low = middle + 1;
    }
    // le cuciture: righe vuote al primo livello del riquadro, non nel suo primo 7%
    QList<int> seams;
    int depth = 0;
    for (int line = block.line; line < low; ++line) {
        depth += environmentBalance(lines[line - 1]);
        if (depth == 1 && lines[line - 1].trimmed().isEmpty() && !lines[line - 2].trimmed().isEmpty()
            && line - block.line >= qMax(2, int(0.07 * (block.endLine - block.line))))
            seams << line;
    }
    // dall'ultima cucitura all'indietro: se quella non regge (ciò che segue non passa oltre) si prova quella prima
    const QStringList original = lines;
    for (int tries = 0; tries < 3 && !seams.isEmpty(); ++tries) {
        const int seam = seams.takeLast();
        lines = original;
        int last = seam - 1;                           // l'ultima riga piena prima della cucitura
        while (last > block.line && lines[last - 1].trimmed().isEmpty())
            --last;
        const QString sign = indentOf(lines[last - 1]) + style.breakCommand + " % impaginazione";
        lines.insert(seam, sign);                      // fra due righe vuote
        lines.insert(seam + 1, QString());
        double hole = 1;
        const bool good = attempt(path, before, lines.join('\n'), [&] {
            if (Compiler::compileSync(project, file, control).hasErrors())
                return false;
            const Geometry after = geometryOf(project, style, file);
            const Where tail = whereEnds(project, after, file, last);
            Where head;
            for (int line = seam + 3; line <= seam + 6 && line <= lines.size() && !head.ok; ++line)
                head = whereStarts(project, after, file, line);
            hole = tail.ok ? 1 - tail.bottom : 1;
            return tail.ok && head.ok && head.slot > tail.slot && hole <= HOLE_OK;
        });
        if (!good) {
            if (hole > HOLE_OK && hole < 1)
                break;                                 // già troppo vuoto: più indietro è peggio
            continue;
        }
        move->hole = hole;
        move->sign = sign;
        move->after = lines[last - 1];
        return true;
    }
    return false;
}
}

namespace {
QString shotBase(const Project &project, const QString &file, const QString &block, const QString &which)
{
    return project.path(QStringLiteral("build/impaginazione/%1/%2-%3").arg(QFileInfo(file).completeBaseName(), block, which));
}
// La risoluzione delle pagine in piccolo: nella scheda una pagina è alta quanto la vista.
constexpr int SHOT_DPI = 110;
// Le pagine in piccolo di una base, per numero di pagina: solo «<base>-<numero>.png». Un servizio che sincronizza la
// cartella (iCloud) vi lascia copie come «<base>-03 2.png»: non sono pagine.
QMap<int, QString> pagesOf(const QString &base)
{
    const QDir dir = QFileInfo(base).dir();
    const QString name = QFileInfo(base).fileName();
    const QRegularExpression own("^" + QRegularExpression::escape(name) + R"(-(\d+)\.png$)");
    QMap<int, QString> out;
    for (const QString &file : dir.entryList({name + "-*.png"}, QDir::Files))
        if (const auto m = own.match(file); m.hasMatch())
            out.insert(m.captured(1).toInt(), dir.filePath(file));
    return out;
}
// Le pagine in piccolo attorno a un blocco, dal PDF della lezione com'è adesso: solo quelle che servono a capire dove
// cade. Le pagine su cui sta il blocco; se comincia in cima alla prima colonna di una pagina, anche quella prima (il vuoto
// che ha lasciato); il «dopo» anche le pagine del «prima», per confrontarle. Al più tre.
void snap(const Project &project, const Style &style, const QString &file, const QString &blockId, const QString &which)
{
    const Geometry g = geometryOf(project, style, file);
    // dove sta il blocco: per ogni pagina e colonna, dalla prima all'ultima sua riga
    struct Piece { int page, column; double x, top, bottom; };
    QList<Piece> pieces;
    double margin = g.pageWidth;
    for (const blocks::Block &b : blocks::parse(files::read(project.path(file)), style.units())) {
        if (b.id != blockId)
            continue;
        const int step = qMax(1, (b.endLine - b.line + 1) / 150);
        for (int line = b.line; line <= b.endLine; line += step) {
            const synctex::Spot s = synctex::toPdf(project.root(), g.pdf, file, line);
            // una riga che non lascia segno nel testo (un comando, un'etichetta) può finire fuori dall'area del testo: non conta
            if (!s.ok || !inText(g, s))
                continue;
            const int column = g.twoColumns && s.x > g.pageWidth / 2 ? 1 : 0;
            if (column == 0)
                margin = qMin(margin, s.x);
            bool found = false;
            for (Piece &p : pieces)
                if (p.page == s.page && p.column == column) {
                    p.x = qMin(p.x, s.x);
                    p.top = qMin(p.top, s.y);
                    p.bottom = qMax(p.bottom, s.y + s.height);
                    found = true;
                }
            if (!found)
                pieces << Piece{s.page, column, s.x, s.y, s.y + s.height};
        }
    }
    if (margin >= g.pageWidth / 2)
        margin = g.pageWidth * 0.08;
    // le pagine del blocco: un filo (meno di 9 punti) non è un pezzo del blocco, se ce n'è uno vero
    const bool tall = std::any_of(pieces.cbegin(), pieces.cend(), [](const Piece &p) { return p.bottom - p.top >= 9; });
    int first = 0, last = 0;
    std::optional<Piece> opening;                      // il primo pezzo: la pagina e la colonna più in alto
    for (const Piece &p : std::as_const(pieces)) {
        if (tall && p.bottom - p.top < 9)
            continue;
        if (!opening || p.page < opening->page || (p.page == opening->page && p.column < opening->column))
            opening = p;
        first = opening->page;
        last = qMax(last, p.page);
    }
    if (opening && opening->column == 0 && opening->top < g.textTop + 0.06 * g.textHeight && first > 1)
        --first;                                       // in cima alla pagina: si vede anche dove finiva la pagina prima
    const QString base = shotBase(project, file, blockId, which);
    const QDir dir = QFileInfo(base).dir();
    QDir().mkpath(dir.path());
    if (which == "dopo" && first > 0) {
        const QMap<int, QString> before = pagesOf(shotBase(project, file, blockId, "prima"));
        if (!before.isEmpty()) {
            first = qMin(first, before.firstKey());
            last = qMax(last, before.lastKey());
        }
    }
    last = qMin(last, first + 2);
    for (const QString &old : dir.entryList({QFileInfo(base).fileName() + "-*.png"}, QDir::Files))
        QFile::remove(dir.filePath(old));              // anche le copie
    if (first > 0)
        tools::run("pdftoppm", {"-png", "-r", QString::number(SHOT_DPI), "-f", QString::number(first), "-l", QString::number(last), g.pdf, base}, project.root(), 30000);
    // i contorni: dove sta il blocco in ognuna delle pagine, in frazioni della pagina; la chiave è la pagina meno la prima
    const QMap<int, QString> made = pagesOf(base);
    const double pageHeight = made.isEmpty() ? 1 : qMax(1.0, QImageReader(made.first()).size().height() * 72.0 / SHOT_DPI);
    QJsonObject rects;
    for (const Piece &p : std::as_const(pieces)) {
        if (p.page < first || p.page > last || p.bottom - p.top < 9)
            continue;
        const double x0 = p.column == 0 ? margin - 5 : p.x - 5;
        const double x1 = g.twoColumns && p.column == 0 ? g.pageWidth / 2 - 6 : g.pageWidth - margin + 5;
        QJsonArray list = rects.value(QString::number(p.page - first)).toArray();
        list.append(QJsonObject{{"x", x0 / g.pageWidth}, {"y", (p.top - 3) / pageHeight}, {"w", (x1 - x0) / g.pageWidth}, {"h", (p.bottom - p.top + 7) / pageHeight}});
        rects[QString::number(p.page - first)] = list;
    }
    rects["testo"] = textHash(files::read(project.path(file)));       // da quale lezione sono fatte
    files::writeObject(base + ".json", rects);
}
// Le pagine in piccolo del prima e del dopo sono la stessa immagine: la mossa non ha cambiato ciò che si vede.
bool sameShots(const Project &project, const QString &file, const QString &block)
{
    const QString first = shotBase(project, file, block, "prima"), second = shotBase(project, file, block, "dopo");
    // le pagine che hanno tutti e due (il dopo può averne una in più: la pagina prima di un blocco arrivato in cima)
    const QMap<int, QString> before = pagesOf(first), after = pagesOf(second);
    if (std::none_of(before.keyBegin(), before.keyEnd(), [&](int page) { return after.contains(page); }))
        return false;                                  // non le stesse pagine
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (!after.contains(it.key()))
            continue;
        const QImage a = QImage(it.value()).convertToFormat(QImage::Format_Grayscale8);
        const QImage b = QImage(after.value(it.key())).convertToFormat(QImage::Format_Grayscale8);
        if (a.isNull() || a.size() != b.size())
            return false;
        qsizetype different = 0;
        for (int y = 0; y < a.height(); ++y) {
            const uchar *x = a.constScanLine(y), *z = b.constScanLine(y);
            for (int k = 0; k < a.width(); ++k)
                different += qAbs(int(x[k]) - int(z[k])) > 48;
        }
        if (different > a.width() * a.height() / 2000)  // qualche punto sì (un bordo spostato di un niente), una riga no
            return false;
    }
    return true;
}
int wideLines(const Project &project, const QString &file)
{
    return int(files::read(Compiler::pdfOf(project, file).chopped(4) + ".log").count("Overfull \\hbox"));
}
}

namespace {

// La misura di una figura: il disegno rimpicciolito quanto basta perché la figura stia con ciò che la precede invece di
// passare oltre lasciando un grande vuoto. Resta se, ricompilata, la figura comincia dove finisce il blocco di prima.
bool shrink(const Project &project, const Style &style, const QString &file, const blocks::Block &block, const blocks::Block &previous,
            JobControl *control, Move *move)
{
    const QString path = project.path(file), before = files::read(path);
    const QStringList original = before.split('\n');
    // il disegno dentro la figura, con ciò che lo avvolge (figures::drawingSpan): da dove comincia a dove finisce (indici
    // da 0); già rimpicciolito, niente
    int from = 0, to = 0;
    if (!figures::drawingSpan(original.mid(block.line, block.endLine - 1 - block.line), &from, &to))
        return false;
    const int first = block.line + from, last = block.line + to;
    if (original[first].contains("scalebox"))
        return false;
    const int wideBefore = wideLines(project, file);   // la mossa non deve far uscire niente dalla colonna
    const QString indent = indentOf(original[first]);
    for (const double scale : {0.85, 0.7, 0.55}) {
        QStringList lines = original;
        const QString open = indent + QStringLiteral("\\scalebox{%1}{% impaginazione").arg(scale);
        lines.insert(last + 1, indent + QString::fromUtf8(CLOSE_SIGN));
        lines.insert(first, open);
        const bool good = attempt(path, before, lines.join('\n'), [&] {
            if (Compiler::compileSync(project, file, control).hasErrors())
                return false;
            const Geometry g = geometryOf(project, style, file);
            const Where start = unitWhere(project, style, g, file, block.kind, block.line, block.endLine + 2);   // due righe in più
            Where end;
            for (int line = previous.endLine; line >= previous.line && !end.ok; --line)
                end = whereEnds(project, g, file, line);
            return start.ok && end.ok && start.slot == end.slot && wideLines(project, file) <= wideBefore;
        });
        if (good) {
            Placed p;
            p.kind = block.kind;
            p.title = block.title;
            move->what = QStringLiteral("%1 non ci stava e lasciava vuoto il %2% %3: rimpicciolita al %4%, ora sta con ciò che la precede.")
                             .arg(nameOf(p, style)).arg(qRound(move->hole * 100))
                             .arg(style.twoColumns() ? QStringLiteral("della colonna") : QStringLiteral("della pagina")).arg(qRound(scale * 100));
            move->sign = open;
            move->after = original[first - 1];
            move->until = original[last];
            return true;
        }
    }
    files::write(path, before);
    return false;
}

// Un a capo dentro un blocco, in un punto scelto: prima del paragrafo che contiene la riga `line` (o, con `exact`, proprio
// prima di quella riga). Nel testo è un a capo pagina; in un riquadro che si spezza, il comando dello stile su una cucitura
// al primo livello; se il paragrafo è il primo del blocco, l'a capo va sopra il blocco. Resta se il vuoto che lascia è
// piccolo e, ricompilata, `holds` dice che il problema non c'è più (riceve le misure nuove e dove sono finite le righe).
bool breakBefore(const Project &project, const Style &style, const QString &file, const blocks::Block &block, int line, bool exact,
                 JobControl *control, const std::function<bool(const Geometry &, const std::function<int(int)> &)> &holds, Move *move)
{
    const QString path = project.path(file), before = files::read(path);
    QStringList lines = before.split('\n');
    const bool box = block.kind != "testo";
    if (box && exact)
        return false;
    int at = line;                                     // la riga (da 1) prima della quale va l'a capo
    bool above = false, mid = false;
    if (exact) {                                       // subito dopo una formula il paragrafo continua: niente rientro
        int k = at - 1;
        while (k > 1 && lines[k - 1].trimmed().isEmpty())
            --k;
        mid = k >= 1 && displayEnd().match(lines[k - 1]).hasMatch();
    }
    if (!exact) {
        // il paragrafo comincia dopo una riga vuota, o dopo la formula di prima: lì la frase che introduce questa è già
        // un capoverso a sé nel PDF, anche se nel sorgente il paragrafo continua
        while (at > block.line && !lines[at - 2].trimmed().isEmpty()) {
            if (at < line && displayEnd().match(lines[at - 2]).hasMatch()) {
                mid = true;
                break;
            }
            --at;
        }
        above = !mid && at <= block.line + (box ? 1 : 0);
        if (box && !above) {                           // in un riquadro solo al primo livello, e se lo stile sa spezzarlo
            const Style::Environment *env = style.environment(block.kind);
            int depth = 0;
            for (int k = block.line; k < at; ++k) {
                depth += environmentBalance(lines[k - 1]);
            }
            if (!env || !env->breaks || style.breakCommand.isEmpty() || depth != 1)
                above = true, mid = false;
        }
    }
    int index = at - 1, added = 1;                     // dove si inserisce (da 0), quante righe
    QString sign = QString::fromUtf8(SIGN), after;
    if (above) {
        index = groupStart(lines, block);
    } else {
        int last = at - 1;                             // l'ultima riga piena prima
        while (last > 1 && lines[last - 1].trimmed().isEmpty())
            --last;
        // dopo una formula il paragrafo continuava: ciò che segue l'a capo non deve prendere il rientro
        sign = indentOf(lines[at - 1]) + (box ? style.breakCommand : QStringLiteral("\\par\\newpage"))
               + (mid ? QStringLiteral("\\noindent") : QString()) + " % impaginazione";
        after = lines[last - 1];
    }
    // il vuoto che lascerebbe: da dove finisce ciò che resta di qua
    const Geometry g = geometryOf(project, style, file);
    Where tail;
    for (int k = index; k >= 1 && k > index - 6 && !tail.ok; --k)
        if (!lines[k - 1].trimmed().isEmpty() && !lines[k - 1].trimmed().startsWith('%'))
            tail = whereEnds(project, g, file, k);
    const double hole = tail.ok ? 1 - tail.bottom : 1;
    if (hole > HOLE_OK)
        return false;
    const int wideBefore = wideLines(project, file);
    lines.insert(index, sign);
    if (!above && !exact && !mid) {
        lines.insert(index + 1, QString());
        added = 2;
    }
    if (!attempt(path, before, lines.join('\n'), [&] {
            return !Compiler::compileSync(project, file, control).hasErrors() && wideLines(project, file) <= wideBefore
                   && holds(geometryOf(project, style, file), [&](int old) { return old > index ? old + added : old; });
        }))
        return false;
    move->hole = hole;
    move->sign = sign;
    move->after = after;
    return true;
}
}

namespace {
// Per chi guarda il lavoro: un problema di impaginazione (o un giro) è un passo, che finisce dicendo le mosse che ne sono
// venute. Le compilazioni delle prove restano passi a parte, dentro.
struct Trying {
    Step step;
    const QList<Move> &fresh;
    qsizetype before;
    Trying(JobControl *control, const QString &text, const QList<Move> &f) : step(control, text), fresh(f), before(f.size()) {}
    ~Trying()
    {
        if (std::uncaught_exceptions())
            return;                                    // fermato: lo dice il passo
        QStringList said;
        for (qsizetype i = before; i < fresh.size(); ++i)
            said << (fresh[i].state == "fatta" ? (fresh[i].same ? QStringLiteral("%1 fatta, invariata") : QStringLiteral("%1 fatta"))
                     : fresh[i].state == "proposta" ? QStringLiteral("%1 da rivedere") : QStringLiteral("%1 segnalata")).arg(fresh[i].block);
        step.done(said.isEmpty() ? QStringLiteral("niente da cambiare") : said.join(QStringLiteral(", ")));
    }
};
}

// Un giro dell'impaginazione di una lezione, con ciò che i giri hanno in comune: le mosse fatte in questo giro (fresh),
// quelle di prima che restano (kept), i blocchi già provati (tried) e quelli che i titoli e i vuoti non riguardano più
// (settled). Ogni mossa sposta ciò che segue: si va dall'alto in basso, una alla volta.
QString apply(QStringList &lines, const QString &block, const QString &written, const QString &after, const QString &until);

struct Pass {
    const Project &project;
    const Style &style;
    const QString &file;
    const QString path;
    JobControl *control;
    Result &result;
    QList<Move> &fresh;
    const QList<Move> &kept;
    QStringList &tried, &settled;

    bool units();                                      // le unità a cavallo di due pagine o colonne; falso se non si misura
    void farFigures();                                 // le figure lontane da dove se ne parla
    void paragraphs();                                 // i capoversi che finiscono con una riga o due sulla pagina dopo
    void headings();                                   // i titoli, le formule e gli elenchi rimasti in fondo
    void holes();                                      // i grandi vuoti prima di ciò che non ci stava
    bool dropStale(bool last);                         // le mosse superate da una fatta più in alto; vero se ha tolto
};

bool Pass::units()
{

    for (int round = 0; round < 40; ++round) {
        const QList<Placed> placed = measure(project, style, file, control, &result.failure);
        if (!result.failure.isEmpty())
            return false;
        const Placed *problem = nullptr;
        for (const Placed &p : placed)
            if (p.kind != "testo" && p.split() && !p.block.isEmpty() && !tried.contains(p.block) && !settled.contains(p.block)) {
                problem = &p;
                break;                                 // dall'alto in basso: ogni mossa sposta ciò che segue
            }
        if (!problem)
            break;
        ++result.found;
        tried << problem->block;
        snap(project, style, file, problem->block, "prima");
        const double hole = 1.0 - problem->top;
        const QString name = nameOf(*problem, style);
        const QString two = style.twoColumns() ? QStringLiteral("due colonne") : QStringLiteral("due pagine");
        const Trying trying(control, QStringLiteral("Impagino: %1 (%2) è a cavallo di %3").arg(name, problem->block, two), fresh);
        const QString fresh1 = style.twoColumns() ? QStringLiteral("a colonna nuova") : QStringLiteral("a pagina nuova");
        const QString whole1 = style.twoColumns() ? QStringLiteral("della colonna") : QStringLiteral("della pagina");
        const int percent = qRound(hole * 100);
        // spezzato in un punto scelto, fra due paragrafi: per ciò che è più lungo di una colonna, o lascerebbe troppo vuoto
        auto inside = [&] {
            Move move{file, problem->block, {}, 0, "fatta", 0};
            if (!breakInside(project, style, file, problem->block, control, &move))
                return false;
            snap(project, style, file, problem->block, "dopo");
            move.same = sameShots(project, file, problem->block);
            move.what = move.same
                ? QStringLiteral("%1 cadeva a cavallo di %2 già fra due paragrafi: il punto ora è fissato, la pagina resta uguale.").arg(name, two)
                : QStringLiteral("%1 cadeva a cavallo di %2 in un punto qualunque: ora si spezza fra due paragrafi (vuoto lasciato: %3%).").arg(name, two).arg(qRound(move.hole * 100));
            fresh << move;
            ++result.done;
            return true;
        };
        // più lungo di una colonna, e cominciava in fondo: comincia a colonna nuova, come un'unità intera (spezzato, in fondo
        // resterebbero il titolo e poco più), e si spezza dove finisce quella
        auto freshColumn = [&] {
            const QString start = files::read(path);
            QStringList lines = start.split('\n');
            for (const blocks::Block &block : blocks::parse(start, style.units()))
                if (block.id == problem->block) {
                    lines.insert(groupStart(lines, block), QString::fromUtf8(SIGN));
                    break;
                }
            files::write(path, lines.join('\n'));
            fresh << Move{file, problem->block,
                          QStringLiteral("%1 è più lungo di %3 e cominciava in fondo: ora comincia %4 (vuoto lasciato: %2%).")
                              .arg(name).arg(percent).arg(style.twoColumns() ? QStringLiteral("una colonna") : QStringLiteral("una pagina"), fresh1),
                          hole, "fatta", 0};
            ++result.done;
        };
        if (problem->lastPage - problem->firstPage > 1 && problem->top >= 0.02 && hole <= HOLE_OK) {
            freshColumn();
            continue;
        }
        if (problem->lastPage - problem->firstPage > 1 || problem->top < 0.02) {       // più alto di una colonna: si spezza comunque
            if (!inside())
                fresh << Move{file, problem->block, QStringLiteral("%1 è più lungo di %2: resta spezzato.").arg(name, style.twoColumns() ? QStringLiteral("una colonna") : QStringLiteral("una pagina")), hole, "segnalata", 0};
            continue;
        }
        // dall'altra parte finiscono solo poche righe (al più due): si prova a farle stare senza lasciare vuoti
        const QString start = files::read(path);
        const QList<blocks::Block> parsed = blocks::parse(start, style.units());
        const blocks::Block *block = nullptr;
        for (const blocks::Block &b : parsed)
            if (b.id == problem->block)
                block = &b;
        Where tail;                                    // dove finisce l'unità, nella colonna dopo
        if (block) {
            const Geometry g = geometryOf(project, style, file);
            for (int line = block->endLine - 1; line >= block->line && !tail.ok; --line)
                tail = whereEnds(project, g, file, line);
        }
        const bool little = block && tail.ok && tail.bottom <= 0.07 && problem->lastPage == problem->firstPage + 1;
        auto intact = [&] {
            QString failure;
            for (const Placed &p : measure(project, style, file, control, &failure))
                if (p.block == problem->block)
                    return !p.split();
            return false;
        };
        // prima la pagina, che si allunga di quel poco (su una colonna sola: su due l'altra colonna si allungherebbe con lei)
        if (little && !style.twoColumns()) {
            QStringList lines = start.split('\n');
            const QString sign = QStringLiteral("\\enlargethispage{3\\baselineskip} % impaginazione");
            lines.insert(groupStart(lines, *block), sign);
            if (attempt(path, start, lines.join('\n'), intact)) {
                Move move{file, problem->block, QStringLiteral("%1 finiva con poche righe sulla pagina dopo: la pagina è stata allungata di quel poco, e ora sta intero.").arg(name), 0, "fatta", 0};
                move.sign = sign;
                fresh << move;
                ++result.done;
                continue;
            }
        }
        // poi lo spazio verticale: un riquadro con delle formule in display prende da ognuna (al più tre) uno o due
        // millimetri dello spazio che la precede, il meno che basta (come nella vecchia Texfix: mai più di 2 mm per formula)
        if (little && problem->kind != "figura" && block->marker > 0) {
            const QStringList lines = start.split('\n');
            static const QRegularExpression display = snippets::displayEdge(true);
            QList<int> displays;                       // le righe (da 0) che aprono una formula, dentro l'unità
            for (int k = block->line; k < block->endLine - 1; ++k)
                if (display.match(lines[k].trimmed()).capturedStart() == 0)
                    displays << k;
            // dal meno al più: 1, 2, 2, 3, 4, 6 mm in tutto. Prima la più forte: se nemmeno quella basta è una
            // compilazione sola, non sei; se basta si cerca la più leggera che regge (più spazio tolto non sfora mai di più)
            QList<std::pair<int, int>> tries;
            for (const auto &[n, mm] : QList<std::pair<int, int>>{{1, 1}, {1, 2}, {2, 1}, {3, 1}, {2, 2}, {3, 2}})
                if (n <= displays.size())
                    tries.append({n, mm});
            auto spacing = [](int mm) { return QStringLiteral("\\vspace{-%1mm} % impaginazione").arg(mm); };
            auto candidate = [&](int n, int mm, QString *after) {
                const QString sign = spacing(mm);
                QStringList next = lines;
                QStringList offsets;
                for (int i = n - 1; i >= 0; --i) {     // le prime formule: è sopra il punto in cui sfora che lo spazio serve
                    next.insert(displays[i], sign);
                    offsets.prepend(QStringLiteral("+%1").arg(displays[i] - (block->marker - 1)));
                }
                *after = offsets.join('\n');
                return next.join('\n');
            };
            QString strongestAfter;
            const QString strongest = tries.isEmpty() ? QString() : candidate(tries.last().first, tries.last().second, &strongestAfter);
            if (!tries.isEmpty() && attempt(path, start, strongest, intact)) {
                auto chosen = tries.last();
                QString after = strongestAfter;
                try {
                    for (qsizetype t = 0; t + 1 < tries.size(); ++t) {
                        QString lighter;
                        if (attempt(path, strongest, candidate(tries[t].first, tries[t].second, &lighter), intact)) {
                            chosen = tries[t];
                            after = lighter;
                            break;
                        }
                    }
                } catch (...) {
                    files::write(path, start);         // fermato a metà: la lezione com'era, senza mossa
                    throw;
                }
                const auto [n, mm] = chosen;
                Move move{file, problem->block, QStringLiteral("%1 sforava di una o due righe: %2 un po' meno spazio sopra (%3 mm), e ora sta intero.")
                              .arg(name, n == 1 ? QStringLiteral("una sua formula ha") : QStringLiteral("%1 sue formule hanno").arg(n)).arg(mm), 0, "fatta", 0};
                move.sign = spacing(mm);
                move.after = after;
                fresh << move;
                ++result.done;
                continue;
            }
        }
        // la mossa: a capo pagina prima del blocco; resta se, ricompilata, il blocco è intero
        const QString before = files::read(path);
        QStringList lines = before.split('\n');
        for (const blocks::Block &block : blocks::parse(before, style.units())) {
            if (block.id != problem->block)
                continue;
            lines.insert(groupStart(lines, block), QString::fromUtf8(SIGN));
            break;
        }
        bool whole = false;
        if (attempt(path, before, lines.join('\n'), [&] {
                QString failure;
                for (const Placed &p : measure(project, style, file, control, &failure))
                    if (p.block == problem->block)
                        whole = !p.split();
                return whole && hole <= HOLE_OK;
            })) {
            fresh << Move{file, problem->block, QStringLiteral("%1 cadeva a cavallo di %3: ora comincia %4 (vuoto lasciato: %2%).").arg(name).arg(percent).arg(two, fresh1), hole, "fatta", 0};
            ++result.done;
        } else {
            if (!whole && hole <= HOLE_OK) {          // più lungo di una colonna, e cominciava in fondo
                freshColumn();
                continue;
            }
            if (inside())
                continue;
            fresh << Move{file, problem->block,
                          whole ? QStringLiteral("%1 cade a cavallo di %3. Portarlo %4 lascerebbe vuoto il %2% %5.").arg(name).arg(percent).arg(two, fresh1, whole1)
                                : QStringLiteral("%1 cade a cavallo di %2 e un a capo non basta: va sistemato a mano.").arg(name, two),
                          hole, whole ? "proposta" : "segnalata", 0};
            result.proposed += whole;
        }
    }
    return true;
}

// Una figura citata (\cref, \ref… alla sua etichetta) da un capoverso lontano almeno due colonne o pagine va subito dopo il
// capoverso (o il riquadro) della prima citazione: al suo posto resta una riga per rimetterla. Resta se, compilata, la
// figura sta al più a una colonna o pagina da dove la si cita; se no si segnala.
void Pass::farFigures()
{
    const Trying looking(control, QStringLiteral("Impagino: figure lontane da dove se ne parla"), fresh);
    static const QRegularExpression label(R"(\\label\{([^}]+)\})"), cited(R"(\\(?:[cC]ref|ref|autoref|vref|pageref)\*?\{([^}]*)\})");
    // la distanza, in colonne o pagine, fra la figura e la citazione più vicina; le righe (da 0) delle citazioni in `refs`
    auto distance = [&](const QStringList &lines, const QList<blocks::Block> &parsed, const QString &id, const Geometry &g, QList<int> *refs) {
        const blocks::Block *figure = nullptr;
        for (const blocks::Block &b : parsed)
            if (b.id == id)
                figure = &b;
        if (!figure)
            return -1;
        QStringList labels;
        for (int k = figure->line - 1; k < figure->endLine && k < lines.size(); ++k)
            for (auto it = label.globalMatch(lines[k]); it.hasNext();)
                labels << it.next().captured(1).trimmed();
        QList<int> found;
        for (int k = 0; k < lines.size() && !labels.isEmpty(); ++k) {
            if (k >= figure->line - 1 && k < figure->endLine)
                continue;
            for (auto it = cited.globalMatch(uncommented(lines[k]).toString()); it.hasNext();) {
                const QStringList named = it.next().captured(1).split(',');
                if (std::any_of(named.cbegin(), named.cend(), [&](const QString &n) { return labels.contains(n.trimmed()); })) {
                    found << k;
                    break;
                }
            }
        }
        if (refs)
            *refs = found;
        const synctex::Spot spot = tallest(project, g, file, figure->line, figure->endLine);
        int nearest = -1;
        for (int k : std::as_const(found))
            if (const Where w = whereStarts(project, g, file, k + 1); w.ok && spot.ok)
                nearest = nearest < 0 ? qAbs(w.slot - whereOf(g, spot).slot) : qMin(nearest, qAbs(w.slot - whereOf(g, spot).slot));
        return nearest;
    };
    const QString unit = style.twoColumns() ? QStringLiteral("colonne") : QStringLiteral("pagine");
    {   // senza un'etichetta citata non c'è niente da misurare: niente compilazione
        const QString text = files::read(path);
        bool any = false;
        for (auto it = label.globalMatch(text); it.hasNext() && !any;) {
            const QString name = QRegularExpression::escape(it.next().captured(1).trimmed());
            any = QRegularExpression(R"(\\(?:[cC]ref|ref|autoref|vref|pageref)\*?\{[^}]*)" + name).match(text).hasMatch();
        }
        if (!any)
            return;
    }
    for (int round = 0; round < 20; ++round) {
        if (control)
            control->check();
        const QString before = files::read(path);
        const QStringList lines = before.split('\n');
        const QList<blocks::Block> parsed = blocks::parse(before, style.units());
        if (Compiler::compileSync(project, file, control).hasErrors())
            return;
        const Geometry g = geometryOf(project, style, file);
        bool moved = false;
        for (const blocks::Block &b : parsed) {
            if (moved || b.kind != "figura" || b.id.isEmpty() || settled.contains(b.id) || tried.contains(b.id))
                continue;
            QList<int> refs;
            const int far = distance(lines, parsed, b.id, g, &refs);
            if (far < 2)
                continue;
            settled << b.id;
            // dove va: dopo il capoverso della prima citazione, o dopo il riquadro che la contiene
            const int first = refs.first();
            const blocks::Block *holder = nullptr;
            for (const blocks::Block &p : parsed)
                if (first + 1 >= p.line && first + 1 <= p.endLine)
                    holder = &p;
            QString after;
            if (holder && holder->kind != "testo" && !holder->id.isEmpty()) {
                after = '@' + holder->id;
            } else {
                int end = first;
                while (end + 1 < lines.size() && (!holder || end + 1 < holder->endLine) && !blocks::endsParagraph(lines[end + 1]))
                    ++end;
                if (lines.count(lines[end]) == 1)
                    after = lines[end];
                else if (holder && !holder->id.isEmpty())
                    after = '@' + holder->id;
            }
            if (after.isEmpty())
                continue;
            ++result.found;
            snap(project, style, file, b.id, "prima");
            const QString name = blockName(style, b.kind, b.title);
            const QString sign = placeholder(b.id);
            QStringList next = lines;
            int now = -1;
            if (apply(next, b.id, sign, after, {}).isEmpty() && attempt(path, before, next.join('\n'), [&] {
                    if (Compiler::compileSync(project, file, control).hasErrors())
                        return false;
                    const QString text = files::read(path);
                    now = distance(text.split('\n'), blocks::parse(text, style.units()), b.id, geometryOf(project, style, file), nullptr);
                    return now >= 0 && now <= 1;
                })) {
                Move move{file, b.id, QStringLiteral("%1 stava a %2 %3 da dove se ne parla: ora è subito dopo %4 che la cita.")
                              .arg(name).arg(far).arg(unit, after.startsWith('@') ? QStringLiteral("il riquadro") : QStringLiteral("il capoverso")), 0, "fatta", 0};
                move.sign = sign;
                move.after = after;
                fresh << move;
                ++result.done;
                moved = true;
            } else {
                fresh << Move{file, b.id, QStringLiteral("%1 sta a %2 %3 da dove se ne parla, e spostarla dopo il capoverso che la cita non basta: va sistemata a mano.")
                                  .arg(name).arg(far).arg(unit), 0, "segnalata", 0};
                ++result.proposed;
            }
        }
        if (!moved)
            return;
    }
}

// Su una colonna sola: un capoverso che finisce con una riga o due sulla pagina dopo (una frase spezzata al cambio di
// pagina) resta intero allungando la pagina di quel poco. Una mossa per blocco, come le altre.
void Pass::paragraphs()
{
    if (style.twoColumns())
        return;
    const Trying looking(control, QStringLiteral("Impagino: capoversi che finiscono con una riga o due sulla pagina dopo"), fresh);
    const QString sign = QStringLiteral("\\enlargethispage{2\\baselineskip} % impaginazione");
    for (int round = 0; round < 20; ++round) {
        if (control)
            control->check();
        const QString before = files::read(path);
        const QStringList lines = before.split('\n');
        const QList<blocks::Block> parsed = blocks::parse(before, style.units());
        QSet<QString> across;                          // i blocchi di testo a cavallo: solo lì un capoverso può esserlo
        QString failure;
        for (const Placed &p : measure(project, style, file, control, &failure))
            if (p.kind == "testo" && p.split() && !settled.contains(p.block) && !tried.contains(p.block))
                across.insert(p.block);
        if (!failure.isEmpty() || across.isEmpty())
            return;
        const Geometry g = geometryOf(project, style, file);
        bool changed = false;
        for (const blocks::Block &b : parsed) {
            if (changed || !across.contains(b.id) || b.marker <= 0)
                continue;
            for (int a = b.line - 1; a < b.endLine && a < lines.size() && !changed;) {
                if (blocks::endsParagraph(lines[a])) {
                    ++a;
                    continue;
                }
                int z = a;                             // il capoverso: le righe [a, z], da 0
                while (z + 1 < b.endLine && z + 1 < lines.size() && !blocks::endsParagraph(lines[z + 1]))
                    ++z;
                // prima la fine (una domanda a SyncTeX): solo un capoverso che finisce in cima a una colonna può essere a cavallo
                const Where e = whereEnds(project, g, file, z + 1);
                const Where s = e.ok && e.bottom <= 0.07 ? whereStarts(project, g, file, a + 1) : Where();
                if (s.ok && e.slot == s.slot + 1) {
                    settled << b.id;
                    snap(project, style, file, b.id, "prima");
                    QStringList next = lines;
                    QString after;
                    if (a == b.line - 1) {             // il primo capoverso del blocco: sopra il blocco, con i suoi titoli
                        next.insert(groupStart(next, b), sign);
                    } else {                           // dentro: subito prima del capoverso
                        next.insert(a, sign);
                        after = QStringLiteral("+%1").arg(a - (b.marker - 1));
                    }
                    if (attempt(path, before, next.join('\n'), [&] {
                            if (Compiler::compileSync(project, file, control).hasErrors())
                                return false;
                            const Geometry now = geometryOf(project, style, file);
                            const Where s2 = whereStarts(project, now, file, a + 2), e2 = whereEnds(project, now, file, z + 2);
                            return s2.ok && e2.ok && s2.slot == e2.slot;
                        })) {
                        Move move{file, b.id, QStringLiteral("Un capoverso finiva con una riga o due sulla pagina dopo: la pagina si allunga di quel poco e la frase resta intera."), 0, "fatta", 0};
                        move.sign = sign;
                        move.after = after;
                        fresh << move;
                        ++result.found;
                        ++result.done;
                    }
                    changed = true;                    // riuscita o no, il blocco ha avuto la sua prova
                }
                a = z + 1;
            }
        }
        if (!changed)
            return;
    }
}

void Pass::headings()
{
    const Trying looking(control, QStringLiteral("Impagino: titoli, formule ed elenchi rimasti in fondo a una pagina"), fresh);
    for (int round = 0; round < 12; ++round) {
        if (control)
            control->check();
        const QString before = files::read(path);
        QStringList lines = before.split('\n');
        const QList<blocks::Block> parsed = blocks::parse(before, style.units());
        Compiler::compileSync(project, file, control);  // una prova tolta lascia il PDF com'era con la prova
        const Geometry g = geometryOf(project, style, file);
        bool near = false;                             // non è rimasto solo, ma comincia troppo vicino alla fine
        int title = -1, content = -1;                  // da 0
        const blocks::Block *owner = nullptr;
        Where top;
        for (int i = 0; i < lines.size() && title < 0; ++i) {
            if (!isHeading(lines[i]))
                continue;
            int j = i + 1;                             // la prima riga di testo sotto il titolo
            for (; j < lines.size(); ++j) {
                const QString t = lines[j].trimmed();
                if (!(t.isEmpty() || t.startsWith('%') || blocks::opens(t)))
                    break;
            }
            const blocks::Block *next = nullptr;
            for (const blocks::Block &b : parsed)
                if (!next && b.line >= i + 1)
                    next = &b;
            if (j >= lines.size() || !next || next->id.isEmpty() || settled.contains(next->id))
                continue;
            const Where wt = whereIs(project, g, file, i + 1);
            Where wc;
            for (int k = j; k < j + 3 && k < lines.size() && !wc.ok; ++k)
                wc = whereStarts(project, g, file, k + 1);
            // rimasto in fondo senza il suo testo, o con così poco spazio sotto (meno del 13% della colonna, cinque o sei
            // righe con il titolo) che il suo testo comincia appena
            if (wt.ok && wc.ok && (wc.slot > wt.slot || wt.bottom > 1 - NEAR_END)) {
                near = wc.slot == wt.slot;
                title = i;
                content = j;
                owner = next;
                top = wt;
            }
        }
        if (title < 0)
            break;
        ++result.found;
        const QString id = owner->id;
        settled << id;
        snap(project, style, file, id, "prima");
        const double hole = 1.0 - top.bottom;
        const int percent = qRound(hole * 100);
        const QString where = style.twoColumns() ? QStringLiteral("alla colonna") : QStringLiteral("alla pagina");
        lines.insert(groupStart(lines, *owner), QString::fromUtf8(SIGN));
        bool together = false;
        if (attempt(path, before, lines.join('\n'), [&] {
                if (Compiler::compileSync(project, file, control).hasErrors())
                    return false;
                const Geometry after = geometryOf(project, style, file);
                const Where wt = whereIs(project, after, file, title + 2);
                Where wc;
                for (int k = content + 1; k < content + 4 && k < lines.size() && !wc.ok; ++k)
                    wc = whereStarts(project, after, file, k + 1);
                together = wt.ok && wc.ok && wt.slot == wc.slot && wt.slot > top.slot;
                return together && hole <= HOLE_OK;
            })) {
            fresh << Move{file, id, (near ? QStringLiteral("Un titolo cominciava troppo vicino alla fine: ora passa %1 dopo con il suo testo (vuoto lasciato: %2%).")
                                          : QStringLiteral("Un titolo restava in fondo senza il suo testo: ora passa %1 dopo con lui (vuoto lasciato: %2%).")).arg(where).arg(percent), hole, "fatta", 0};
            ++result.done;
        } else {
            fresh << Move{file, id,
                          together ? QStringLiteral("Un titolo resta in fondo senza il suo testo. Portarlo %1 dopo lascerebbe vuoto il %2%.").arg(where).arg(percent)
                                   : QStringLiteral("Un titolo resta in fondo senza il suo testo e un a capo non basta: va sistemato a mano."),
                          hole, together ? "proposta" : "segnalata", 0};
            result.proposed += 1;
        }
    }
}

void Pass::holes()
{
    const Trying looking(control, QStringLiteral("Impagino: grandi vuoti prima di ciò che non ci stava"), fresh);
    for (int round = 0; round < 40; ++round) {
        bool shrunk = false;
        // un grande vuoto: un'unità che non ci stava è passata oltre da sola. Una figura si prova a rimpicciolirla; per il
        // resto non c'è una mossa sicura: si segnala.
        Compiler::compileSync(project, file, control);
        const QString text = files::read(path);
        const QList<blocks::Block> parsed = blocks::parse(text, style.units());
        const Geometry g = geometryOf(project, style, file);
        // una formula in fondo, separata dalla frase che la commenta; un elenco che lascia una voce sola dall'altra parte
        {
            const QStringList lines = text.split('\n');
            auto owner = [&](int line) -> QString {       // il blocco che contiene la riga (da 1)
                for (const blocks::Block &b : parsed)
                    if (line >= b.line && line <= b.endLine)
                        return b.id;
                return {};
            };
            bool again = false;                        // una mossa ha cambiato le righe: si rimisura da capo
            // prova la mossa (un a capo prima del paragrafo di `target`, o proprio prima di quella riga); se non regge segnala
            auto settle = [&](int line, int target, bool exact, const QString &done, const QString &flagged,
                              const std::function<bool(const Geometry &, const std::function<int(int)> &)> &holds) {
                const blocks::Block *block = nullptr;
                for (const blocks::Block &b : parsed)
                    if (line >= b.line && line <= b.endLine)
                        block = &b;
                if (!block || block->id.isEmpty() || settled.contains(block->id))
                    return;
                snap(project, style, file, block->id, "prima");
                settled << block->id;
                ++result.found;
                Move move{file, block->id, {}, 0, "fatta", 0};
                if (breakBefore(project, style, file, *block, target, exact, control, holds, &move)) {
                    move.what = done.arg(qRound(move.hole * 100));
                    snap(project, style, file, block->id, "dopo");
                    move.same = sameShots(project, file, block->id);
                    fresh << move;
                    ++result.done;
                } else {
                    ++result.proposed;
                    fresh << Move{file, block->id, flagged, 0, "segnalata", 0};
                }
                again = true;                          // riuscita o no, si è ricompilato
            };
            static const QRegularExpression listBegin(R"(^\s*\\begin\{(itemize|enumerate)\})"), listEnd(R"(^\s*\\end\{(itemize|enumerate)\})");
            const QString side = style.twoColumns() ? QStringLiteral("colonna") : QStringLiteral("pagina");
            for (int i = 1; i + 1 < lines.size() && !again; ++i) {
                if (control)
                    control->check();
                if (displayEnd().match(lines[i]).hasMatch()) {
                    const QString next = lines[i + 1].trimmed();
                    if (blocks::endsParagraph(next))
                        continue;                      // dopo la formula comincia altro: non è il suo commento
                    Where formula;
                    for (int k = i; k >= i - 3 && k >= 1 && !formula.ok; --k)
                        formula = whereEnds(project, g, file, k);
                    {   // la formula chiude la frase e dopo ne comincia un'altra: non è il suo commento. Se la frase nuova
                        // comincia in fondo alla colonna e continua nella dopo, è lei che passa oltre: un a capo proprio
                        // prima, e la formula resta dov'è
                        int k = i - 1;                 // l'ultima riga della formula: non una riga vuota, né solo un \label
                        static const QRegularExpression bare(R"(^\s*((\\label\{[^}]*\}|\\nonumber|\\notag)\s*)*(%.*)?$)");
                        while (k > 0 && bare.match(lines[k]).hasMatch())
                            --k;
                        static const QRegularExpression stop(R"(\.\s*(\\\\)?\s*$)"), sentence(R"(^(\\(textbf|emph|textit)\{)?\p{Lu})", QRegularExpression::UseUnicodePropertiesOption);
                        if (stop.match(uncommented(lines[k]).toString()).hasMatch() && sentence.match(next).hasMatch()) {
                            int last = i + 1;          // l'ultima riga (da 0) del paragrafo della frase nuova
                            while (last + 1 < lines.size() && !blocks::endsParagraph(lines[last + 1]))
                                ++last;
                            const Where start = whereStarts(project, g, file, i + 2), end = whereEnds(project, g, file, last + 1);
                            const QString kind = [&] { for (const blocks::Block &b : parsed) if (i + 2 >= b.line && i + 2 <= b.endLine) return b.kind; return QString(); }();
                            if (kind == "testo" && formula.ok && start.ok && end.ok && start.slot == formula.slot && end.slot > formula.slot
                                && 1 - formula.bottom <= HOLE_OK)
                                settle(i + 2, i + 2, true,
                                       QStringLiteral("Una frase nuova cominciava in fondo alla %1, subito dopo una formula: ora comincia nella %1 dopo, e la formula resta dov'era (vuoto lasciato: %2%).").arg(side),
                                       QStringLiteral("Una frase nuova comincia in fondo alla %1, subito dopo una formula, e continua nella dopo. Un a capo prima di lei non regge: si può lasciare com'è, sistemare a mano o affidare all'agente.").arg(side),
                                       [&, i](const Geometry &after, const std::function<int(int)> &now) {
                                           Where f;
                                           for (int k = i; k >= i - 3 && k >= 1 && !f.ok; --k)
                                               f = whereEnds(project, after, file, now(k));
                                           const Where c = whereStarts(project, after, file, now(i + 2));
                                           return f.ok && c.ok && c.slot > f.slot;
                                       });
                            continue;
                        }
                    }
                    const Where comment = whereStarts(project, g, file, i + 2);
                    if (formula.ok && comment.ok && comment.slot > formula.slot)
                        settle(i + 1, i + 1, false,
                               QStringLiteral("Una formula restava in fondo alla %1, separata dalla frase che la commenta: ora passa alla %1 dopo con il paragrafo che la introduce (vuoto lasciato: %2%).").arg(side),
                               QStringLiteral("Una formula resta in fondo alla %1, separata dalla frase che la commenta. Portarla oltre con il suo paragrafo lascerebbe troppo vuoto: si può sistemare a mano o affidare all'agente.").arg(side),
                               [&, i](const Geometry &after, const std::function<int(int)> &now) {
                                   Where f;
                                   for (int k = i; k >= i - 3 && k >= 1 && !f.ok; --k)
                                       f = whereEnds(project, after, file, now(k));
                                   const Where c = whereStarts(project, after, file, now(i + 2));
                                   return f.ok && c.ok && f.slot == c.slot;
                               });
                } else if (listBegin.match(lines[i]).hasMatch()) {
                    QList<int> places, items;           // dove cade ogni voce del primo livello, e la sua riga (da 1)
                    int depth = 0, j = i;
                    for (; j < lines.size(); ++j) {
                        const int change = environmentBalance(lines[j], {"itemize", "enumerate"});
                        depth += change;
                        if (change < 0 && depth == 0)
                            break;
                        if (change == 0 && depth == 1 && lines[j].trimmed().startsWith("\\item"))
                            if (const Where w = whereStarts(project, g, file, j + 1); w.ok) {
                                places << w.slot;
                                items << j + 1;
                            }
                    }
                    if (places.size() >= 3 && places.first() != places.last()
                        && (places.count(places.first()) == 1 || places.count(places.last()) == 1)) {
                        // l'ultima da sola di là: la penultima la raggiunge. La prima da sola di qua: l'elenco passa oltre con
                        // la frase che lo introduce.
                        const bool lastAlone = places.count(places.last()) == 1;
                        const int a = lastAlone ? items[items.size() - 2] : items[0], b = lastAlone ? items.last() : items[1];
                        settle(i + 1, lastAlone ? a : i + 1, lastAlone,
                               (lastAlone ? QStringLiteral("Un elenco lasciava l'ultima voce da sola nella %1 dopo: ora la penultima passa con lei (vuoto lasciato: %2%).")
                                          : QStringLiteral("Un elenco lasciava la prima voce da sola in fondo alla %1: ora comincia nella %1 dopo con la frase che lo introduce (vuoto lasciato: %2%).")).arg(side),
                               QStringLiteral("Un elenco lascia una voce sola dall'altra parte della %1, e un a capo non lo sistema: si può sistemare a mano o affidare all'agente.").arg(side),
                               [&, a, b](const Geometry &after, const std::function<int(int)> &now) {
                                   const Where first = whereStarts(project, after, file, now(a)), second = whereStarts(project, after, file, now(b));
                                   return first.ok && second.ok && first.slot == second.slot;
                               });
                    }
                    i = j;
                }
            }
            if (again) {
                shrunk = true;
                continue;
            }
        }
        for (qsizetype i = 1; i < parsed.size(); ++i) {
            const blocks::Block &b = parsed[i];
            if (b.kind == "testo" || b.id.isEmpty() || settled.contains(b.id))
                continue;
            const Where start = unitWhere(project, style, g, file, b.kind, b.line, b.endLine);
            Where end;
            for (int line = parsed[i - 1].endLine; line >= parsed[i - 1].line && !end.ok; --line)
                end = whereEnds(project, g, file, line);
            if (!start.ok || !end.ok || start.slot <= end.slot)
                continue;
            const double hole = 1.0 - end.bottom;
            const bool whole = unbreakable(style, b.kind);
            // poco vuoto: ciò che non si spezza è passato oltre da solo, e va bene così; un a capo fissa il punto.
            // Sotto il 2% la colonna è semplicemente piena: non c'è niente da fissare.
            if (hole <= HOLE_OK && (!whole || hole <= 0.02))
                continue;
            Placed named;
            named.kind = b.kind;
            named.title = b.title;
            const QString side = style.twoColumns() ? QStringLiteral("della colonna") : QStringLiteral("della pagina");
            const QString next = style.twoColumns() ? QStringLiteral("alla colonna dopo") : QStringLiteral("alla pagina dopo");
            // l'a capo prima dell'unità: resta se, ricompilata, lei e ciò che la precede stanno dove stavano
            auto pin = [&](const QString &what) {
                QStringList lines = text.split('\n');
                lines.insert(groupStart(lines, b), QString::fromUtf8(SIGN));
                if (!attempt(path, text, lines.join('\n'), [&] {
                        if (Compiler::compileSync(project, file, control).hasErrors())
                            return false;
                        const Geometry after = geometryOf(project, style, file);
                        const Where now = unitWhere(project, style, after, file, b.kind, b.line + 1, b.endLine + 1);
                        Where before;
                        for (int line = parsed[i - 1].endLine; line >= parsed[i - 1].line && !before.ok; --line)
                            before = whereEnds(project, after, file, line);
                        return now.ok && before.ok && now.slot == start.slot && before.slot == end.slot;
                    }))
                    return false;
                Move move{file, b.id, what, hole, "fatta", 0};
                snap(project, style, file, b.id, "dopo");
                move.same = sameShots(project, file, b.id);
                fresh << move;
                ++result.found;
                ++result.done;
                return true;
            };
            snap(project, style, file, b.id, "prima");
            settled << b.id;
            if (hole <= HOLE_OK) {
                pin(QStringLiteral("%1 passava %2 lasciando vuoto il %3% %4: un a capo ora fissa il punto.").arg(nameOf(named, style), next).arg(qRound(hole * 100)).arg(side));
                shrunk = true;                         // fissata o no, si è ricompilato: si rimisura da capo
                break;
            }
            if (b.kind == "figura") {
                Move move{file, b.id, {}, hole, "fatta", 0};
                if (shrink(project, style, file, b, parsed[i - 1], control, &move)) {
                    ++result.found;
                    ++result.done;
                    fresh << move;
                    shrunk = true;                     // le righe sono cambiate: si rimisura da capo
                    break;
                }
                // nemmeno rimpicciolita ci sta: resta dov'è con un a capo, e il vuoto diventa voluto
                if (pin(QStringLiteral("%1 non ci stava nemmeno rimpicciolita al 55%: comincia %2 con un a capo, e il vuoto che lascia (%3% %4) è voluto.")
                            .arg(nameOf(named, style), next).arg(qRound(hole * 100)).arg(side))) {
                    shrunk = true;
                    break;
                }
            } else if (pin(QStringLiteral("%1 non ci stava ed è passato oltre: un a capo ora fissa il punto, e il vuoto che lascia (%2% %3) è voluto.")
                               .arg(nameOf(named, style)).arg(qRound(hole * 100)).arg(side))) {
                shrunk = true;
                break;
            }
            Placed p;
            p.kind = b.kind;
            p.title = b.title;
            ++result.found;
            ++result.proposed;
            fresh << Move{file, b.id, QStringLiteral("%1 non ci stava ed è passato oltre: prima resta vuoto il %2% %3. Si può accorciare o spostare a mano, o affidare all'agente.")
                                          .arg(nameOf(p, style)).arg(qRound((1.0 - end.bottom) * 100)).arg(style.twoColumns() ? QStringLiteral("della colonna") : QStringLiteral("della pagina")),
                          1.0 - end.bottom, "segnalata", 0};
            shrunk = true;                             // le prove hanno ricompilato: ciò che segue si rimisura
            break;
        }
        if (!shrunk)
            break;
    }
}

bool Pass::dropStale(bool last)
{
    // L'ordine conta: una mossa fatta dopo, ma più in alto nella lezione, ha spostato tutto ciò che segue. Le mosse fatte
    // prima di lei e che stanno più in basso guardavano una pagina che non c'è più: si tolgono e il giro dopo le rifà.
    // Una mossa che non cambia la pagina («invariata») non sposta niente.
    bool dropped = false;
    if (!last) {
        QHash<QString, int> lineOf;
        for (const blocks::Block &b : blocks::parse(files::read(path), style.units()))
            lineOf.insert(b.id, b.line);
        QList<qsizetype> stale;
        for (qsizetype i = 0; i < fresh.size(); ++i)
            for (qsizetype j = i + 1; j < fresh.size(); ++j)
                if (fresh[j].state == "fatta" && !fresh[j].same && lineOf.value(fresh[j].block) < lineOf.value(fresh[i].block)) {
                    stale << i;
                    break;
                }
        for (qsizetype n = stale.size() - 1; n >= 0; --n) {
            const Move m = fresh.takeAt(stale[n]);
            tried.removeAll(m.block);
            settled.removeAll(m.block);
            --result.found;
            if (m.state == "fatta")
                --result.done;
            else
                result.proposed = qMax(0, result.proposed - 1);
            if (m.state != "fatta" || m.sign.isEmpty())
                continue;
            QStringList lines = files::read(path).split('\n');
            if (!unapply(lines, m.block, m.sign, m.after))
                continue;
            files::write(path, lines.join('\n'));
            dropped = true;
        }
        dropped = dropped || !stale.isEmpty();
    }
    return dropped;
}

Stats stats()
{
    const auto [asked, made] = Compiler::counts();
    return {asked, made, synctex::queries()};
}

QList<Result> lessons(const Project &project, const Style &style, const QStringList &files, JobControl *control,
                      const std::function<void(int, const Result &)> &done)
{
    std::vector<Result> out(files.size());             // ogni thread scrive solo la sua: niente di condiviso
    parallelFor(int(files.size()), [&](int i) {
        const Site here(files[i]);
        out[i] = lesson(project, style, files[i], control);
        if (done)
            done(i, out[i]);
    });
    return QList<Result>(out.begin(), out.end());
}

namespace {
// La zona cambiata di una lezione da quando è stata misurata: dal blocco che contiene la prima riga diversa fino al
// primo a capo colonna che c'era già allora e sta dopo l'ultima riga diversa. Dopo quell'a capo tutto comincia in cima
// a una colonna come allora: le mosse lì valgono ancora (e quell'a capo con loro). Senza il testo misurato, tutta.
struct Zone {
    QStringList moves;                                 // le mosse da rifare
    QStringList blocks;                                // i blocchi della zona: lì la lezione si riguarda
    QString boundary;                                  // il blocco della mossa a capo dove la zona finisce: si rimisura il suo vuoto
};
Zone zoneOf(const Project &project, const QString &file);
int dropOrphans(const Project &project, const QString &file);

// Il vuoto che un a capo lascia in fondo alla colonna, nel PDF della lezione appena compilata: da dove finisce l'ultima
// riga piena prima di lui. 0 se non si sa.
double holeBefore(const Project &project, const Style &style, const QString &file, const Move &m)
{
    const QStringList lines = files::read(project.path(file)).split('\n');
    const SignAt found = findSign(lines, m.block, m.sign, !m.after.isEmpty());
    int last = found.sign - 1;
    while (last >= 0 && lines[last].trimmed().isEmpty())
        --last;
    if (found.sign < 0 || last < 0)
        return 0;
    const Where w = whereEnds(project, geometryOf(project, style, file), file, last + 1);
    return w.ok ? 1 - w.bottom : 0;
}
}

Result lesson(const Project &project, const Style &style, const QString &file, JobControl *control)
{
    Result result;
    const QString path = project.path(file);
    // Le mosse si scrivono nella lezione man mano, il registro alla fine: un'impaginazione che non arriva in fondo (fermata,
    // o con errori a metà) rimette lezione e registro come li ha trovati, perché nessuna riga resti senza la sua mossa.
    struct Undo {
        const Project &project;
        QString file, path, text;
        QJsonObject entry;
        bool keep = false;
        ~Undo()
        {
            if (keep)
                return;
            files::write(path, text);
            QJsonObject all = registry(project);
            if (entry.isEmpty())
                all.remove(file);
            else
                all[file] = entry;
            saveRegistry(project, file, all);
        }
    } undo{project, file, path, files::read(path), registry(project).value(file).toObject()};
    const Zone zone = zoneOf(project, file);
    const QStringList &changed = zone.blocks;
    dropChanged(project, file);                        // cambiata dall'ultima volta: ciò che sta nella zona cambiata si rifà
    dropOrphans(project, file);                        // le righe di un'impaginazione interrotta
    {   // i blocchi senza marcatore (lezioni scritte a mano, o portate da fuori) lo prendono ora: senza, non si misurano
        const QString text = files::read(path);
        const QString marked = blocks::mark(text, Project::lessonOf(file, text).number, style.units());
        if (marked != text)
            files::write(path, marked);
    }
    // le decisioni prese restano: gli a capo accettati non si toccano, i blocchi lasciati com'erano non si riprovano
    QList<Move> kept;
    QStringList left;
    for (const Move &m : moves(project, file)) {
        if (m.state != "proposta" && m.state != "segnalata")
            kept << m;                             // le decisioni prese restano; ciò che era solo proposto si rimisura
        if (m.state == "lasciata" || m.state == "a_mano" || m.state == "agente" || m.state == "risolta" || (m.state == "accettata" && m.sign.isEmpty()))
            left << m.block;                       // decise in altro modo: non si riprovano
    }
    QList<Move> fresh;
    QStringList tried = left;
    for (const Move &m : std::as_const(kept))          // una mossa per blocco: chi ne ha già una (fatta e da rivedere, o
        tried << m.block;                              // decisa) non si riprova, o la sua riga finirebbe scritta due volte
    {   // ciò che sta sopra l'ultima mossa decisa l'utente l'ha già visto e approvato: una mossa nuova lì verrebbe prima di
        // una decisa (per esempio un paragrafo scritto nella modifica a mano sopra il blocco, che prende un marcatore suo)
        QSet<QString> decided;
        for (const Move &m : std::as_const(kept))
            if (!m.pending())
                decided.insert(m.block);
        const QList<blocks::Block> parsed = blocks::parse(files::read(path), style.units());
        int last = -1;
        for (int i = 0; i < parsed.size(); ++i)
            if (decided.contains(parsed[i].id))
                last = i;
        for (int i = 0; i < last; ++i)                 // tranne ciò che è cambiato: lì la pagina non è più quella vista
            if (!parsed[i].id.isEmpty() && !changed.contains(parsed[i].id))
                tried << parsed[i].id;
    }
    QStringList settled;
    // Ogni mossa sposta ciò che segue: dopo i titoli e i vuoti si riguarda da capo se qualcosa è finito a cavallo, finché
    // un giro non cambia più niente.
    const int SWEEPS = 8;
    Pass pass{project, style, file, path, control, result, fresh, kept, tried, settled};
    for (int sweep = 0; sweep < SWEEPS; ++sweep) {
        if (!pass.units())
            return result;
        // poi ciò che non è un'unità spezzata: un titolo rimasto in fondo senza il suo testo, un grande vuoto prima di un'unità
        const QString afterUnits = files::read(path);
        settled += tried;
        for (const Move &m : kept + fresh)
            settled << m.block;
        pass.farFigures();
        pass.headings();
        pass.paragraphs();
        pass.holes();
        const bool dropped = pass.dropStale(sweep + 1 == SWEEPS);
        if (!dropped && files::read(path) == afterUnits)
            break;
    }
    {   // com'è venuta ogni mossa fatta; e quelle di prima, che restano: la lezione è cambiata, e il loro «dopo» con lei
        bool any = !kept.isEmpty();
        for (const Move &m : std::as_const(fresh))
            any = any || m.state == "fatta";
        if (any && !Compiler::compileSync(project, file, control).hasErrors()) {
            for (const Move &m : std::as_const(fresh))
                if (m.state == "fatta")
                    snap(project, style, file, m.block, "dopo");
            for (const Move &m : std::as_const(kept)) {
                if (control)
                    control->check();
                snap(project, style, file, m.block, "dopo");
            }
            // l'a capo dove finisce la zona cambiata resta, ma il vuoto prima di lui è cambiato: se ora è troppo, e molto
            // più di quando è stato deciso, la mossa torna da rivedere
            for (Move &m : kept)
                if (m.block == zone.boundary && !m.pending() && m.origin == "fatta")
                    if (const double hole = holeBefore(project, style, file, m); hole > HOLE_OK && hole > m.hole + 0.10) {
                        m.what = QStringLiteral("La lezione è cambiata sopra e ora l'a capo lascia più vuoto: %1% invece di %2%. Riguardala.")
                                     .arg(qRound(hole * 100)).arg(qRound(m.hole * 100));
                        m.hole = hole;
                        m.state = m.origin;
                    }
        }
    }
    for (Move &m : fresh)
        if (m.state == "segnalata")
            m.sign.clear();                            // nessuna mossa del programma: niente da mettere o togliere
    QJsonArray list;
    for (const Move &m : kept + fresh)
        list.append(toJson(m));
    QJsonObject all = registry(project);
    QJsonObject entry{{"mosse", list}};
    stamp(project, file, &entry, files::read(path));
    all[file] = entry;
    saveRegistry(project, file, all);
    undo.keep = true;
    return result;
}

// Rimette la mossa nelle righe (accettata dopo «lascia com'era», o rifatta da «annulla la scelta»). Vuoto se è andata.
QString apply(QStringList &lines, const QString &block, const QString &written, const QString &after, const QString &until)
{
    if (relocation(written)) {                             // `after`: la riga dopo cui va, o «@L3.4»: dopo quel blocco
        if (lines.contains(written))
            return {};
        auto anchor = [&] { return after.startsWith('@') ? spanOf(lines, after.mid(1)).second - 1 : int(lines.indexOf(after)); };
        const auto [at, end] = unitSpan(lines, block);
        if (at < 0 || anchor() < 0 || (anchor() >= at && anchor() < end))
            return QStringLiteral("Non trovo più il punto in cui se ne parla: la lezione è cambiata.");
        const QStringList moved = cut(lines, at, end, written);
        paste(lines, anchor(), moved);
        return {};
    }
    if (after.startsWith('+')) {                           // le righe dentro il blocco, dal basso: gli indici restano giusti
        const int at = spanOf(lines, block).first;
        if (at < 0)
            return QStringLiteral("Il blocco non è più nella lezione.");
        if (lines.mid(at).contains(written))
            return {};
        QList<int> offsets;
        for (const QString &o : after.split('\n', Qt::SkipEmptyParts))
            offsets << o.mid(1).toInt();
        std::sort(offsets.begin(), offsets.end(), std::greater<int>());
        for (int o : offsets)
            if (at + o <= lines.size())
                lines.insert(at + o, written);
        return {};
    }
    const SignAt found = findSign(lines, block, written, !after.isEmpty());
    if (found.at < 0)
        return QStringLiteral("Il blocco non è più nella lezione.");
    if (found.sign >= 0)
        return {};
    const int at = found.at, end = found.end;
    const bool above = found.above, wraps = found.wraps;
    if (above) {
        blocks::Block b;
        b.marker = at + 1;
        b.line = at + 2;
        lines.insert(groupStart(lines, b), written);
    } else if (wraps) {
        int from = -1, to = -1;                // dalla riga dopo cui apriva a quella dopo cui chiudeva
        for (int k = at; k < end && from < 0; ++k)
            if (lines[k] == after)
                from = k;
        for (int k = from + 1; from >= 0 && k < end && to < 0; ++k)
            if (lines[k] == until)
                to = k;
        if (to < 0)
            return QStringLiteral("Non trovo più il disegno da rimpicciolire: la figura è cambiata.");
        lines.insert(to + 1, QString(CLOSE_SIGN));
        lines.insert(from + 1, written);
    } else {
        int from = -1;                         // la riga dopo cui stava
        for (int k = at; k < end && from < 0; ++k)
            if (lines[k] == after)
                from = k;
        if (from < 0)
            return QStringLiteral("Non trovo più il punto in cui spezzare: il riquadro è cambiato.");
        if (from + 1 < lines.size() && !lines[from + 1].trimmed().isEmpty()) {
            lines.insert(from + 1, written);   // in mezzo a righe piene (fra due voci di un elenco): la riga sola
        } else {
            lines.insert(from + 1, QString());
            lines.insert(from + 2, written);
        }
    }
    return {};
}

QString decide(const Project &project, const QString &file, const QString &block, const QString &state)
{
    QJsonObject all = registry(project);
    QJsonObject entry = all.value(file).toObject();
    QJsonArray list = entry.value("mosse").toArray();
    for (qsizetype i = 0; i < list.size(); ++i) {
        QJsonObject move = list[i].toObject();
        if (move.value("blocco").toString() != block)
            continue;
        // a_mano, agente, risolta, o una mossa che il programma non ha fatto (niente da mettere o togliere): cambia solo
        // ciò che si ricorda
        if ((state != "accettata" && state != "lasciata") || move.value("segno").toString(QString::fromUtf8(SIGN)).isEmpty()) {
            move["stato"] = state;
            list[i] = move;
            entry["mosse"] = list;
            all[file] = entry;
            saveRegistry(project, file, all);
            return {};
        }
        const QString path = project.path(file);
        QStringList lines = files::read(path).split('\n');
        // l'impronta segue la decisione solo se la lezione era ancora quella misurata: una lezione cambiata a mano resta da
        // rimpaginare (decidere una mossa non la misura di nuovo)
        const bool measured = entry.value("impronta").toString() == contentHash(lines.join('\n'));
        // la riga di questa mossa, se c'è: un a capo sopra il blocco (prima dei titoli che lo aprono), o uno spezzamento dentro
        const QString written = move.value("segno").toString(QString::fromUtf8(SIGN));
        if (spanOf(lines, block).first < 0)
            return QStringLiteral("Il blocco non è più nella lezione.");
        const QString after = move.value("dopo").toString();
        if (state == "accettata") {
            if (const QString error = apply(lines, block, written, after, move.value("fino").toString()); !error.isEmpty())
                return error;
        } else if (state == "lasciata") {
            unapply(lines, block, written, after);
        }
        if (!files::write(path, lines.join('\n')))
            return QStringLiteral("Non riesco a scrivere la lezione.");
        move["stato"] = state;
        list[i] = move;
        entry["mosse"] = list;
        if (measured)                                  // togliere una riga può portarsi via una riga vuota
            stamp(project, file, &entry, lines.join('\n'));
        all[file] = entry;
        saveRegistry(project, file, all);
        return {};
    }
    return QStringLiteral("Questa mossa non c'è più.");
}

}

namespace tx::layout {
QList<Shot> shots(const Project &project, const QString &file, const QString &block, const QString &which)
{
    const QString base = shotBase(project, file, block, which);
    const QJsonObject rects = files::readObject(base + ".json");
    const QMap<int, QString> pages = pagesOf(base);
    const int start = pagesOf(base).isEmpty() ? 0 : pagesOf(base).firstKey();          // le chiavi dei contorni partono da qui
    QList<Shot> out;
    for (auto it = pages.cbegin(); it != pages.cend(); ++it) {
        Shot shot{it.value(), {}, it.key()};
        for (const QJsonValue &v : rects.value(QString::number(it.key() - start)).toArray())
            shot.rects << QRectF(v.toObject().value("x").toDouble(), v.toObject().value("y").toDouble(), v.toObject().value("w").toDouble(), v.toObject().value("h").toDouble());
        out << shot;
    }
    return out;
}

QString blockName(const Style &style, const QString &kind, const QString &title)
{
    QString role = kind == "figura" ? QStringLiteral("La figura") : kind == "testo" ? QStringLiteral("Il paragrafo") : QStringLiteral("Il riquadro");
    if (const Style::Environment *env = style.environment(kind))
        for (const Style::Role &r : Style::roles())
            if (r.value == env->role)
                role = r.label;
    return title.isEmpty() ? role : QStringLiteral("%1 «%2»").arg(role, title);
}

void retake(const Project &project, const Style &style, const QString &file, const QString &block, JobControl *control)
{
    retake(project, style, file, QStringList{block}, control);
}

bool retake(const Project &project, const Style &style, const QString &file, const QStringList &blocks, JobControl *control)
{
    if (Compiler::compileSync(project, file, control).hasErrors())
        return false;
    for (const QString &block : blocks) {
        if (control)
            control->check();
        snap(project, style, file, block, "dopo");
    }
    return true;
}

QStringList oldShots(const Project &project, const QString &file)
{
    const QString now = textHash(files::read(project.path(file)));
    const QStringList changed = changedBlocks(project, file);          // quelle «cambiata» non hanno pagine: si rifanno
    QStringList out;
    for (const Move &m : moves(project, file)) {
        if (changed.contains(m.block))
            continue;
        const QString json = shotBase(project, file, m.block, "dopo") + ".json";
        // una mossa che il programma ha fatto, o che è stata applicata, ha un «dopo»: se manca (perso, o la mossa è tornata
        // con la cronologia) si rifà
        const bool owed = m.origin == "fatta" || m.state == "accettata" || m.state == "risolta";
        const QJsonObject made = files::readObject(json);
        if (!QFileInfo::exists(json) ? owed : made.value("testo").toString() != now)
            out << m.block;
    }
    return out;
}

// Toglie delle mosse: la loro riga dalla lezione, la voce dal registro.
static void drop(const Project &project, const QString &file, const QStringList &blocks)
{
    for (const QString &block : blocks)
        decide(project, file, block, "lasciata");                  // la sua riga, se c'è, esce dalla lezione
    QJsonObject all = registry(project);
    QJsonObject entry = all.value(file).toObject();
    QJsonArray kept;
    for (const QJsonValue &v : entry.value("mosse").toArray())
        if (!blocks.contains(v.toObject().value("blocco").toString()))
            kept.append(v);
    entry["mosse"] = kept;
    all[file] = entry;
    saveRegistry(project, file, all);
    // le pagine in piccolo restano: rifacendo la mossa si sovrascrivono, e se la mossa torna (⌘Z) servono ancora
}

int dropAfter(const Project &project, const QString &file, const QString &block, bool edited)
{
    int line = 0;
    const QList<Move> all = moves(project, file);
    for (const Move &m : all)
        if (m.block == block)
            line = m.line;
    QStringList gone;
    for (const Move &m : all)
        if (m.line > line && (edited || m.state == "fatta" || m.state == "proposta" || m.state == "segnalata"))
            gone << m.block;
    if (gone.isEmpty() && !edited)
        return 0;
    drop(project, file, gone);
    QJsonObject registryNow = registry(project);
    QJsonObject entry = registryNow.value(file).toObject();
    // ciò che resta vale per la lezione com'è adesso, se era quella misurata o se la modifica è stata fatta qui; una lezione
    // cambiata altrove resta com'è, perché `lesson` veda da dove. Il seguito è da rimisurare.
    const QString text = files::read(project.path(file));
    if (edited || entry.value("impronta").toString() == contentHash(text))
        stamp(project, file, &entry, text);
    entry["da_rifare"] = true;
    registryNow[file] = entry;
    saveRegistry(project, file, registryNow);
    return int(gone.size());
}

namespace {
// Una riga dell'impaginazione dopo cui si comincia in cima a una colonna (o a una pagina): ciò che segue cade com'era,
// qualunque cosa cambi sopra.
bool freshStart(const QString &line)
{
    static const QRegularExpression re(R"(^\s*(\\par)?\\(newpage|pagebreak|tcbbreak|columnbreak|clearpage)\b.*% impaginazione\s*$)");
    return re.match(line).hasMatch();
}
// Per ogni riga di `lines` (con le mosse), dove starebbe nella lezione senza le mosse: l'indice della riga senza mosse che
// è lei, o che la segue.
QList<int> plainIndex(const QStringList &lines)
{
    QList<int> out;
    int at = 0;
    for (const QString &line : lines) {
        out << at;
        if (!line.trimmed().endsWith(QLatin1String("% impaginazione")))
            ++at;
    }
    return out;
}

Zone zoneOf(const Project &project, const QString &file)
{
    const QString was = registry(project).value(file).toObject().value("impronta").toString();
    const QString text = files::read(project.path(file));
    const QList<Move> all = moves(project, file);
    if (all.isEmpty() || was.isEmpty() || was == contentHash(text))
        return {};
    const QStringList lines = text.split('\n');
    const QStringList now = withoutSigns(lines);
    const QString measured = files::read(measuredPath(project, file, was));
    // le righe diverse, [first, end) in `now` (le mosse non contano); e gli a capo di allora, dove stavano contando dalla fine
    qsizetype first = 0, end = now.size();
    QSet<qsizetype> breaksThen;
    if (!measured.isEmpty() && contentHash(measured) == was) {
        const QStringList withMoves = measured.split('\n'), then = withoutSigns(withMoves);
        while (first < now.size() && first < then.size() && now[first] == then[first])
            ++first;
        qsizetype same = 0;
        while (same < now.size() - first && same < then.size() - first && now[now.size() - 1 - same] == then[then.size() - 1 - same])
            ++same;
        end = now.size() - same;
        const QList<int> at = plainIndex(withMoves);
        for (qsizetype k = 0; k < withMoves.size(); ++k)
            if (freshStart(withMoves[k]))
                breaksThen.insert(then.size() - at[k]);
    }
    // il primo a capo di adesso dopo le righe diverse che c'era anche allora, allo stesso posto rispetto a ciò che segue
    // (uguale). Una riga tolta proprio lì potrebbe essere stata dopo l'a capo: allora non vale.
    const QList<int> at = plainIndex(lines);
    qsizetype reset = now.size() + 1, resetLine = -1;
    for (qsizetype k = 0; k < lines.size() && reset > now.size(); ++k)
        if (freshStart(lines[k]) && (at[k] > end || (at[k] == end && end > first)) && breaksThen.contains(now.size() - at[k])) {
            reset = at[k];
            resetLine = k;
        }
    // il blocco che contiene la prima riga diversa, e dove comincia
    qsizetype start = 0;
    for (qsizetype i = 0; i < now.size() && i <= first; ++i)
        if (blocks::markerOf(now[i]))
            start = i;
    QHash<QString, qsizetype> markerAt;
    Zone zone;
    for (qsizetype i = 0; i < now.size(); ++i)
        if (const auto m = blocks::markerOf(now[i])) {
            markerAt.insert(m->id, i);
            if (i >= start && i < reset)
                zone.blocks << m->id;
        }
    for (const Move &m : all) {
        if (!markerAt.contains(m.block)) {             // un blocco che non c'è più
            zone.moves << m.block;
            continue;
        }
        // un a capo che è nella lezione sta dove sta la sua riga; ogni altra mossa dove sta il suo blocco
        qsizetype where = markerAt.value(m.block);
        if (freshStart(m.sign) && !relocation(m.sign))
            if (const SignAt found = findSign(lines, m.block, m.sign, !m.after.isEmpty()); found.sign >= 0) {
                where = at[found.sign];
                if (found.sign == resetLine)
                    zone.boundary = m.block;
            }
        if (markerAt.value(m.block) >= start && where < reset)
            zone.moves << m.block;
    }
    return zone;
}

// Le righe dell'impaginazione che nessuna mossa del registro ha scritto (un'impaginazione interrotta a metà): da 0.
QList<int> orphans(const QStringList &lines, const QList<Move> &all)
{
    QSet<int> owned;
    for (const Move &m : all) {
        if (m.sign.isEmpty())
            continue;
        if (relocation(m.sign)) {
            owned.insert(int(lines.indexOf(m.sign)));
        } else if (m.after.startsWith('+')) {
            const auto [from, to] = spanOf(lines, m.block);
            for (int k = from; from >= 0 && k < lines.size() && k <= to; ++k)
                if (lines[k].trimmed() == m.sign.trimmed())
                    owned.insert(k);
        } else if (const SignAt found = findSign(lines, m.block, m.sign, !m.after.isEmpty()); found.sign >= 0) {
            owned.insert(found.sign);
            for (int k = found.sign + 1; found.wraps && k < found.end && k < lines.size(); ++k)
                if (lines[k].trimmed() == QLatin1String(CLOSE_SIGN)) {
                    owned.insert(k);
                    break;
                }
        }
    }
    QList<int> out;
    for (int k = 0; k < lines.size(); ++k)
        if (lines[k].trimmed().endsWith(QLatin1String("% impaginazione")) && !owned.contains(k))
            out << k;
    return out;
}

int dropOrphans(const Project &project, const QString &file)
{
    QStringList lines = files::read(project.path(file)).split('\n');
    const QList<int> gone = orphans(lines, moves(project, file));
    for (qsizetype n = gone.size() - 1; n >= 0; --n) {
        const int i = gone[n];
        lines.removeAt(i);
        if (i > 0 && i < lines.size() && lines[i].trimmed().isEmpty() && lines[i - 1].trimmed().isEmpty())
            lines.removeAt(i);                         // delle due righe vuote attorno ne resta una
    }
    if (!gone.isEmpty())
        files::write(project.path(file), lines.join('\n'));
    return int(gone.size());
}
}

QStringList changedBlocks(const Project &project, const QString &file)
{
    return zoneOf(project, file).moves;
}

int dropChanged(const Project &project, const QString &file)
{
    const QStringList gone = changedBlocks(project, file);
    if (!gone.isEmpty())
        drop(project, file, gone);
    return int(gone.size());
}


int reset(const Project &project, const QString &file)
{
    const QString path = project.path(file);
    QStringList lines = files::read(path).split('\n');
    int removed = 0;
    for (const Move &m : moves(project, file))         // i blocchi spostati tornano dov'erano
        if (relocation(m.sign) && unapply(lines, m.block, m.sign, m.after))
            ++removed;
    for (int i = int(lines.size()) - 1; i >= 0; --i) {
        if (!lines[i].trimmed().endsWith(QLatin1String("% impaginazione")))
            continue;
        lines.removeAt(i);
        ++removed;
        if (i > 0 && i < lines.size() && lines[i].trimmed().isEmpty() && lines[i - 1].trimmed().isEmpty())
            lines.removeAt(i);                         // delle due righe vuote attorno ne resta una
    }
    if (removed)
        files::write(path, lines.join('\n'));
    QJsonObject all = registry(project);
    const int moves = int(all.value(file).toObject().value("mosse").toArray().size());
    all.remove(file);
    saveRegistry(project, file, all);
    QDir(project.path("build/impaginazione/" + QFileInfo(file).completeBaseName())).removeRecursively();
    return qMax(removed, moves);
}

QString written(const QString &text)
{
    QStringList out;
    for (const QString &line : text.split('\n'))
        if (!line.trimmed().isEmpty() && !line.trimmed().endsWith(QLatin1String("% impaginazione")) && !blocks::markerOf(line))
            out << line;
    return out.join('\n');
}

QString reopen(const Project &project, const QString &file, const QString &block)
{
    QString origin;
    for (const Move &m : moves(project, file))
        if (m.block == block)
            origin = m.origin;
    if (origin.isEmpty())
        return QStringLiteral("Questa mossa non c'è più.");
    // la riga della mossa: c'è se il programma l'aveva fatta, non c'è se l'aveva solo proposta
    QString error;
    if (origin == "fatta")
        error = decide(project, file, block, "accettata");
    else if (origin == "proposta")
        error = decide(project, file, block, "lasciata");
    if (!error.isEmpty())
        return error;
    return decide(project, file, block, origin == "fatta" ? QStringLiteral("fatta") : origin == "proposta" ? QStringLiteral("proposta") : QStringLiteral("segnalata"));
}

QString entryOf(const Project &project, const QString &file)
{
    return QString::fromUtf8(QJsonDocument(registry(project).value(file).toObject()).toJson(QJsonDocument::Compact));
}

void setEntry(const Project &project, const QString &file, const QString &entry)
{
    QJsonObject all = registry(project);
    const QJsonObject value = QJsonDocument::fromJson(entry.toUtf8()).object();
    if (value.isEmpty())
        all.remove(file);
    else
        all[file] = value;
    saveRegistry(project, file, all);
}

}
