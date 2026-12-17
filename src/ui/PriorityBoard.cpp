#include "PriorityBoard.h"

#include "SectionView.h"
#include "model/FolderStore.h"
#include "model/SectionModel.h"

#include <QCursor>
#include <QDragMoveEvent>
#include <QLabel>
#include <QPointer>
#include <QScrollBar>
#include <QTimer>
#include <QApplication>
#include <QVBoxLayout>

#include <utility>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int DragScrollMargin = 48;  // pixels from the edge where a drag starts scrolling
constexpr int DragScrollInterval = 20;

#ifdef Q_OS_WIN
// Windows runs a drag in its own message loop, which never turns wheel messages into Qt wheel
// events. A low-level mouse hook still sees them; it is installed only while a drag is over a
// board.
QPointer<PriorityBoard> wheelBoard;
HHOOK wheelHook = nullptr;

LRESULT CALLBACK dragWheelProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && wheelBoard) {
        const auto *info = reinterpret_cast<const MSLLHOOKSTRUCT *>(lParam);
        const int delta = static_cast<short>(HIWORD(info->mouseData));
        QMetaObject::invokeMethod(
            wheelBoard.data(), [board = wheelBoard, delta] {
                if (board)
                    board->scrollByWheel(delta);
            },
            Qt::QueuedConnection);
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
#endif
}

PriorityBoard::PriorityBoard(FolderStore *store, bool active, QWidget *parent)
    : QScrollArea(parent)
    , m_store(store)
    , m_active(active)
    , m_dragScrollTimer(new QTimer(this))
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_dragScrollTimer->setInterval(DragScrollInterval);
    connect(m_dragScrollTimer, &QTimer::timeout, this, &PriorityBoard::dragAutoScroll);

    auto *content = new QWidget;
    // Headers and gaps take drags too, so the edge scrolling works over them.
    content->setAcceptDrops(true);
    content->installEventFilter(this);
    auto *layout = new QVBoxLayout(content);
    layout->setContentsMargins(8, 4, 8, 8);
    layout->setSpacing(4);

    for (Priority p : AllPriorities) {
        auto *model = new SectionModel(store, active, p, this);
        auto *header = new QLabel(content);
        QFont font = header->font();
        font.setBold(true);
        header->setFont(font);
        header->setContentsMargins(2, 8, 0, 0);

        auto *view = new SectionView(model, content);
        header->setBuddy(view);
        view->viewport()->installEventFilter(this);

        layout->addWidget(header);
        layout->addWidget(view);

        const int index = static_cast<int>(m_views.size());
        m_models.append(model);
        m_views.append(view);
        m_headers.append(header);

        connect(view, &SectionView::currentFolderChanged, this,
                [this, view](const QUuid &id) { setCurrent(view, id); });
        connect(view, &SectionView::runAction, this, &PriorityBoard::runAction);
        connect(view, &SectionView::runActionAndHide, this, &PriorityBoard::runActionAndHide);
        connect(view, &SectionView::runActionOnSelection, this,
                &PriorityBoard::runActionOnSelection);
        connect(view, &SectionView::selectionReplaced, this, [this, view] {
            for (SectionView *other : std::as_const(m_views)) {
                if (other != view)
                    other->clearCurrent();
            }
        });
        connect(view, &SectionView::selectAllRequested, this, &PriorityBoard::selectAll);
        connect(view, &SectionView::foldersArrived, this,
                [this](const QList<QUuid> &ids) { selectIds(ids, ids.value(0), true); });
        connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
                &PriorityBoard::selectionChanged);
        connect(view, &SectionView::typed, this, &PriorityBoard::typed);
        connect(view, &SectionView::folderContextMenu, this, &PriorityBoard::folderContextMenu);
        connect(view, &SectionView::leaveTop, this, [this, index] { focusNeighbour(index, -1); });
        connect(view, &SectionView::leaveBottom, this, [this, index] { focusNeighbour(index, 1); });
        // Every section resets on a store change; the first one to go still has the whole
        // selection to save.
        connect(model, &QAbstractItemModel::modelAboutToBeReset, this,
                &PriorityBoard::saveSelection);
        connect(model, &QAbstractItemModel::modelReset, this, &PriorityBoard::updateHeaders);
    }
    layout->addStretch(1);
    setWidget(content);
    updateHeaders();
}

bool PriorityBoard::eventFilter(QObject *watched, QEvent *event)
{
    const bool isContent = watched == widget();
    switch (event->type()) {
    case QEvent::DragEnter:
        startDragScroll();
        if (isContent) {
            static_cast<QDragEnterEvent *>(event)->acceptProposedAction();
            return true;
        }
        break;
    case QEvent::DragMove:
        startDragScroll();
        if (isContent) {
            // Nothing to drop on between the sections.
            event->ignore();
            return true;
        }
        break;
    case QEvent::DragLeave:
        // Also sent when a cancelled drag ends. Moving on to another section or a header
        // starts the scrolling again with its next enter or move.
        stopDragScroll();
        break;
    case QEvent::Drop:
        stopDragScroll();
        if (isContent) {
            event->ignore();
            return true;
        }
        break;
    default:
        break;
    }
    return QScrollArea::eventFilter(watched, event);
}

void PriorityBoard::startDragScroll()
{
    if (m_dragScrollTimer->isActive())
        return;
    m_dragScrollTimer->start();
#ifdef Q_OS_WIN
    wheelBoard = this;
    if (!wheelHook)
        wheelHook = SetWindowsHookExW(WH_MOUSE_LL, dragWheelProc, GetModuleHandleW(nullptr), 0);
#endif
}

void PriorityBoard::stopDragScroll()
{
    m_dragScrollTimer->stop();
#ifdef Q_OS_WIN
    if (wheelBoard == this) {
        wheelBoard = nullptr;
        if (wheelHook)
            UnhookWindowsHookEx(wheelHook);
        wheelHook = nullptr;
    }
#endif
}

void PriorityBoard::scrollByWheel(int delta)
{
    // Only while the cursor is over this board, as a normal wheel event would be.
    if (!viewport()->rect().contains(viewport()->mapFromGlobal(QCursor::pos())))
        return;
    QScrollBar *bar = verticalScrollBar();
    bar->setValue(bar->value() - delta * QApplication::wheelScrollLines() * bar->singleStep() / 120);
}

void PriorityBoard::dragAutoScroll()
{
    const QPoint pos = viewport()->mapFromGlobal(QCursor::pos());
    const int height = viewport()->height();
    int delta = 0;
    if (pos.y() < DragScrollMargin)
        delta = -(DragScrollMargin - qMax(pos.y(), 0));
    else if (pos.y() > height - DragScrollMargin)
        delta = qMin(pos.y(), height) - (height - DragScrollMargin);
    if (delta == 0)
        return;
    // Faster the closer the cursor is to the edge: up to half the margin per tick.
    QScrollBar *bar = verticalScrollBar();
    bar->setValue(bar->value() + delta / 2 + (delta > 0 ? 1 : -1));
}

PriorityBoard::~PriorityBoard()
{
    stopDragScroll();
}

void PriorityBoard::setFilter(const QString &filter)
{
    for (SectionModel *model : std::as_const(m_models))
        model->setFilter(filter);
}

QList<QUuid> PriorityBoard::selectedIds() const
{
    QList<QUuid> ids;
    for (SectionView *view : m_views)
        ids.append(view->selectedIds());
    return ids;
}

bool PriorityBoard::selectId(const QUuid &id, bool focus)
{
    return selectIds({id}, id, focus);
}

bool PriorityBoard::selectIds(const QList<QUuid> &ids, const QUuid &current, bool focus)
{
    const auto viewOf = [this](const QUuid &id) -> SectionView * {
        for (SectionView *view : std::as_const(m_views)) {
            if (view->sectionModel()->rowOf(id) >= 0)
                return view;
        }
        return nullptr;
    };
    QUuid cur = current;
    SectionView *currentView = cur.isNull() ? nullptr : viewOf(cur);
    for (qsizetype i = 0; !currentView && i < ids.size(); ++i) {
        cur = ids.at(i);
        currentView = viewOf(cur);
    }
    if (!currentView)
        return false;
    // A selection made while a store change settles is the one to keep.
    if (m_restorePending)
        m_savedSelection = ids;
    for (SectionView *view : std::as_const(m_views))
        view->selectIds(ids, cur);
    m_currentId = cur;
    if (focus)
        currentView->setFocus(Qt::OtherFocusReason);
    ensureCurrentVisible();
    emit currentChanged();
    return true;
}

void PriorityBoard::selectAll()
{
    QList<QUuid> ids;
    for (SectionModel *model : std::as_const(m_models)) {
        for (int row = 0; row < model->rowCount(); ++row)
            ids.append(model->idAt(row));
    }
    selectIds(ids, m_currentId, true);
}

void PriorityBoard::focusFirst()
{
    for (SectionView *view : std::as_const(m_views)) {
        if (view->model()->rowCount() > 0) {
            view->selectRow(0);
            ensureCurrentVisible();
            return;
        }
    }
    m_views.first()->setFocus(Qt::OtherFocusReason);
}

QUuid PriorityBoard::neighbourOf(const QList<QUuid> &ids) const
{
    for (SectionModel *model : m_models) {
        int first = -1;
        for (const QUuid &id : ids) {
            const int row = model->rowOf(id);
            if (row >= 0 && (first < 0 || row < first))
                first = row;
        }
        if (first < 0)
            continue;
        for (int row = first + 1; row < model->rowCount(); ++row) {
            if (!ids.contains(model->idAt(row)))
                return model->idAt(row);
        }
        for (int row = first - 1; row >= 0; --row) {
            if (!ids.contains(model->idAt(row)))
                return model->idAt(row);
        }
        return {};
    }
    return {};
}

Priority PriorityBoard::currentPriority() const
{
    const Folder *f = m_store->folder(m_currentId);
    return f && f->active == m_active ? f->priority : Priority::High;
}

int PriorityBoard::folderCount() const
{
    int count = 0;
    for (const Folder &f : m_store->folders()) {
        if (f.active == m_active)
            ++count;
    }
    return count;
}

int PriorityBoard::visibleCount() const
{
    int count = 0;
    for (SectionModel *model : m_models)
        count += model->rowCount();
    return count;
}

void PriorityBoard::setCurrent(SectionView *view, const QUuid &id)
{
    // Ctrl+click and Shift+click keep the other sections' selection; a plain click clears it
    // through SectionView::selectionReplaced.
    Q_UNUSED(view);
    m_currentId = id;
    ensureCurrentVisible();
    emit currentChanged();
}

void PriorityBoard::saveSelection()
{
    if (m_restorePending)
        return;
    m_restorePending = true;
    m_savedSelection = selectedIds();
    QTimer::singleShot(0, this, &PriorityBoard::restoreSelection);
}

void PriorityBoard::restoreSelection()
{
    m_restorePending = false;
    bool hadFocus = false;
    for (SectionView *view : std::as_const(m_views))
        hadFocus = hadFocus || view->hasFocus();
    QList<QUuid> ids = std::exchange(m_savedSelection, {});
    if (ids.isEmpty() && !m_currentId.isNull())
        ids = {m_currentId};
    // The current folder stays current unless the filter now hides it.
    selectIds(ids, m_currentId, hadFocus);
    m_keepScroll = false;
}

void PriorityBoard::keepScrollOnNextChange()
{
    m_keepScroll = true;
}

void PriorityBoard::updateHeaders()
{
    for (int i = 0; i < m_headers.size(); ++i) {
        const int rows = m_models.at(i)->rowCount();
        m_headers.at(i)->setText(QStringLiteral("%1  ·  %2")
                                     .arg(priorityLabel(m_models.at(i)->priority()))
                                     .arg(rows));
    }
    emit countsChanged();
}

void PriorityBoard::focusNeighbour(int viewIndex, int step)
{
    for (int i = viewIndex + step; i >= 0 && i < m_views.size(); i += step) {
        SectionView *view = m_views.at(i);
        const int rows = view->model()->rowCount();
        if (rows == 0)
            continue;
        view->selectRow(step > 0 ? 0 : rows - 1);
        ensureCurrentVisible();
        return;
    }
    // Nothing further: stay put, but scroll to the end so the edge is visible.
    QScrollBar *bar = verticalScrollBar();
    bar->setValue(step > 0 ? bar->maximum() : bar->minimum());
}

void PriorityBoard::ensureCurrentVisible()
{
    if (m_keepScroll)
        return;
    for (SectionView *view : std::as_const(m_views)) {
        const int row = view->sectionModel()->rowOf(m_currentId);
        if (row < 0)
            continue;
        const QModelIndex index = view->model()->index(row, 0);
        const QRect rect = view->visualRect(index);
        const QPoint center = view->viewport()->mapTo(widget(), rect.center());
        ensureVisible(center.x(), center.y(), 0, rect.height() / 2 + 8);
        return;
    }
}
