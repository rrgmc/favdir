#pragma once

#include <QListView>
#include <QUuid>

class SectionModel;

// The list for one priority section. It grows to fit its rows (the board scrolls, not the
// list), runs actions on chip clicks and number keys, and hands focus to its neighbours when
// the selection moves past either end. Ctrl+click and Shift+click select several folders; the
// board keeps one selection across its sections.
class SectionView : public QListView
{
    Q_OBJECT

public:
    explicit SectionView(SectionModel *model, QWidget *parent = nullptr);

    SectionModel *sectionModel() const { return m_model; }

    QUuid currentId() const;
    bool selectId(const QUuid &id);
    void selectRow(int row);  // clamped; also gives focus
    void clearCurrent();
    // The selected folders, in list order.
    QList<QUuid> selectedIds() const;
    // Selects those of `ids` that are in this section, and nothing else. `current` becomes the
    // current row when it is here; otherwise there is none.
    void selectIds(const QList<QUuid> &ids, const QUuid &current);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void runAction(const QUuid &folderId, int actionIndex);
    // Enter or a number key: run the action on every selected folder.
    void runActionOnSelection(int actionIndex);
    // A middle click or Ctrl+click (Cmd+click on macOS) on an action button: run the action,
    // then hide the window.
    void runActionAndHide(const QUuid &folderId, int actionIndex);
    void leaveTop();
    void leaveBottom();
    void typed(const QString &text);
    void currentFolderChanged(const QUuid &id);
    void folderContextMenu(const QUuid &id, const QPoint &globalPos);
    // A click or key without Ctrl or Shift started a new selection here: the other sections
    // drop theirs.
    void selectionReplaced();
    void selectAllRequested();
    // After a drop moved or added folders here, once the store settled.
    void foldersArrived(const QList<QUuid> &ids);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void keyboardSearch(const QString &search) override;
    QItemSelectionModel::SelectionFlags selectionCommand(const QModelIndex &index,
                                                         const QEvent *event = nullptr) const override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    // Shows the action's name as the tooltip of its button; elsewhere the folder's path shows.
    bool viewportEvent(QEvent *event) override;
    void currentChanged(const QModelIndex &current, const QModelIndex &previous) override;

private:
    int chipAt(const QPoint &pos, QModelIndex *index = nullptr) const;
    // Passes a press or release on a chip to the list without its modifiers, so that a chip
    // click always selects only its folder.
    void plainChipEvent(QMouseEvent *event);

    SectionModel *m_model;
    int m_hoverChip = -1;
    QPersistentModelIndex m_hoverIndex;
};
