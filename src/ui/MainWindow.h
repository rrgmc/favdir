#pragma once

#include "HiddenPlace.h"
#include "model/Folder.h"

#include <QMainWindow>
#include <QUuid>

class FolderStore;
class PriorityBoard;
class QLineEdit;
class QMenu;
class QTabWidget;
class TrayIcon;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(FolderStore *store, QWidget *parent = nullptr);
    ~MainWindow() override;

    void showAndFocus();
    void toggleVisible();
    // A left click on the tray icon: hides the window while it shows on this desktop.
    void toggleFromTray();
    void setHotkeyError(const QString &error);
    void showMessage(const QString &text, bool error = false);
    // `favdir --select <path>`: shows the window with that folder selected, on its tab and with
    // the filter cleared when it hides it. A folder not in the list is offered to be added.
    // While a dialog is open, that dialog comes forward and the path is ignored.
    void revealPath(const QString &path);

signals:
    // Help > Check for updates; main.cpp connects it to the UpdateNotifier.
    void checkForUpdatesRequested();

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void createActions();
    void createTray();
    PriorityBoard *currentBoard() const;
    PriorityBoard *board(bool active) const;
    const Folder *currentFolder() const;
    // The folders the folder commands act on: the selected ones on the current tab, in list
    // order, else the current folder.
    QList<Folder> selectedFolders() const;
    void updateTabTitles();
    // Enables the folder commands only when a folder is selected (Edit and Move up/down only
    // when one is), and names the active/inactive toggle after the current tab.
    void updateFolderActions();
    void showAbout();
    void hideWindow();
    // Restores the geometry saved for the current monitor setup (WindowPlacement), on the first
    // show and on each show from hidden after the setup changed. Not when the window is created:
    // hidden at sign-in, it would be placed on the monitors Windows reported then, which may not
    // include its own. Returns whether it placed the window.
    bool restoreSavedGeometry();
    // Saves the geometry for the current monitor setup, unless the window is hidden and was
    // placed for another setup: Windows may have moved it while hidden.
    void saveGeometryState();

    // Returns whether the action started.
    bool runAction(const QUuid &folderId, int actionIndex);
    // Enter or a number key in a list: the action of the selected folder, or with several
    // selected, the one at that place among their common actions, on each of them.
    void runActionOnSelection(int actionIndex);
    bool runActionOnFolders(const QList<QUuid> &folderIds, const Action &action);
    void addFolder();
    void addFolderPath(const QString &path);
    // Switches to the folder's tab and selects it, clearing the filter when it hides the folder.
    void selectFolder(const Folder &folder);
    void editFolder();
    void removeFolder();
    void copyPaths(const QList<QUuid> &ids);
    void moveToPriority(Priority priority);
    void moveBy(int delta);
    void toggleActive();
    void editActions();
    // Suggests an icon for every folder that has none, for the user to review.
    void findMissingIcons();
    void editSettings();
    void showContextMenu(const QUuid &id, const QPoint &globalPos);
    // Git pull, when every folder is in a repository with a remote, and for one folder the web pages
    // of its remotes, to open or to copy their URLs.
    void addGitActions(QMenu &menu, const QList<Folder> &folders);
    void addSourcePageActions(QMenu &menu, const QString &path);
    // Pulls the folders one after another, so that two folders of one repository never lock each
    // other out. Folders added while a pull runs wait for their turn.
    void pullFolders(const QList<Folder> &folders);
    void pullNextFolder();
    void pullFinished(const QString &name, bool succeeded, const QString &message);

    FolderStore *m_store;
    QLineEdit *m_filter;
    QTabWidget *m_tabs;
    PriorityBoard *m_boards[2];  // [0] active, [1] inactive
    TrayIcon *m_tray = nullptr;
    QString m_hotkeyError;
    bool m_geometryRestored = false;
    QString m_geometrySetup;  // the monitor setup the geometry was last restored or saved for
    HiddenPlace m_hiddenPlace;  // where the window was when hidden to the tray
    int m_trayAttempts = 0;
    QList<QAction *> m_folderActions;  // need a selected folder
    QList<QAction *> m_singleFolderActions;  // need exactly one
    QAction *m_toggleAction = nullptr;
    QList<Folder> m_pulls;  // the folders of the running Git pull; empty when none runs
    qsizetype m_pullsDone = 0;
    QStringList m_failedPulls;  // folder names
    QString m_firstPullError;
};
