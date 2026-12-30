#pragma once

#include <QColor>
#include <QPixmap>
#include <QRect>
#include <QString>

class QPainter;
class QPalette;

// The icon at the start of a folder row: the folder's image or bundled icon, or a plain box when it has
// none.
namespace FolderIcon {

// The box colour when the settings name none: the row background, a little darker (or, on a
// dark background, a little lighter), so the box shows without drawing attention.
QColor defaultPlaceholderColor(const QPalette &palette);

// The image at `path` fitted into a square of `size` logical pixels, cached until the file
// changes. Null when the file is missing or cannot be read.
QPixmap pixmap(const QString &path, int size, qreal devicePixelRatio);

// Paints the icon (Folder::iconSource()) centered in `rect`, or the placeholder box in
// `placeholder` when there is no icon that can be drawn. A bundled icon is drawn for that `text`
// color and `background`, as ActionIcon does.
void paint(QPainter *painter, const QRect &rect, const QString &iconSource,
           const QColor &placeholder, const QColor &text, const QColor &background,
           qreal devicePixelRatio);

} // namespace FolderIcon
