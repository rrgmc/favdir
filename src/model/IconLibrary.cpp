#include "IconLibrary.h"

#include <QFile>
#include <QHash>

#include <algorithm>
#include <array>

// Resources in a static library are not registered by themselves, and the macro cannot be used
// inside a namespace.
static void initResources()
{
    Q_INIT_RESOURCE(actionicons);
}

namespace IconLibrary {

namespace {
// Whether a word of `text` starts with `start`: "git" is in "Git branch", not in "digit".
bool hasWordStart(const QString &text, const QString &start)
{
    qsizetype at = text.indexOf(start, 0, Qt::CaseInsensitive);
    while (at > 0 && text.at(at - 1).isLetterOrNumber())
        at = text.indexOf(start, at + 1, Qt::CaseInsensitive);
    return at >= 0;
}

QList<Icon> read()
{
    initResources();
    QFile file(QStringLiteral(":/actionicons/icons.tsv"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // The markup of the icons points into this.
    static const QByteArray data = file.readAll();

    QList<Icon> result;
    result.reserve(data.count('\n'));
    qsizetype start = 0;
    while (start < data.size()) {
        const qsizetype newline = data.indexOf('\n', start);
        const qsizetype end = newline < 0 ? data.size() : newline;
        // id, title, colour, keywords, markup
        std::array<QByteArrayView, 5> fields;
        qsizetype from = start;
        for (size_t i = 0; i < fields.size(); ++i) {
            const qsizetype tab = i + 1 < fields.size() ? data.indexOf('\t', from) : end;
            if (tab < 0 || tab > end)
                break;
            fields[i] = QByteArrayView(data).sliced(from, tab - from);
            from = tab + 1;
        }
        start = end + 1;
        if (fields[4].isEmpty())
            continue;
        result.append({QString::fromUtf8(fields[0]), QString::fromUtf8(fields[1]),
                       fields[2].isEmpty() ? QColor()
                                           : QColor(QLatin1Char('#') + QString::fromLatin1(fields[2])),
                       QString::fromUtf8(fields[3]), fields[4]});
    }
    return result;
}
} // namespace

const QList<Icon> &icons()
{
    static const QList<Icon> all = read();
    return all;
}

bool isId(const QString &text)
{
    return text.startsWith(QLatin1String("lucide:")) || text.startsWith(QLatin1String("brand:"));
}

const Icon *find(const QString &id)
{
    if (id.isEmpty())
        return nullptr;
    static const QHash<QString, const Icon *> byId = [] {
        QHash<QString, const Icon *> index;
        index.reserve(icons().size());
        for (const Icon &icon : icons())
            index.insert(icon.id, &icon);
        return index;
    }();
    return byId.value(id);
}

QList<const Icon *> search(const QString &text)
{
    const QString phrase = text.simplified();
    const QStringList words = phrase.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    enum Rank { SameTitle, TitleStart, InTitle, Elsewhere, RankCount };
    std::array<QList<const Icon *>, RankCount> ranked;
    for (const Icon &icon : icons()) {
        const bool matches = std::all_of(words.cbegin(), words.cend(), [&icon](const QString &word) {
            return hasWordStart(icon.title, word) || hasWordStart(icon.keywords, word);
        });
        if (!matches)
            continue;
        const qsizetype at = icon.title.indexOf(phrase, 0, Qt::CaseInsensitive);
        const Rank rank = at < 0                              ? Elsewhere
                          : at > 0                            ? InTitle
                          : icon.title.size() == phrase.size() ? SameTitle
                                                              : TitleStart;
        ranked[rank].append(&icon);
    }
    QList<const Icon *> result;
    for (const QList<const Icon *> &part : ranked)
        result += part;
    return result;
}

QByteArray svg(const Icon &icon, const QColor &color)
{
    const QByteArray name = color.name(QColor::HexRgb).toLatin1();
    const QByteArray style =
        icon.color.isValid()
            ? "fill=\"" + name + '"'
            : "fill=\"none\" stroke=\"" + name
                  + "\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\"";
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\"><g " + style + '>'
           + icon.markup.toByteArray().replace("currentColor", name) + "</g></svg>";
}

QString licenses()
{
    initResources();
    QFile file(QStringLiteral(":/actionicons/LICENSES.txt"));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

} // namespace IconLibrary
