#include "ActionIcon.h"

#include "model/IconLibrary.h"

#include <QPainter>
#include <QPalette>
#include <QPixmapCache>
#include <QSvgRenderer>
#include <QtMath>

#include <algorithm>

namespace ActionIcon {

namespace {
// Below this contrast with the background, a logo is drawn in the text colour.
constexpr double MinimumContrast = 1.8;

// The relative luminance of WCAG 2, from 0 (black) to 1 (white).
double luminance(const QColor &color)
{
    const auto channel = [](double value) {
        return value <= 0.04045 ? value / 12.92 : qPow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.redF()) + 0.7152 * channel(color.greenF())
           + 0.0722 * channel(color.blueF());
}

double contrast(const QColor &a, const QColor &b)
{
    const auto [low, high] = std::minmax({luminance(a), luminance(b)});
    return (high + 0.05) / (low + 0.05);
}
} // namespace

QPixmap pixmap(const QString &id, int size, qreal devicePixelRatio, const QColor &text,
               const QColor &background)
{
    const IconLibrary::Icon *icon = IconLibrary::find(id);
    if (!icon || size <= 0)
        return {};
    const bool ownColor =
        icon->color.isValid() && contrast(icon->color, background) >= MinimumContrast;
    const QColor color = ownColor ? icon->color : text;

    const int side = qCeil(size * devicePixelRatio);
    const QString key =
        QStringLiteral("favdir-action-icon|%1|%2|%3").arg(id).arg(side).arg(color.rgba());
    QPixmap result;
    if (!QPixmapCache::find(key, &result)) {
        result = QPixmap(side, side);
        result.fill(Qt::transparent);
        QSvgRenderer renderer(IconLibrary::svg(*icon, color));
        QPainter painter(&result);
        painter.setOpacity(color.alphaF());
        renderer.render(&painter, QRectF(0, 0, side, side));
        painter.end();
        QPixmapCache::insert(key, result);
    }
    result.setDevicePixelRatio(devicePixelRatio);
    return result;
}

QIcon icon(const QString &id, int size, qreal devicePixelRatio, const QPalette &palette)
{
    const QPixmap image = pixmap(id, size, devicePixelRatio, palette.color(QPalette::WindowText),
                                 palette.color(QPalette::Window));
    return image.isNull() ? QIcon() : QIcon(image);
}

} // namespace ActionIcon
