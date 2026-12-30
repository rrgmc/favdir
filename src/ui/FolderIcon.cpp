#include "FolderIcon.h"

#include "ActionIcon.h"
#include "model/AndroidIcon.h"
#include "model/IconFinder.h"
#include "model/IconLibrary.h"

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmapCache>
#include <QSet>

#include <cmath>

namespace {
constexpr qreal BoxRadius = 4;

// Reads the image (or draws an Android XML icon), picking from a multi-size file (.ico, .icns)
// the smallest one that is at least `target` pixels, or else the largest.
QImage readImage(const QString &path, int target)
{
    if (path.endsWith(QLatin1String(".xml"), Qt::CaseInsensitive))
        return AndroidIcon::render(path, target);
    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (reader.imageCount() > 1) {
        const QList<QSize> sizes = IconFinder::imageSizes(path);
        int best = -1;
        int bestSide = 0;
        for (int i = 0; i < sizes.size(); ++i) {
            const QSize s = sizes.at(i);
            const int side = std::min(s.width(), s.height());
            const bool better = best < 0 || (bestSide < target ? side > bestSide
                                                               : side >= target && side < bestSide);
            if (side > 0 && better) {
                best = i;
                bestSide = side;
            }
        }
        reader.jumpToImage(std::max(best, 0));
    }
    // Vector images draw sharp at any size when asked for it up front.
    const QSize natural = reader.size();
    if (reader.format() == "svg" || reader.format() == "svgz") {
        if (natural.isValid() && !natural.isEmpty())
            reader.setScaledSize(natural.scaled(target, target, Qt::KeepAspectRatio));
    }
    return reader.read();
}
} // namespace

QColor FolderIcon::defaultPlaceholderColor(const QPalette &palette)
{
    const QColor base = palette.color(QPalette::Base);
    return base.lightnessF() > 0.5 ? base.darker(112) : base.lighter(160);
}

QPixmap FolderIcon::pixmap(const QString &path, int size, qreal devicePixelRatio)
{
    if (path.isEmpty() || size <= 0)
        return {};
    const QFileInfo info(path);
    if (!info.isFile())
        return {};
    const int pixels = static_cast<int>(std::ceil(size * devicePixelRatio));
    const QString cacheKey = QStringLiteral("favdir-icon:%1:%2:%3:%4")
                                 .arg(info.absoluteFilePath())
                                 .arg(info.lastModified().toMSecsSinceEpoch())
                                 .arg(info.size())
                                 .arg(pixels);
    // Files that failed once are not read again on every repaint, until they change.
    static QSet<QString> failed;
    if (failed.contains(cacheKey))
        return {};
    QPixmap result;
    if (QPixmapCache::find(cacheKey, &result))
        return result;

    QImage image = readImage(path, pixels);
    if (image.isNull()) {
        failed.insert(cacheKey);
        return {};
    }
    if (image.size() != image.size().scaled(pixels, pixels, Qt::KeepAspectRatio))
        image = image.scaled(pixels, pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    result = QPixmap::fromImage(image);
    result.setDevicePixelRatio(devicePixelRatio);
    QPixmapCache::insert(cacheKey, result);
    return result;
}

void FolderIcon::paint(QPainter *painter, const QRect &rect, const QString &iconSource,
                       const QColor &placeholder, const QColor &text, const QColor &background,
                       qreal devicePixelRatio)
{
    const int side = std::min(rect.width(), rect.height());
    const QRect square(rect.left() + (rect.width() - side) / 2,
                       rect.top() + (rect.height() - side) / 2, side, side);
    const QPixmap image =
        IconLibrary::isId(iconSource)
            ? ActionIcon::pixmap(iconSource, side, devicePixelRatio, text, background)
            : pixmap(iconSource, side, devicePixelRatio);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    if (!image.isNull()) {
        const QSizeF logical = image.deviceIndependentSize();
        const QPointF topLeft(square.left() + (side - logical.width()) / 2,
                              square.top() + (side - logical.height()) / 2);
        painter->drawPixmap(topLeft, image);
    } else {
        QPainterPath path;
        path.addRoundedRect(QRectF(square), BoxRadius, BoxRadius);
        painter->fillPath(path, placeholder);
    }
    painter->restore();
}
