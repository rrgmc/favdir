#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

class QPalette;

// Draws the icons of IconLibrary for the action buttons, the folder rows, the menus and the
// dialogs.
namespace ActionIcon {

// The icon in a square of `size` logical pixels, cached. A line icon takes the `text` colour, and
// so does a logo that would hardly show on `background`, such as a black one in dark mode. Null
// for an unknown id.
QPixmap pixmap(const QString &id, int size, qreal devicePixelRatio, const QColor &text,
               const QColor &background);

// The icon for a menu or a list, in the palette's window colours. Null for an unknown id.
QIcon icon(const QString &id, int size, qreal devicePixelRatio, const QPalette &palette);

} // namespace ActionIcon
