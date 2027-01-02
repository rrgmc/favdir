#include "MainWindow.h"

#include "ActionIcon.h"
#include "ActionsDialog.h"
#include "FolderDialog.h"
#include "Icons.h"
#include "LoginItem.h"
#include "MissingIconsDialog.h"
#include "model/TestMode.h"
#include "PriorityBoard.h"
#include "SettingsDialog.h"
#include "TrayIcon.h"
#include "WindowPlacement.h"
#include "actions/ActionRunner.h"
#include "actions/GitPull.h"
#include "actions/GitRemote.h"
#include "model/FolderStore.h"
#include "model/IconFinder.h"
#include "model/IconLibrary.h"

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QPointer>
#include <QProgressDialog>
#include <QScreen>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <utility>

#ifdef Q_OS_MACOS
#include "MacApp.h"
#endif
#ifdef Q_OS_WIN
#include "WinDesktop.h"

#include <windows.h>
// windows.h maps this to DocumentPropertiesW, which clashes with QIcon::ThemeIcon.
#undef DocumentProperties
#endif

namespace {
constexpr int MessageTimeoutMs = 5000;
constexpr int ErrorTimeoutMs = 15000;
constexpr int TrayAttempts = 30;
// Running an action on more folders than this asks first.
constexpr qsizetype ManyFolders = 10;
constexpr int TrayRetryMs = 2000;

QKeySequence nextTabKey()
{
#ifdef Q_OS_MACOS
    // Qt's Ctrl is Command on macOS, and Command+Tab belongs to the system.
    return QKeySequence(Qt::META | Qt::Key_Tab);
#else
    return QKeySequence(Qt::CTRL | Qt::Key_Tab);
#endif
}
} // namespace

MainWindow::MainWindow(FolderStore *store, QWidget *parent)
    : QMainWindow(parent)
    , m_store(store)
    , m_filter(new QLineEdit(this))
    , m_tabs(new QTabWidget(this))
{
    setWindowTitle(TestMode::appTitle());
    setWindowIcon(Icons::appIcon());
    resize(720, 760);

    m_filter->setPlaceholderText(
        tr("Filter by name or path (%1)")
            .arg(QKeySequence(Qt::CTRL | Qt::Key_F).toString(QKeySequence::NativeText)));
    m_filter->setClearButtonEnabled(true);
    m_filter->installEventFilter(this);

    m_boards[0] = new PriorityBoard(store, true, this);
    m_boards[1] = new PriorityBoard(store, false, this);
    m_tabs->addTab(m_boards[0], QString());
    m_tabs->addTab(m_boards[1], QString());
#ifdef Q_OS_MACOS
    // The framed pane gives macOS's centred tabs over a panel, as in its own settings windows.
    m_tabs->setDocumentMode(false);
#else
    m_tabs->setDocumentMode(true);
#endif

    for (PriorityBoard *b : m_boards) {
        connect(b, &PriorityBoard::runAction, this, &MainWindow::runAction);
        connect(b, &PriorityBoard::runActionOnSelection, this, &MainWindow::runActionOnSelection);
        connect(b, &PriorityBoard::runActionAndHide, this, [this](const QUuid &id, int index) {
            // On failure the window stays, so the error in the status bar can be read.
            if (runAction(id, index))
                hideWindow();
        });
        connect(b, &PriorityBoard::folderContextMenu, this, &MainWindow::showContextMenu);
        connect(b, &PriorityBoard::countsChanged, this, &MainWindow::updateTabTitles);
        connect(b, &PriorityBoard::currentChanged, this, &MainWindow::updateFolderActions);
        connect(b, &PriorityBoard::selectionChanged, this, &MainWindow::updateFolderActions);
        connect(b, &PriorityBoard::typed, this, [this](const QString &text) {
            m_filter->setFocus(Qt::ShortcutFocusReason);
            m_filter->setText(m_filter->text() + text);
        });
    }
    connect(m_filter, &QLineEdit::textChanged, this, [this](const QString &text) {
        for (PriorityBoard *b : m_boards)
            b->setFilter(text);
    });
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] {
        if (!m_filter->hasFocus())
            currentBoard()->focusFirst();
        updateFolderActions();
    });
    connect(m_store, &FolderStore::changed, this, &MainWindow::updateFolderActions);
    connect(m_store, &FolderStore::saveFailed, this, [this](const QString &error) {
        showMessage(tr("Could not save %1: %2")
                        .arg(QDir::toNativeSeparators(m_store->filePath()), error),
                    true);
    });

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
#ifdef Q_OS_MACOS
    // The filter sits in the toolbar, as search fields do in Mac windows.
    layout->setContentsMargins(12, 10, 12, 12);
#else
    layout->setContentsMargins(8, 8, 8, 0);
    layout->addWidget(m_filter);
#endif
    layout->setSpacing(6);
    layout->addWidget(m_tabs, 1);
    setCentralWidget(central);

    createActions();
    createTray();
    updateTabTitles();
    updateFolderActions();
    setAcceptDrops(false);
}

MainWindow::~MainWindow()
{
    saveGeometryState();
}

void MainWindow::createActions()
{
    QMenu *file = menuBar()->addMenu(tr("&File"));
    QAction *add = file->addAction(tr("&Add folder…"), this, &MainWindow::addFolder);
    add->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_N));
    QAction *find = file->addAction(tr("&Filter"), this, [this] {
        m_filter->setFocus(Qt::ShortcutFocusReason);
        m_filter->selectAll();
    });
    find->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_F));
    file->addSeparator();
    QAction *hide = file->addAction(tr("&Hide window"), this, &MainWindow::hideWindow);
    hide->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    QAction *quit = file->addAction(tr("&Quit"), qApp, &QApplication::quit);
    quit->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    quit->setMenuRole(QAction::QuitRole);

    QMenu *folder = menuBar()->addMenu(tr("F&older"));
    QAction *edit = folder->addAction(tr("&Edit…"), this, &MainWindow::editFolder);
    edit->setShortcut(QKeySequence(Qt::Key_F2));
    QAction *remove = folder->addAction(tr("&Remove…"), this, &MainWindow::removeFolder);
    remove->setShortcuts({QKeySequence(QKeySequence::Delete), QKeySequence(Qt::CTRL | Qt::Key_Backspace)});
    // The filter field keeps its own Copy: a focused line edit claims the shortcut first.
    QAction *copy = folder->addAction(tr("&Copy path"), this, [this] {
        QList<QUuid> ids;
        for (const Folder &f : selectedFolders())
            ids.append(f.id);
        copyPaths(ids);
    });
    copy->setShortcut(QKeySequence(QKeySequence::Copy));
    folder->addSeparator();
    const QList<std::pair<Priority, Qt::Key>> priorities = {
        {Priority::High, Qt::Key_1}, {Priority::Medium, Qt::Key_2}, {Priority::Low, Qt::Key_3}};
    for (const auto &[priority, key] : priorities) {
        QAction *move = folder->addAction(tr("Move to %1").arg(priorityLabel(priority)), this,
                                          [this, p = priority] { moveToPriority(p); });
        move->setShortcut(QKeySequence(Qt::CTRL | key));
        m_folderActions.append(move);
    }
    QAction *up = folder->addAction(tr("Move &up"), this, [this] { moveBy(-1); });
    up->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Up));
    QAction *down = folder->addAction(tr("Move &down"), this, [this] { moveBy(1); });
    down->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Down));
    m_toggleAction = folder->addAction(QString(), this, &MainWindow::toggleActive);
    m_toggleAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    m_folderActions << remove << copy << m_toggleAction;
    m_singleFolderActions << edit << up << down;

    QMenu *tools = menuBar()->addMenu(tr("&Tools"));
    QAction *library = tools->addAction(tr("&Action library…"), this, &MainWindow::editActions);
    tools->addAction(tr("Find &missing icons…"), this, &MainWindow::findMissingIcons);
    QAction *settings = tools->addAction(tr("&Settings…"), this, &MainWindow::editSettings);
    settings->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    settings->setMenuRole(QAction::PreferencesRole);

    QMenu *help = menuBar()->addMenu(tr("&Help"));
    QAction *checkUpdates = help->addAction(tr("Check for &updates…"), this,
                                            &MainWindow::checkForUpdatesRequested);
    // macOS puts it in the application menu, under About.
    checkUpdates->setMenuRole(QAction::ApplicationSpecificRole);
    QAction *about = help->addAction(tr("&About favdir"), this, &MainWindow::showAbout);
    about->setMenuRole(QAction::AboutRole);
    QAction *aboutQt = help->addAction(tr("About &Qt"), qApp, &QApplication::aboutQt);
    aboutQt->setMenuRole(QAction::AboutQtRole);

    add->setIcon(Icons::toolIcon(QIcon::ThemeIcon::FolderNew));
    edit->setIcon(Icons::toolIcon(QIcon::ThemeIcon::DocumentProperties));
    remove->setIcon(Icons::toolIcon(QIcon::ThemeIcon::ListRemove));
    copy->setIcon(Icons::toolIcon(QIcon::ThemeIcon::EditCopy));
    m_toggleAction->setIcon(Icons::toolIcon(QIcon::ThemeIcon::SyncSynchronizing));
    library->setIcon(Icons::toolIcon(QIcon::ThemeIcon::FormatJustifyLeft));
    settings->setIcon(Icons::toolIcon(QIcon::ThemeIcon::DocumentPageSetup));

    // The toolbar repeats the most used commands. Its labels are shorter than the menu items.
    QToolBar *toolbar = addToolBar(tr("Toolbar"));
    toolbar->setObjectName(QStringLiteral("toolbar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbar->setIconSize(QSize(16, 16));
    toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
    const auto addButton = [toolbar](QAction *action, const QString &label) {
        // Icon-only buttons take their tooltip from the icon text.
        if (!label.isEmpty())
            action->setIconText(label);
        toolbar->addAction(action);
        if (QWidget *button = toolbar->widgetForAction(action))
            button->setFocusPolicy(Qt::NoFocus);
    };
    addButton(add, tr("Add folder"));
    addButton(edit, tr("Edit"));
    addButton(remove, tr("Remove"));
    addButton(copy, tr("Copy path"));
    addButton(m_toggleAction, QString());
    toolbar->addSeparator();
    addButton(library, tr("Action library"));
    addButton(settings, tr("Settings"));

    // Tooltips name the command and its shortcut.
    for (QAction *action : toolbar->actions()) {
        if (action->isSeparator())
            continue;
        const auto updateTip = [action] {
            const QString keys = action->shortcut().toString(QKeySequence::NativeText);
            const QString tip = keys.isEmpty() ? action->iconText()
                                               : QStringLiteral("%1 (%2)").arg(action->iconText(), keys);
            if (action->toolTip() != tip)
                action->setToolTip(tip);
        };
        connect(action, &QAction::changed, this, updateTip);
        updateTip();
    }

#ifdef Q_OS_MACOS
    setUnifiedTitleAndToolBarOnMac(true);
    toolbar->setIconSize(QSize(18, 18));
    auto *spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);
    // Narrow enough to fit a narrow window: the toolbar hides what does not fit.
    m_filter->setMinimumWidth(120);
    m_filter->setMaximumWidth(280);
    toolbar->addWidget(m_filter);
    // Keeps the field's focus ring off the window edge.
    auto *edge = new QWidget(toolbar);
    edge->setFixedWidth(6);
    toolbar->addWidget(edge);
#endif

    // Not in a menu: tab switching.
    auto *nextTab = new QAction(this);
    nextTab->setShortcuts({nextTabKey(), QKeySequence(nextTabKey()[0].toCombined() | Qt::SHIFT)});
    connect(nextTab, &QAction::triggered, this, [this] {
        m_tabs->setCurrentIndex(1 - m_tabs->currentIndex());
    });
    addAction(nextTab);
}

void MainWindow::createTray()
{
    if (!TrayIcon::isAvailable()) {
        // At sign-in favdir can start before the taskbar; try again for a minute.
        if (++m_trayAttempts < TrayAttempts)
            QTimer::singleShot(TrayRetryMs, this, &MainWindow::createTray);
        return;
    }
    auto *menu = new QMenu(this);
    menu->addAction(tr("Show favdir"), this, &MainWindow::showAndFocus);
    menu->addAction(tr("Settings…"), this, [this] {
        showAndFocus();
        editSettings();
    });
    menu->addSeparator();
    menu->addAction(tr("Quit"), qApp, &QApplication::quit);
    m_tray = new TrayIcon(Icons::trayIcon(), TestMode::appTitle(), menu, this);
    connect(m_tray, &TrayIcon::triggered, this, &MainWindow::toggleFromTray);
    // Started hidden at sign-in: favdir lives only in the tray. Checked once main() has had the
    // chance to show the window.
    QTimer::singleShot(0, this, [this] {
        if (!isVisible())
            m_tray->setDockIconVisible(false);
    });
}

PriorityBoard *MainWindow::currentBoard() const
{
    return m_boards[m_tabs->currentIndex() == 1 ? 1 : 0];
}

PriorityBoard *MainWindow::board(bool active) const
{
    return m_boards[active ? 0 : 1];
}

const Folder *MainWindow::currentFolder() const
{
    // The board can still remember a folder that has since moved to the other tab.
    const Folder *f = m_store->folder(currentBoard()->currentId());
    return f && f->active == currentBoard()->isActiveBoard() ? f : nullptr;
}

void MainWindow::showAbout()
{
    const QString version = QApplication::applicationVersion();
    QMessageBox box(this);
    box.setWindowTitle(tr("About favdir"));
    box.setIconPixmap(Icons::appIcon().pixmap(64, 64));
    box.setTextFormat(Qt::RichText);
    box.setText(QStringLiteral("<h3>favdir %1</h3>").arg(version.toHtmlEscaped()));
    box.setInformativeText(
        tr("Favourite folders with one-click actions.") + QStringLiteral("<br><br>")
        + QStringLiteral("Rangel Reale &lt;<a href=\"mailto:%1\">%1</a>&gt;<br>"
                         "<a href=\"%2\">%2</a>")
              .arg(QStringLiteral("realerangel@gmail.com"),
                   QStringLiteral("https://github.com/rrgmc/favdir")));
    box.setInformativeText(box.informativeText() + QStringLiteral("<br><br>")
                           + tr("Bundled icons: Lucide, Simple Icons and Lobe Icons. The brand logos "
                                "are trademarks of their owners."));
    box.setDetailedText(IconLibrary::licenses());
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
}

QList<Folder> MainWindow::selectedFolders() const
{
    QList<Folder> folders;
    const PriorityBoard *b = currentBoard();
    for (const QUuid &id : b->selectedIds()) {
        const Folder *f = m_store->folder(id);
        if (f && f->active == b->isActiveBoard())
            folders.append(*f);
    }
    if (folders.isEmpty()) {
        if (const Folder *f = currentFolder())
            folders.append(*f);
    }
    return folders;
}

void MainWindow::updateFolderActions()
{
    const qsizetype count = selectedFolders().size();
    for (QAction *action : std::as_const(m_folderActions))
        action->setEnabled(count > 0);
    for (QAction *action : std::as_const(m_singleFolderActions))
        action->setEnabled(count == 1);

    const bool onActive = currentBoard()->isActiveBoard();
    m_toggleAction->setText(onActive ? tr("Make &inactive") : tr("Make &active"));
    m_toggleAction->setIconText(onActive ? tr("Make inactive") : tr("Make active"));
}

void MainWindow::updateTabTitles()
{
    for (int i = 0; i < 2; ++i) {
        const QString label = i == 0 ? tr("&Active") : tr("I&nactive");
        m_tabs->setTabText(i, QStringLiteral("%1 (%2)").arg(label).arg(m_boards[i]->folderCount()));
    }
}

void MainWindow::showAndFocus()
{
    // Placed for another monitor setup, the window keeps that place; on the same setup it goes
    // back where it was hidden to the tray, if Windows moved it meanwhile (HiddenPlace).
    if (restoreSavedGeometry())
        m_hiddenPlace.clear();
    else
        m_hiddenPlace.restore();
    if (m_tray)
        m_tray->setDockIconVisible(true);
    if (isMinimized())
        showNormal();
    else
        show();
#ifdef Q_OS_WIN
    // The window stays on the desktop it was hidden from, or left on; bring it, and so the
    // dialogs it owns, to the one the user is looking at.
    WinDesktop::moveToCurrentDesktop(this);
#elif defined(Q_OS_MACOS)
    // The same for Spaces, from the next activation on: AppKit moves a window that is already
    // on screen, and a hidden one shows on the active Space anyway.
    MacApp::moveToActiveSpace(this);
#endif
    raise();
    activateWindow();
    m_filter->setFocus(Qt::ShortcutFocusReason);
    m_filter->selectAll();
}

void MainWindow::toggleVisible()
{
#ifdef Q_OS_WIN
    // Qt's activation state can lag behind when another application took the foreground.
    const bool inFront = GetForegroundWindow() == reinterpret_cast<HWND>(winId());
#else
    const bool inFront = isActiveWindow();
#endif
    if (isVisible() && !isMinimized() && inFront)
        hideWindow();
    else
        showAndFocus();
}

void MainWindow::toggleFromTray()
{
    // Clicking the tray icon makes the taskbar the foreground window, so a window that shows
    // is hidden even when it is not in front.
#ifdef Q_OS_WIN
    const bool shown = isVisible() && !isMinimized() && WinDesktop::isOnCurrentDesktop(this);
#else
    const bool shown = isVisible() && !isMinimized();
#endif
    if (shown)
        hideWindow();
    else
        showAndFocus();
}

void MainWindow::hideWindow()
{
    saveGeometryState();
    if (m_tray) {
        m_hiddenPlace.hide(this);
        m_tray->setDockIconVisible(false);
    } else
        showMinimized();
}

namespace {
const QString LastSetupKey = QStringLiteral("window/lastSetup");
const QString GeometryField = QStringLiteral("geometry");
const QString MaximizedField = QStringLiteral("maximized");

QString placementKey(const QString &setup)
{
    return QStringLiteral("window/placements/") + setup;
}

QString currentSetup()
{
    QList<QRect> screens;
    for (const QScreen *s : QGuiApplication::screens())
        screens.append(s->geometry());
    return WindowPlacement::setupKey(screens);
}
} // namespace

bool MainWindow::restoreSavedGeometry()
{
    const QString setup = currentSetup();
    if (m_geometryRestored && (isVisible() || setup == m_geometrySetup))
        return false;
    const bool first = !m_geometryRestored;
    m_geometryRestored = true;
    m_geometrySetup = setup;

    QSettings settings;
    QVariantMap entry = settings.value(placementKey(setup)).toMap();
    // A setup never seen before starts from the last one, kept on these screens.
    if (entry.isEmpty())
        entry = settings.value(placementKey(settings.value(LastSetupKey).toString())).toMap();
    if (entry.isEmpty()) {
        // Saved by favdir 1.14 and earlier.
        return first
               && restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    }
    const QRect saved = entry.value(GeometryField).toRect();
    if (!saved.isValid())
        return false;

    QList<QRect> available;
    if (QScreen *primary = QGuiApplication::primaryScreen())
        available.append(primary->availableGeometry());
    for (const QScreen *s : QGuiApplication::screens()) {
        if (s != QGuiApplication::primaryScreen())
            available.append(s->availableGeometry());
    }
    // A window not created yet has no frame; Qt's restoreGeometry() allows a title bar too.
    const QWindow *handle = windowHandle();
    const QMargins frame = handle && handle->frameMargins() != QMargins()
                               ? handle->frameMargins()
                               : QMargins(0, style()->pixelMetric(QStyle::PM_TitleBarHeight), 0, 0);

    // A maximized window keeps its normal geometry aside; set that one, then maximize.
    setWindowState(windowState() & ~Qt::WindowMaximized);
    setGeometry(WindowPlacement::placed(saved, available, frame));
    if (entry.value(MaximizedField).toBool())
        setWindowState(windowState() | Qt::WindowMaximized);
    return true;
}

void MainWindow::saveGeometryState()
{
    // A window never shown has only the default geometry; keep the saved one.
    if (!m_geometryRestored)
        return;
    const QString setup = currentSetup();
    if (!isVisible() && setup != m_geometrySetup)
        return;
    m_geometrySetup = setup;
    QSettings settings;
    settings.setValue(placementKey(setup), QVariantMap{{GeometryField, normalGeometry()},
                                                       {MaximizedField, isMaximized()}});
    settings.setValue(LastSetupKey, setup);
}

void MainWindow::setHotkeyError(const QString &error)
{
    m_hotkeyError = error;
    if (!error.isEmpty())
        showMessage(error, true);
}

void MainWindow::showMessage(const QString &text, bool error)
{
    statusBar()->showMessage(text, error ? ErrorTimeoutMs : MessageTimeoutMs);
    if (error && m_tray && !isVisible())
        m_tray->showWarning(QStringLiteral("favdir"), text);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_tray && m_store->settings().closeToTray) {
        hideWindow();
        event->ignore();
        return;
    }
    saveGeometryState();
    event->accept();
    QApplication::quit();
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier) {
        if (!m_filter->text().isEmpty())
            m_filter->clear();
        else
            hideWindow();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_filter && event->type() == QEvent::KeyPress) {
        auto *key = static_cast<QKeyEvent *>(event);
        switch (key->key()) {
        case Qt::Key_Down:
            currentBoard()->focusFirst();
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            // Runs the first action of the first match.
            if (currentBoard()->visibleCount() > 0) {
                currentBoard()->focusFirst();
                runAction(currentBoard()->currentId(), 0);
            }
            return true;
        case Qt::Key_Escape:
            if (!m_filter->text().isEmpty())
                m_filter->clear();
            else
                hideWindow();
            return true;
        default:
            break;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

bool MainWindow::runAction(const QUuid &folderId, int actionIndex)
{
    const Folder *f = m_store->folder(folderId);
    if (!f)
        return false;
    const QList<Action> actions = m_store->actionsFor(*f);
    if (actionIndex < 0 || actionIndex >= actions.size())
        return false;
    const Action &action = actions.at(actionIndex);
    QString error;
    const auto onFailure = [window = QPointer<MainWindow>(this)](const QString &message) {
        if (window)
            window->showMessage(message, true);
    };
    if (ActionRunner::run(action, *f, &error, onFailure)) {
        showMessage(tr("%1: %2").arg(action.name, f->name));
        return true;
    }
    showMessage(error, true);
    return false;
}

void MainWindow::runActionOnSelection(int actionIndex)
{
    const QList<Folder> folders = selectedFolders();
    if (folders.size() == 1) {
        runAction(folders.first().id, actionIndex);
        return;
    }
    QList<QUuid> ids;
    for (const Folder &f : folders)
        ids.append(f.id);
    const QList<Action> actions = m_store->commonActions(ids);
    if (actionIndex >= 0 && actionIndex < actions.size())
        runActionOnFolders(ids, actions.at(actionIndex));
}

bool MainWindow::runActionOnFolders(const QList<QUuid> &folderIds, const Action &action)
{
    // Opening a window per folder is easy to set off by accident with many selected.
    if (folderIds.size() > ManyFolders) {
        const auto answer = QMessageBox::question(
            this, tr("Run action"),
            tr("Run \"%1\" on %2 folders?").arg(action.name).arg(folderIds.size()));
        if (answer != QMessageBox::Yes)
            return false;
    }
    const auto onFailure = [window = QPointer<MainWindow>(this)](const QString &message) {
        if (window)
            window->showMessage(message, true);
    };
    int started = 0;
    QString lastError;
    for (const QUuid &id : folderIds) {
        const Folder *f = m_store->folder(id);
        if (!f)
            continue;
        QString error;
        if (ActionRunner::run(action, *f, &error, onFailure))
            ++started;
        else
            lastError = error;
    }
    if (!lastError.isEmpty()) {
        showMessage(lastError, true);
        return false;
    }
    if (started == 1 && folderIds.size() == 1)
        showMessage(tr("%1: %2").arg(action.name, m_store->folder(folderIds.first())->name));
    else
        showMessage(tr("%1: %2 folders").arg(action.name).arg(started));
    return true;
}

void MainWindow::addFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(this, tr("Add folder"));
    if (!dir.isEmpty())
        addFolderPath(dir);
}

void MainWindow::addFolderPath(const QString &path)
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (const Folder *existing = m_store->folderWithPath(clean)) {
        selectFolder(*existing);
        showMessage(tr("%1 is already in the list.").arg(existing->name));
        return;
    }
    Folder f;
    f.path = clean;
    f.name = QFileInfo(clean).fileName();
    if (f.name.isEmpty())
        f.name = QDir::toNativeSeparators(clean);
    f.active = currentBoard()->isActiveBoard();
    f.priority = currentBoard()->currentPriority();
    const QUuid id = m_store->addFolder(f);
    m_filter->clear();
    currentBoard()->selectId(id, true);
}

void MainWindow::selectFolder(const Folder &folder)
{
    PriorityBoard *target = board(folder.active);
    m_tabs->setCurrentWidget(target);
    if (!target->selectId(folder.id, true)) {
        m_filter->clear();
        target->selectId(folder.id, true);
    }
}

void MainWindow::revealPath(const QString &path)
{
    // A dialog is open (perhaps the question for an earlier path): it comes forward instead, so
    // questions never stack up.
    if (QWidget *modal = QApplication::activeModalWidget()) {
        modal->raise();
        modal->activateWindow();
        return;
    }
    showAndFocus();
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (const Folder *existing = m_store->folderWithPath(clean)) {
        selectFolder(*existing);
        return;
    }
    const QString shown = QDir::toNativeSeparators(clean);
    if (!QFileInfo(clean).isDir()) {
        showMessage(tr("%1 is not a folder.").arg(shown), true);
        return;
    }
    QMessageBox box(QMessageBox::Question, tr("Add folder"),
                    tr("%1 is not in favdir. Add it?").arg(shown), QMessageBox::Cancel, this);
    QPushButton *add = box.addButton(tr("&Add"), QMessageBox::AcceptRole);
    box.setDefaultButton(add);
    box.exec();
    if (box.clickedButton() == add)
        addFolderPath(clean);
}

void MainWindow::editFolder()
{
    const QList<Folder> folders = selectedFolders();
    if (folders.size() != 1)
        return;
    FolderDialog dialog(m_store, folders.first(), this);
    if (dialog.exec() == QDialog::Accepted)
        m_store->updateFolder(dialog.folder());
}

void MainWindow::removeFolder()
{
    const QList<Folder> folders = selectedFolders();
    if (folders.isEmpty())
        return;
    QList<QUuid> ids;
    for (const Folder &f : folders)
        ids.append(f.id);
    const QString question =
        folders.size() == 1
            ? tr("Remove \"%1\" from favdir? The folder itself is not touched.")
                  .arg(folders.first().name)
            : tr("Remove %1 folders from favdir? The folders themselves are not touched.")
                  .arg(folders.size());
    if (QMessageBox::question(this, tr("Remove folder"), question) != QMessageBox::Yes)
        return;
    const QUuid next = currentBoard()->neighbourOf(ids);
    for (const QUuid &id : std::as_const(ids))
        m_store->removeFolder(id);
    currentBoard()->selectId(next, true);
}

void MainWindow::copyPaths(const QList<QUuid> &ids)
{
    QStringList paths;
    for (const QUuid &id : ids) {
        if (const Folder *f = m_store->folder(id))
            paths.append(QDir::toNativeSeparators(f->path));
    }
    if (paths.isEmpty())
        return;
    // One path per line, for pasting into a terminal or a list.
    QApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
    showMessage(paths.size() == 1 ? tr("Copied %1").arg(paths.first())
                                  : tr("Copied %1 paths").arg(paths.size()));
}

void MainWindow::moveToPriority(Priority priority)
{
    // In list order, so that they keep their order at the end of the target section.
    for (const Folder &f : selectedFolders()) {
        if (f.priority == priority)
            continue;
        // The list stays where it is; the folders stay selected in their new section.
        currentBoard()->keepScrollOnNextChange();
        m_store->moveTo(f.id, f.active, priority);
    }
}

void MainWindow::moveBy(int delta)
{
    const QList<Folder> folders = selectedFolders();
    if (folders.size() == 1)
        m_store->moveBy(folders.first().id, delta);
}

void MainWindow::toggleActive()
{
    const QList<Folder> folders = selectedFolders();
    if (folders.isEmpty())
        return;
    QList<QUuid> ids;
    for (const Folder &f : folders)
        ids.append(f.id);
    const bool nowActive = !folders.first().active;
    const QUuid next = currentBoard()->neighbourOf(ids);
    for (const QUuid &id : std::as_const(ids))
        m_store->toggleActive(id);
    // Stay on this tab; the folders are selected on the other one for when the user switches.
    board(nowActive)->selectIds(ids);
    currentBoard()->selectId(next, true);
    if (folders.size() == 1) {
        const QString name = folders.first().name;
        showMessage(nowActive ? tr("%1 moved to Active.").arg(name)
                              : tr("%1 moved to Inactive.").arg(name));
    } else {
        showMessage(nowActive ? tr("%1 folders moved to Active.").arg(folders.size())
                              : tr("%1 folders moved to Inactive.").arg(folders.size()));
    }
}

void MainWindow::editActions()
{
    ActionsDialog dialog(m_store->actions(), this);
    if (dialog.exec() == QDialog::Accepted)
        m_store->setActions(dialog.actions());
}

void MainWindow::findMissingIcons()
{
    const QList<Folder> folders = MissingIconsDialog::foldersToScan(m_store->folders());
    const QString title = tr("Find missing icons");
    if (folders.isEmpty()) {
        QMessageBox::information(this, title, tr("Every folder already has an image as its icon."));
        return;
    }

    // IconFinder bounds its work per folder, but many folders still take a while.
    QProgressDialog progress(tr("Looking for icons…"), tr("Cancel"), 0, int(folders.size()), this);
    progress.setWindowTitle(title);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(500);
    QList<MissingIconsDialog::Suggestion> suggestions;
    int unmatched = 0;
    for (qsizetype i = 0; i < folders.size(); ++i) {
        const Folder &f = folders.at(i);
        progress.setValue(int(i));
        progress.setLabelText(tr("Looking in %1…").arg(f.name));
        if (progress.wasCanceled())
            return;
        const QStringList found = IconFinder::find(f.path);
        if (found.isEmpty())
            ++unmatched;
        else
            suggestions.append({f.id, f.name, f.path, found, !f.icon.isEmpty()});
    }
    progress.setValue(int(folders.size()));

    if (suggestions.isEmpty()) {
        QMessageBox::information(
            this, title,
            folders.size() == 1
                ? tr("favdir found no image that looks like an icon in %1, the one folder that has no "
                     "image as its icon.").arg(folders.first().name)
                : tr("favdir found no image that looks like an icon in the %1 folders that have no "
                     "image as their icon.").arg(folders.size()));
        return;
    }
    MissingIconsDialog dialog(suggestions, unmatched, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    int set = 0;
    for (const auto &[id, path] : dialog.chosen()) {
        const Folder *current = m_store->folder(id);
        // Left alone if it gained an image or was removed meanwhile.
        if (!current || !MissingIconsDialog::lacksImage(*current))
            continue;
        Folder f = *current;
        f.setIconSource(path);
        m_store->updateFolder(f);
        ++set;
    }
    showMessage(set == 1 ? tr("Set the icon of 1 folder.")
                         : tr("Set the icons of %1 folders.").arg(set));
}

void MainWindow::editSettings()
{
    SettingsDialog dialog(m_store->settings(), m_hotkeyError, m_tray != nullptr, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_store->setSettings(dialog.settings());

    // A test copy leaves the installed favdir's sign-in entry alone.
    if (!LoginItem::isSupported() || TestMode::isOn() || dialog.startAtSignIn() == LoginItem::isEnabled())
        return;
    QString error;
    if (!LoginItem::setEnabled(dialog.startAtSignIn(), &error)) {
        QMessageBox::warning(this, tr("Settings"),
                             tr("favdir could not change whether it starts at sign-in: %1")
                                 .arg(error));
    } else if (LoginItem::needsApproval()) {
        const auto answer = QMessageBox::information(
            this, tr("Settings"),
            tr("macOS starts favdir at sign-in only after you allow it in System Settings > "
               "General > Login Items. Open System Settings now?"),
            QMessageBox::Open | QMessageBox::Cancel, QMessageBox::Open);
        if (answer == QMessageBox::Open)
            LoginItem::openSystemSettings();
    }
}

void MainWindow::addGitActions(QMenu &menu, const QList<Folder> &folders)
{
    if (!std::all_of(folders.cbegin(), folders.cend(),
                     [](const Folder &f) { return GitRemote::hasRemote(f.path); }))
        return;
    menu.addSeparator();
    menu.addAction(tr("Git &pull"), this, [this, folders] { pullFolders(folders); });
    if (folders.size() == 1)
        addSourcePageActions(menu, folders.first().path);
}

void MainWindow::pullFolders(const QList<Folder> &folders)
{
    const bool running = !m_pulls.isEmpty();
    for (const Folder &f : folders) {
        const bool waiting = std::any_of(m_pulls.cbegin() + m_pullsDone, m_pulls.cend(),
                                         [&f](const Folder &other) { return other.id == f.id; });
        if (!waiting)
            m_pulls.append(f);
    }
    if (!running)
        pullNextFolder();
}

void MainWindow::pullNextFolder()
{
    const Folder folder = m_pulls.at(m_pullsDone);
    // Stays until the result replaces it: a pull can take longer than a message normally shows.
    statusBar()->showMessage(m_pulls.size() == 1
                                 ? tr("Git pull: %1…").arg(folder.name)
                                 : tr("Git pull (%1 of %2): %3…")
                                       .arg(m_pullsDone + 1)
                                       .arg(m_pulls.size())
                                       .arg(folder.name));
    GitPull::start(folder.path, [window = QPointer<MainWindow>(this),
                                 name = folder.name](const GitPull::Result &result) {
        if (window)
            window->pullFinished(name, result.succeeded, result.message);
    });
}

void MainWindow::pullFinished(const QString &name, bool succeeded, const QString &message)
{
    ++m_pullsDone;
    if (!succeeded) {
        if (m_failedPulls.isEmpty())
            m_firstPullError = tr("%1: %2").arg(name, message);
        m_failedPulls.append(name);
    }
    if (m_pullsDone < m_pulls.size()) {
        pullNextFolder();
        return;
    }

    const qsizetype total = m_pulls.size();
    const QStringList failed = std::exchange(m_failedPulls, {});
    const QString firstError = std::exchange(m_firstPullError, {});
    m_pulls.clear();
    m_pullsDone = 0;
    if (total == 1)
        showMessage(succeeded ? tr("Git pull: %1: %2").arg(name, message)
                              : tr("Git pull failed: %1").arg(firstError),
                    !succeeded);
    else if (failed.isEmpty())
        showMessage(tr("Git pull: %1 folders are up to date.").arg(total));
    else if (failed.size() == 1)
        showMessage(tr("Git pull failed in 1 of %1 folders. %2").arg(total).arg(firstError), true);
    else
        showMessage(tr("Git pull failed in %1 of %2 folders (%3). %4")
                        .arg(failed.size())
                        .arg(total)
                        .arg(failed.join(QStringLiteral(", ")), firstError),
                    true);
}

void MainWindow::addSourcePageActions(QMenu &menu, const QString &path)
{
    // Read when the menu opens, so it follows the repository's remotes as they change.
    const QList<GitRemote::Remote> remotes = GitRemote::remotes(path);
    if (remotes.isEmpty())
        return;
    const auto open = [this](const QUrl &url) {
        if (!QDesktopServices::openUrl(url))
            showMessage(tr("Could not open %1.").arg(url.toDisplayString()), true);
    };
    const auto copy = [this](const QUrl &url) {
        const QString text = url.toString(QUrl::FullyEncoded);
        QApplication::clipboard()->setText(text);
        showMessage(tr("Copied %1").arg(text));
    };
    if (remotes.size() == 1) {
        const QUrl url = remotes.first().webUrl;
        const QString site = GitRemote::siteName(url);
        menu.addAction(tr("Open on %1").arg(site), this, [open, url] { open(url); });
        menu.addAction(tr("Copy %1 URL").arg(site), this, [copy, url] { copy(url); });
        return;
    }
    QMenu *openMenu = menu.addMenu(tr("Open &source page"));
    QMenu *copyMenu = menu.addMenu(tr("Copy source page &URL"));
    for (const GitRemote::Remote &r : remotes) {
        const QUrl url = r.webUrl;
        const QString label = tr("%1 on %2").arg(r.name, GitRemote::siteName(url));
        openMenu->addAction(label, this, [open, url] { open(url); });
        copyMenu->addAction(label, this, [copy, url] { copy(url); });
    }
}

void MainWindow::showContextMenu(const QUuid &id, const QPoint &globalPos)
{
    // The menu opens on a selected folder for the whole selection, else on that folder alone.
    QList<Folder> folders = selectedFolders();
    const auto onFolder = [&id](const Folder &f) { return f.id == id; };
    if (std::none_of(folders.cbegin(), folders.cend(), onFolder)) {
        const Folder *f = m_store->folder(id);
        if (!f)
            return;
        folders = {*f};
    }
    QList<QUuid> ids;
    for (const Folder &f : std::as_const(folders))
        ids.append(f.id);
    const bool several = ids.size() > 1;
    const Folder &first = folders.first();

    QMenu menu(this);
    // With several folders, the actions they all have.
    const QList<Action> actions =
        several ? m_store->commonActions(ids) : m_store->actionsFor(first);
    for (int i = 0; i < actions.size(); ++i) {
        const QString label = i < 9 ? QStringLiteral("&%1  %2").arg(i + 1).arg(actions.at(i).name)
                                    : actions.at(i).name;
        QAction *item = menu.addAction(label);
        // The menu always shows the name, also of an action whose button is only an icon.
        item->setIcon(ActionIcon::icon(actions.at(i).icon, style()->pixelMetric(QStyle::PM_SmallIconSize),
                                       devicePixelRatioF(), menu.palette()));
        item->setIconVisibleInMenu(true);
        if (several)
            connect(item, &QAction::triggered, this,
                    [this, ids, a = actions.at(i)] { runActionOnFolders(ids, a); });
        else
            connect(item, &QAction::triggered, this, [this, id = first.id, i] { runAction(id, i); });
    }
    menu.addSeparator();
    if (!m_store->actions().isEmpty()) {
        // Show or hide library actions, including the optional ones. With several folders an
        // action is checked when it shows on all of them, and the choice applies to all.
        QMenu *library = menu.addMenu(tr("&Library actions"));
        for (const Action &a : m_store->actions()) {
            const QString label = a.allFolders ? a.name : tr("%1 (optional)").arg(a.name);
            QAction *toggle = library->addAction(label);
            toggle->setCheckable(true);
            toggle->setChecked(std::all_of(folders.cbegin(), folders.cend(), [&a](const Folder &f) {
                return FolderStore::isShown(a, f);
            }));
            connect(toggle, &QAction::toggled, this, [this, ids, actionId = a.id](bool shown) {
                for (const QUuid &folderId : ids)
                    m_store->setActionShown(folderId, actionId, shown);
            });
        }
    }
    QMenu *move = menu.addMenu(tr("&Move to"));
    for (Priority p : AllPriorities) {
        QAction *a = move->addAction(priorityLabel(p), this, [this, p] { moveToPriority(p); });
        a->setEnabled(std::any_of(folders.cbegin(), folders.cend(),
                                  [p](const Folder &f) { return f.priority != p; }));
    }
    menu.addAction(first.active ? tr("Make &inactive") : tr("Make &active"), this,
                   &MainWindow::toggleActive);
    addGitActions(menu, folders);
    menu.addSeparator();
    QAction *copy = menu.addAction(several ? tr("&Copy paths") : tr("&Copy path"), this,
                                   [this, ids] { copyPaths(ids); });
    copy->setShortcut(QKeySequence(QKeySequence::Copy));
    QAction *edit = menu.addAction(tr("&Edit…"), this, &MainWindow::editFolder);
    edit->setEnabled(!several);
    menu.addAction(several ? tr("&Remove %1 folders…").arg(ids.size()) : tr("&Remove…"), this,
                   &MainWindow::removeFolder);
    menu.exec(globalPos);
}
