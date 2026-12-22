#include "ActionIconDialog.h"

#include "ActionIcon.h"
#include "model/IconLibrary.h"

#include <QAbstractListModel>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

namespace {
constexpr int IconSize = 24;
constexpr int CellSize = 44;
constexpr int CellRadius = 6;

// Draws the icon in the middle of its cell, on a tint of the accent colour when selected. The
// default delegate leaves room for a text below the icon.
class IconDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const bool selected = option.state & QStyle::State_Selected;
        if (selected || option.state & QStyle::State_MouseOver) {
            const QColor accent = option.palette.color(QPalette::Active, QPalette::Highlight);
            QColor tint = accent;
            tint.setAlphaF(selected ? 0.25f : 0.1f);
            painter->setPen(selected ? QPen(accent, 1.5) : QPen(Qt::NoPen));
            painter->setBrush(tint);
            painter->drawRoundedRect(QRectF(option.rect).adjusted(2, 2, -2, -2), CellRadius,
                                     CellRadius);
        }
        const QRect icon = QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter,
                                               QSize(IconSize, IconSize), option.rect);
        painter->drawPixmap(icon.topLeft(), index.data(Qt::DecorationRole).value<QPixmap>());
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(CellSize, CellSize);
    }
};
} // namespace

// The icons that match the filter. Each is drawn only when it scrolls into view.
class ActionIconModel : public QAbstractListModel
{
public:
    explicit ActionIconModel(QWidget *view)
        : QAbstractListModel(view)
        , m_view(view)
    {
        setFilter({});
    }

    void setFilter(const QString &text)
    {
        beginResetModel();
        m_icons = IconLibrary::search(text);
        endResetModel();
    }

    const IconLibrary::Icon *iconAt(const QModelIndex &index) const
    {
        return index.isValid() && index.row() < m_icons.size() ? m_icons.at(index.row()) : nullptr;
    }

    int rowOf(const QString &id) const
    {
        for (qsizetype i = 0; i < m_icons.size(); ++i) {
            if (m_icons.at(i)->id == id)
                return static_cast<int>(i);
        }
        return -1;
    }

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(m_icons.size());
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        const IconLibrary::Icon *icon = iconAt(index);
        if (!icon)
            return {};
        switch (role) {
        case Qt::DecorationRole: {
            const QPalette palette = m_view->palette();
            return ActionIcon::pixmap(icon->id, IconSize, m_view->devicePixelRatioF(),
                                      palette.color(QPalette::Text), palette.color(QPalette::Base));
        }
        case Qt::ToolTipRole:
        case Qt::AccessibleTextRole:
            return icon->title;
        default:
            return {};
        }
    }

private:
    const QWidget *m_view;
    QList<const IconLibrary::Icon *> m_icons;
};

ActionIconDialog::ActionIconDialog(const QString &current, QWidget *parent)
    : QDialog(parent)
    , m_iconId(current)
    , m_filter(new QLineEdit(this))
    , m_list(new QListView(this))
    , m_title(new QLabel(this))
{
    setWindowTitle(tr("Choose action icon"));
    m_filter->setPlaceholderText(tr("Search, for example terminal, play or Claude"));
    m_filter->setClearButtonEnabled(true);

    m_model = new ActionIconModel(m_list);
    m_list->setModel(m_model);
    m_list->setItemDelegate(new IconDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setViewMode(QListView::IconMode);
    m_list->setMovement(QListView::Static);
    m_list->setResizeMode(QListView::Adjust);
    m_list->setUniformItemSizes(true);
    m_list->setIconSize(QSize(IconSize, IconSize));
    m_list->setGridSize(QSize(CellSize, CellSize));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_ok = buttons->button(QDialogButtonBox::Ok);
    QPushButton *none = buttons->addButton(tr("&No icon"), QDialogButtonBox::ResetRole);
    none->setEnabled(!current.isEmpty());

    connect(m_filter, &QLineEdit::textChanged, this, &ActionIconDialog::applyFilter);
    connect(m_list->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &ActionIconDialog::updateSelection);
    connect(m_list, &QListView::doubleClicked, this, &QDialog::accept);
    connect(none, &QPushButton::clicked, this, [this] {
        m_iconId.clear();
        accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_filter);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_title);
    layout->addWidget(buttons);
    resize(560, 480);
    select(current);
    m_filter->setFocus();
}

void ActionIconDialog::applyFilter()
{
    m_model->setFilter(m_filter->text());
    select(m_iconId);
}

void ActionIconDialog::select(const QString &id)
{
    const QModelIndex index = m_model->index(qMax(0, m_model->rowOf(id)));
    m_list->setCurrentIndex(index);
    if (index.isValid())
        m_list->scrollTo(index);
    updateSelection();
}

void ActionIconDialog::updateSelection()
{
    const IconLibrary::Icon *icon = m_model->iconAt(m_list->currentIndex());
    m_ok->setEnabled(icon);
    m_title->setText(icon ? icon->title : tr("No icon matches."));
    if (icon)
        m_iconId = icon->id;
}
