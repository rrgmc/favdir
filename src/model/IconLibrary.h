#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QColor>
#include <QList>
#include <QString>

// The bundled icons that actions and folders can show: line icons for general use (Lucide) and brand logos
// (Simple Icons and Lobe Icons). They are read from resources/actionicons/icons.tsv, which
// tools/make_action_icons.py builds, the first time one is needed.
namespace IconLibrary {

struct Icon
{
    QString id;  // "lucide:square-terminal", "brand:claude"
    QString title;
    QColor color;  // the brand's colour; invalid for a line icon, which takes the text colour
    QString keywords;
    QByteArrayView markup;  // SVG shapes in a 24 by 24 box
};

// AI tools first, then the line icons, then the other brands.
const QList<Icon> &icons();

// Whether `text` has the form of an id, known or not. No absolute path has it, nor any file name on
// Windows.
bool isId(const QString &text);

// Null for an unknown id, such as one from a newer version of favdir.
const Icon *find(const QString &id);

// The icons that have, for every word of `text`, a word in their title or keywords that starts with
// it. The icon with `text` as its title comes first, then those whose title starts with it, then
// those with it elsewhere in the title. All icons for an empty text.
QList<const Icon *> search(const QString &text);

// The icon as an SVG file, drawn in `color`.
QByteArray svg(const Icon &icon, const QColor &color);

// Where the icons come from, and their licences.
QString licenses();

} // namespace IconLibrary
