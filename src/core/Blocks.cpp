#include "core/Blocks.h"

#include "core/Project.h"

#include <QRegularExpression>

using RE = QRegularExpression;

namespace tx::blocks {

namespace {
// Una riga che può essere un marcatore: comincia, dopo il rientro, con «%».
bool maybeMarker(const QString &line)
{
    for (const QChar c : line)
        if (!c.isSpace())
            return c == u'%';
    return false;
}
const RE &markerRe()
{
    // anche senza numero, «% @L · fonte p.2»: lo scrive l'agente sopra un blocco nuovo, mark lo numera
    static const RE re(R"(^\s*%\s*@(?:(L\d+\.\d+)|L(?=\s*·))\s*(?:·\s*(.*?))?\s*$)");
    return re;
}

// Le righe che non sono contenuto: ciò che apre un blocco, i cambi di pagina.
bool structural(const QString &line)
{
    static const QStringList breaks{"\\clearpage", "\\newpage", "\\pagebreak", "\\vspace"};
    for (const QString &b : breaks)
        if (line.startsWith(b))
            return true;
    return opens(line);
}

// L'ambiente che si apre all'inizio della riga (già senza rientro); vuoto se non comincia con un \begin.
QString beginOf(const QString &line)
{
    if (!line.startsWith(QLatin1String("\\begin{")))  // la via corta: quasi nessuna riga apre un ambiente
        return {};
    static const RE begin(R"(^\\begin\{([A-Za-z]+\*?)\})");
    return begin.match(line).captured(1);
}

QString unitOf(const QString &line, const Units &units)
{
    const QString env = beginOf(line);
    if (units.boxes.contains(env))
        return env;
    return units.figures.contains(env) ? QStringLiteral("figura") : QString();
}

int depthChange(const QString &line);

// L'unità che comincia alla riga i: un riquadro, una figura (anche un ambiente «drawn» con un disegno dentro), o niente.
QString unitAt(const QStringList &lines, qsizetype i, const Units &units)
{
    const QString line = lines[i].trimmed();
    if (const QString unit = unitOf(line, units); !unit.isEmpty())
        return unit;
    if (!units.drawn.contains(beginOf(line)))
        return {};
    QStringList body;
    int depth = 0;
    for (qsizetype j = i; j < lines.size(); ++j) {
        depth += depthChange(lines[j]);
        body << lines[j];
        if (depth <= 0)
            break;
    }
    return drawingIn(body.join('\n')).isEmpty() ? QString() : QStringLiteral("figura");
}

int depthChange(const QString &line)
{
    // la via corta: una riga senza \begin né \end non cambia la profondità
    return line.contains(QLatin1String("\\begin{")) || line.contains(QLatin1String("\\end{")) ? environmentBalance(line) : 0;
}
}

std::optional<Marker> markerOf(const QString &line)
{
    const auto m = markerRe().match(line);
    if (!m.hasMatch())
        return std::nullopt;
    return Marker{m.captured(1), m.captured(2).trimmed()};
}

QString sourceName(const QString &source)
{
    static const RE tail(R"(\s+(?:pp?\.|r\.)\s*[\d\s,–-]+$)");
    return QString(source).remove(tail).trimmed();
}

bool hasMarkers(const QString &tex)
{
    for (qsizetype at = tex.indexOf(QLatin1String("@L")); at >= 0; at = tex.indexOf(QLatin1String("@L"), at + 2)) {
        const qsizetype start = tex.lastIndexOf('\n', at) + 1, end = tex.indexOf('\n', at);
        if (markerOf(tex.mid(start, end < 0 ? -1 : end - start)))
            return true;
    }
    return false;
}

QStringList sourcesNamed(const QString &tex)
{
    QStringList out;
    for (const QStringView line : QStringView(tex).split(u'\n'))
        if (line.contains(u'@'))
            if (const auto m = markerOf(line.toString()); m && !m->source.isEmpty())
                if (const QString name = sourceName(m->source); !out.contains(name))
                    out << name;
    return out;
}

bool opens(QStringView line)
{
    const QStringView t = line.trimmed();
    if (!t.startsWith(u'\\'))
        return false;
    return isHeading(t) || t.startsWith(u"\\label{") || (t.startsWith(u"\\lezione") && lessonIn(t).found)
           || (t.startsWith(u"\\approfondimento") && !deepeningIn(t).isNull());
}

bool endsParagraph(QStringView line)
{
    const QStringView t = line.trimmed();
    static const RE structure(R"(^(\\begin\{|\\end\{|\\\[|\\\]|\\paragraph|\\item\b|\\caption|\\includegraphics|\\imgslot|\$\$))");
    return t.isEmpty() || t.startsWith(u'%') || opens(t) || structure.matchView(t).hasMatch();
}

QString drawingIn(const QString &tex)
{
    static const RE drawing(R"(\\begin\{(tikzpicture|circuitikz|axis)\}|\\(includegraphics|imgslot)(?![A-Za-z]))");
    for (const QString &line : tex.split('\n'))
        if (const auto m = drawing.matchView(uncommented(line)); m.hasMatch())
            return m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
    return {};
}

namespace {
const RE &figureRe()
{
    static const RE re(R"(%\s*img\s+([\w.-]+))");
    return re;
}
}

QString figureSign(const QString &id) { return QStringLiteral("% img ") + id; }

QString figureOf(const QString &line)
{
    if (!line.contains(QLatin1String("img")))
        return {};
    return figureRe().match(line).captured(1);
}

QStringList figuresIn(const QString &tex)
{
    QStringList out;
    for (auto it = figureRe().globalMatch(tex); it.hasNext();)
        out << it.next().captured(1);
    return out;
}

QString withoutFigureSign(const QString &line)
{
    static const RE sign(R"(\s*%\s*img\s+[\w.-]+\s*$)");
    return QString(line).remove(sign);
}

QString renameFigure(const QString &tex, const QString &from, const QString &to)
{
    return QString(tex).replace(RE(R"((%\s*img\s+))" + RE::escape(from) + R"((?![\w.-]))"), "\\1" + to);
}

bool carriesMarks(const QString &text)
{
    for (const QString &line : text.split('\n'))
        if (markerOf(line) || !figureOf(line).isEmpty())
            return true;
    return false;
}

QList<int> Block::pages() const
{
    static const RE re(R"(\bpp?\.\s*(\d+)(?:\s*[-–]\s*(\d+))?)");
    QList<int> out;
    for (auto it = re.globalMatch(source); it.hasNext();) {
        const auto m = it.next();
        const int first = m.captured(1).toInt(), last = m.captured(2).isEmpty() ? first : m.captured(2).toInt();
        for (int p = first; p <= last && p - first < 50; ++p)
            out << p;
    }
    return out;
}

QList<Block> parse(const QString &tex, const Units &units)
{
    static const RE titleRe(R"(^\\begin\{[A-Za-z]+\*?\}\[\{?([^\]]*?)\}?\])");
    const QStringList lines = tex.split('\n');
    QList<Block> out;
    int pending = 0;                                   // un marcatore che aspetta il suo blocco
    QString pendingId, pendingSource;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        if (const auto m = maybeMarker(lines[i]) ? markerRe().match(lines[i]) : QRegularExpressionMatch(); m.hasMatch()) {
            pending = i + 1;
            pendingId = m.captured(1);
            pendingSource = m.captured(2);
            continue;
        }
        if (line.isEmpty() || line.startsWith('%') || structural(line))
            continue;
        Block block;
        block.line = i + 1;
        if (pending) {
            block.marker = pending;
            block.id = pendingId;
            block.source = pendingSource;
            pending = 0;
        }
        const QString unit = unitAt(lines, i, units);
        int last = i;
        if (!unit.isEmpty()) {                         // un riquadro o una figura: fino al suo \end (e alla didascalia)
            block.kind = unit;
            block.title = titleRe.match(line).captured(1).trimmed();
            int depth = 0;
            for (last = i; last < lines.size(); ++last) {
                depth += depthChange(lines[last]);
                if (depth <= 0)
                    break;
            }
            last = qMin(last, int(lines.size()) - 1);
            while (unit == "figura" && last + 1 < lines.size() && lines[last + 1].trimmed().contains("caption")) {
                ++last;                                // la didascalia non si separa dalla figura, nemmeno se va su più righe
                int open = braceBalance(lines[last]);
                while (open > 0 && last + 1 < lines.size()) {
                    ++last;
                    open += braceBalance(lines[last]);
                }
            }
        } else {                                       // testo: fino al prossimo riquadro, figura, titolo o marcatore
            block.kind = "testo";
            block.title = line.left(60);
            int depth = 0;
            for (int j = i; j < lines.size(); ++j) {
                const QString t = lines[j].trimmed();
                if (j > i && depth == 0 && (t.startsWith('%') ? markerRe().match(lines[j]).hasMatch() : structural(t) || !unitAt(lines, j, units).isEmpty()))
                    break;
                depth = qMax(0, depth + depthChange(lines[j]));
                if (!t.isEmpty() && !t.startsWith('%'))
                    last = j;
            }
        }
        block.endLine = last + 1;
        i = last;
        out << block;
    }
    return out;
}

QString markerLine(const QString &id, const QString &source)
{
    return source.trimmed().isEmpty() ? QStringLiteral("% @%1").arg(id) : QStringLiteral("% @%1 · %2").arg(id, source.trimmed());
}

QString mark(const QString &tex, int lesson, const Units &units, const std::function<QString(const Block &)> &source, int *next)
{
    const QList<Block> all = parse(tex, units);
    QStringList lines = tex.split('\n');
    // il numero di ogni blocco: quello della lezione che lo contiene (il \lezione{N} più vicino sopra di lui, in un file
    // con più lezioni: un argomento), se no `lesson`; poi il primo indice libero per quel numero nel file. Prima ogni
    // blocco nuovo prendeva il numero della prima lezione del file («L0.1» in un argomento)
    QList<int> pieceAt(lines.size() + 1, lesson);
    for (int i = 0, current = lesson; i < lines.size(); ++i) {
        if (lines[i].contains(QLatin1String("\\lezione")))
            if (const LessonMark m = lessonIn(lines[i]); m.found && m.number.toInt() > 0)
                current = m.number.toInt();
        pieceAt[i + 1] = current;
    }
    QHash<int, int> nextOf;                            // per numero di lezione: il prossimo indice
    static const RE own(R"(^L(\d+)\.(\d+)$)");
    for (const Block &block : all)
        if (const auto m = own.match(block.id); m.hasMatch())
            nextOf[m.captured(1).toInt()] = qMax(nextOf.value(m.captured(1).toInt()), m.captured(2).toInt());
    int n = next ? *next : 0;
    auto id = [&](int line) {
        if (next)                                      // chi numera da sé (la conversione, una lezione sola)
            return QStringLiteral("L%1.%2").arg(lesson).arg(n++);
        const int number = pieceAt.value(line, lesson);
        return QStringLiteral("L%1.%2").arg(number).arg(++nextOf[number]);
    };
    QList<std::pair<int, QString>> inserts;            // dal fondo, così le righe sopra non si spostano
    for (const Block &block : all) {
        if (block.marker && block.id.isEmpty()) {     // un marcatore senza numero: il numero, la fonte resta
            const QString indent = indentOf(lines[block.marker - 1]);
            lines[block.marker - 1] = indent + markerLine(id(block.marker), block.source);
            continue;
        }
        if (block.marker)
            continue;
        const QString indent = indentOf(lines[block.line - 1]);
        inserts.prepend({block.line - 1, indent + markerLine(id(block.line), source ? source(block) : QString())});
    }
    for (const auto &[at, marker] : inserts)
        lines.insert(at, marker);
    if (next)
        *next = n;
    return lines.join('\n');
}

}
