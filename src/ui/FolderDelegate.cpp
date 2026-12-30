#include "FolderDelegate.h"

#include "ActionIcon.h"
#include "FolderIcon.h"
#include "model/IconLibrary.h"
#include "model/SectionModel.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCursor>
#include <QPainter>
#include <QPainterPath>

namespace {
constexpr int Margin = 8;
constexpr int VPadding = 6;
constexpr int LineGap = 2;
constexpr int ChipHPadding = 8;
constexpr int ChipVPadding = 3;
constexpr int ChipSpacing = 4;
constexpr int ChipRadius = 4;
constexpr int ChipIconGap = 5;

QColor blend(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t);
}

// What a chip shows, from left to right: the number that runs it, the icon and the name.
struct ChipContent
{
    QString number;  // with the space after it; empty after the ninth action
    QString icon;    // empty without a known icon
    QString name;    // empty when only the icon shows

    ChipContent(int index, const Action &action)
        : number(index < 9 ? QStringLiteral("%1  ").arg(index + 1) : QString())
        , icon(IconLibrary::find(action.icon) ? action.icon : QString())
        , name(action.iconOnly && !icon.isEmpty() ? QString() : action.name)
    {
    }

    static int iconSize(const QFontMetrics &fm) { return fm.height(); }

    // The space the icon takes, with the gap before the name.
    int iconAdvance(const QFontMetrics &fm) const
    {
        if (icon.isEmpty())
            return 0;
        return iconSize(fm) + (name.isEmpty() ? 0 : ChipIconGap);
    }

    int width(const QFontMetrics &fm) const
    {
        return fm.horizontalAdvance(number) + iconAdvance(fm) + fm.horizontalAdvance(name);
    }
};
} // namespace

QList<QRect> FolderDelegate::chipRects(const QRect &rect, const QFontMetrics &fm,
                                       const QList<Action> &actions)
{
    QList<QRect> rects;
    const int height = fm.height() + 2 * ChipVPadding;
    const int top = rect.top() + (rect.height() - height) / 2;
    int right = rect.right() - Margin;
    // Laid out right to left so the first action sits leftmost.
    for (qsizetype i = actions.size() - 1; i >= 0; --i) {
        const ChipContent content(static_cast<int>(i), actions.at(i));
        const int width = content.width(fm) + 2 * ChipHPadding;
        rects.prepend(QRect(right - width + 1, top, width, height));
        right -= width + ChipSpacing;
    }
    return rects;
}

int FolderDelegate::chipAt(const QRect &rect, const QFontMetrics &fm, const QList<Action> &actions,
                           const QPoint &pos)
{
    const QList<QRect> rects = chipRects(rect, fm, actions);
    for (int i = 0; i < rects.size(); ++i) {
        if (rects.at(i).contains(pos))
            return i;
    }
    return -1;
}

QSize FolderDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    const QFontMetrics fm(option.font);
    return QSize(200, 2 * fm.height() + LineGap + 2 * VPadding);
}

void FolderDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                           const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();

    const QWidget *widget = option.widget;

    // The row paints its own selection. Styles disagree on what "selected" looks like (the
    // Windows 11 style uses a light grey that the highlighted-text colour is unreadable on), so
    // use a light tint of the accent colour and keep the normal text colour.
    const bool selected = opt.state & QStyle::State_Selected;
    const bool hoveredRow = opt.state & QStyle::State_MouseOver;
    const QPalette::ColorGroup group = opt.state & QStyle::State_Active ? QPalette::Active
                                                                          : QPalette::Inactive;
    const QColor base = opt.palette.color(group, QPalette::Base);
    const QColor accent = opt.palette.color(QPalette::Active, QPalette::Highlight);
    const QColor textColor = opt.palette.color(group, QPalette::Text);
    QColor background = base;
    if (selected)
        background = blend(base, accent, group == QPalette::Active ? 0.22 : 0.12);
    else if (hoveredRow)
        background = blend(base, accent, 0.07);
    // Plain rows show the view's own background, which is not Base on macOS.
    if (selected || hoveredRow) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(opt.rect).adjusted(1.5, 1.5, -1.5, -1.5);
        QPainterPath path;
        path.addRoundedRect(r, 4, 4);
        painter->fillPath(path, background);
        if (selected) {
            painter->setPen(QPen(accent, 1.5));
            painter->drawPath(path);
        }
        painter->restore();
    }

    const QFontMetrics fm(opt.font);
    const auto actions = index.data(SectionModel::ActionsRole).value<QList<Action>>();
    const QList<QRect> chips = chipRects(opt.rect, fm, actions);

    int hovered = -1;
    if (widget && (opt.state & QStyle::State_MouseOver)) {
        // Item rects are in viewport coordinates.
        const auto *view = qobject_cast<const QAbstractItemView *>(widget);
        const QWidget *viewport = view ? view->viewport() : widget;
        const QPoint pos = viewport->mapFromGlobal(QCursor::pos());
        hovered = chipAt(opt.rect, fm, actions, pos);
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);

    QFont nameFont = opt.font;
    nameFont.setBold(true);
    const QFontMetrics nameFm(nameFont);
    const int nameTop = opt.rect.top() + VPadding;

    // Icon, as tall as the two lines of text.
    const int iconSide = nameFm.height() + LineGap + fm.height();
    const QRect iconRect(opt.rect.left() + Margin, nameTop, iconSide, iconSide);
    QColor placeholder = index.data(SectionModel::PlaceholderColorRole).value<QColor>();
    if (!placeholder.isValid())
        placeholder = FolderIcon::defaultPlaceholderColor(opt.palette);
    FolderIcon::paint(painter, iconRect, index.data(SectionModel::IconSourceRole).toString(),
                      placeholder, textColor, background, painter->device()->devicePixelRatioF());

    // Name and path.
    const int textRight = chips.isEmpty() ? opt.rect.right() - Margin : chips.first().left() - Margin;
    const int textLeft = iconRect.right() + 1 + Margin;
    const int textWidth = qMax(0, textRight - textLeft);

    painter->setFont(nameFont);
    painter->setPen(textColor);
    painter->drawText(QRect(textLeft, nameTop, textWidth, nameFm.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      nameFm.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                        textWidth));

    painter->setFont(opt.font);
    painter->setPen(blend(textColor, background, 0.4));
    painter->drawText(QRect(textLeft, nameTop + nameFm.height() + LineGap, textWidth, fm.height()),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      fm.elidedText(index.data(SectionModel::PathRole).toString(), Qt::ElideMiddle,
                                    textWidth));

    // Action chips.
    const QColor chipFill = opt.palette.color(group, QPalette::Button);
    const QColor chipText = opt.palette.color(group, QPalette::ButtonText);
    const QColor chipBorder = blend(chipText, chipFill, 0.7);
    const QColor hoverFill = blend(chipFill, opt.palette.color(group, QPalette::Highlight), 0.35);
    for (int i = 0; i < chips.size(); ++i) {
        const QRectF r = QRectF(chips.at(i)).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(r, ChipRadius, ChipRadius);
        const QColor fill = i == hovered ? hoverFill : chipFill;
        painter->fillPath(path, fill);
        painter->setPen(chipBorder);
        painter->drawPath(path);
        painter->setPen(chipText);

        const ChipContent content(i, actions.at(i));
        QRect rest = chips.at(i).adjusted(ChipHPadding, 0, 0, 0);
        painter->drawText(rest, Qt::AlignLeft | Qt::AlignVCenter, content.number);
        rest.setLeft(rest.left() + fm.horizontalAdvance(content.number));
        if (!content.icon.isEmpty()) {
            const int side = ChipContent::iconSize(fm);
            painter->drawPixmap(QPoint(rest.left(), rest.top() + (rest.height() - side) / 2),
                                ActionIcon::pixmap(content.icon, side,
                                                   painter->device()->devicePixelRatioF(), chipText,
                                                   fill));
        }
        rest.setLeft(rest.left() + content.iconAdvance(fm));
        painter->drawText(rest, Qt::AlignLeft | Qt::AlignVCenter, content.name);
    }

    painter->restore();
}
