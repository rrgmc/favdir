#pragma once

#include "model/Folder.h"

#include <QList>
#include <QScrollArea>
#include <QUuid>

class FolderStore;
class QLabel;
class QTimer;
class SectionModel;
class SectionView;

// One tab (Active or Inactive): the High, Medium and Low sections stacked in a scroll area,
// with one selection, of one or more folders, shared between them. The selection survives
// store changes: folders that move between sections stay selected.
class PriorityBoard : public QScrollArea
{
    Q_OBJECT

public:
    PriorityBoard(FolderStore *store, bool active, QWidget *parent = nullptr);
    ~PriorityBoard() override;

    bool isActiveBoard() const { return m_active; }
    void setFilter(const QString &filter);

    QUuid currentId() const { return m_currentId; }
    // The selected folders that the filter shows, section by section in list order.
    QList<QUuid> selectedIds() const;
    // Selects the folder, and only it, if it is on this board. Gives focus when `focus` is set.
    bool selectId(const QUuid &id, bool focus = false);
    // Selects those of `ids` that are on this board, and only them; `current` (else the first
    // of them shown) becomes the current folder. Returns false, changing nothing, when none
    // shows.
    bool selectIds(const QList<QUuid> &ids, const QUuid &current = {}, bool focus = false);
    // Selects every folder the filter shows.
    void selectAll();
    // Focuses the first visible folder, or the first section if there is none.
    void focusFirst();
    // The folder to select after `ids` leave: in the section of the first of them, the next
    // folder not among them, else the previous one.
    QUuid neighbourOf(const QList<QUuid> &ids) const;
    // The section that new folders go to: the current folder's, else High.
    Priority currentPriority() const;
    int folderCount() const;
    int visibleCount() const;
    // Scrolls as a mouse wheel turned by `delta` (120 per notch) would.
    void scrollByWheel(int delta);
    // Leaves the scroll position alone when the selection comes back after the store change
    // that is about to happen (Move to), instead of scrolling to the current folder.
    void keepScrollOnNextChange();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void runAction(const QUuid &folderId, int actionIndex);
    void runActionAndHide(const QUuid &folderId, int actionIndex);
    void runActionOnSelection(int actionIndex);
    void typed(const QString &text);
    void folderContextMenu(const QUuid &id, const QPoint &globalPos);
    void countsChanged();
    void currentChanged();
    void selectionChanged();

private:
    void setCurrent(SectionView *view, const QUuid &id);
    void saveSelection();
    void restoreSelection();
    void updateHeaders();
    void focusNeighbour(int viewIndex, int step);
    void ensureCurrentVisible();
    void startDragScroll();
    void stopDragScroll();
    void dragAutoScroll();

    FolderStore *m_store;
    bool m_active;
    QList<SectionModel *> m_models;
    QList<SectionView *> m_views;
    QList<QLabel *> m_headers;
    QUuid m_currentId;
    // Between the first model reset of a store change and restoreSelection, which selects these
    // again once every section has settled.
    bool m_restorePending = false;
    QList<QUuid> m_savedSelection;
    // Set by keepScrollOnNextChange until restoreSelection; ensureCurrentVisible does nothing.
    bool m_keepScroll = false;
    // Scrolls the board while a drag hovers near its top or bottom edge; the sections grow to
    // fit their rows, so their own drag auto-scroll has nothing to scroll.
    QTimer *m_dragScrollTimer;
};
