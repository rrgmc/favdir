#include "WindowPlacement.h"

#include <QStringList>

#include <algorithm>
#include <cstdlib>

namespace WindowPlacement {

QString setupKey(const QList<QRect> &screens)
{
    QList<QRect> sorted = screens;
    std::sort(sorted.begin(), sorted.end(), [](const QRect &a, const QRect &b) {
        return std::pair(a.x(), a.y()) < std::pair(b.x(), b.y());
    });
    QStringList parts;
    for (const QRect &r : sorted)
        parts.append(QStringLiteral("%1x%2%3%4%5%6")
                         .arg(r.width())
                         .arg(r.height())
                         .arg(r.x() < 0 ? QLatin1Char('-') : QLatin1Char('+'))
                         .arg(std::abs(r.x()))
                         .arg(r.y() < 0 ? QLatin1Char('-') : QLatin1Char('+'))
                         .arg(std::abs(r.y())));
    return parts.join(QLatin1Char(','));
}

QRect placed(const QRect &saved, const QList<QRect> &available, const QMargins &frame)
{
    if (available.isEmpty() || !saved.isValid())
        return saved;

    // The screen that holds the centre, else the one the window overlaps most.
    const QRect *screen = nullptr;
    for (const QRect &a : available) {
        if (a.contains(saved.center())) {
            screen = &a;
            break;
        }
    }
    if (!screen) {
        qint64 best = 0;
        for (const QRect &a : available) {
            const QRect overlap = a.intersected(saved);
            const qint64 area = qint64(overlap.width()) * overlap.height();
            if (!overlap.isEmpty() && area > best) {
                best = area;
                screen = &a;
            }
        }
    }
    const bool lost = !screen;
    if (lost)
        screen = &available.first();

    QRect result = saved;
    // Fit the frame inside the screen.
    result.setWidth(std::min(result.width(), screen->width() - frame.left() - frame.right()));
    result.setHeight(std::min(result.height(), screen->height() - frame.top() - frame.bottom()));
    if (lost)
        result.moveCenter(screen->center());

    const QRect inside = screen->marginsRemoved(frame);
    if (result.left() < inside.left())
        result.moveLeft(inside.left());
    else if (result.right() > inside.right())
        result.moveRight(inside.right());
    if (result.top() < inside.top())
        result.moveTop(inside.top());
    else if (result.bottom() > inside.bottom())
        result.moveBottom(inside.bottom());
    return result;
}

} // namespace WindowPlacement
