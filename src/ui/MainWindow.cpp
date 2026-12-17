#include "MainWindow.h"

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
#include "actions/GitRemote.h"
#include "model/FolderStore.h"
#include "model/IconFinder.h"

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
        connect(b, &PriorityBoard::runActionAndHide, this, [this](const QUuid &id, int index) {
            // On failure the window stays, so the error in the status bar can be read.
            if (runAction(id, index))
                hideWindow();
        });
        connect(b, &PriorityBoard::folderContextMenu, this, &MainWindow::showContextMenu);
        connect(b, &PriorityBoard::countsChanged, this, &MainWindow::updateTabTitles);
        connect(b, &PriorityBoard::currentChanged, this, &MainWindow::updateFolderActions);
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
        if (const Folder *f = currentFolder())
            copyPath(f->id);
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
    m_folderActions << edit << remove << copy << up << down << m_toggleAction;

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
    box.setStandardButtons(QMessageBox::Ok);
    box.exec();
}

void MainWindow::updateFolderActions()
{
    const bool hasFolder = currentFolder() != nullptr;
    for (QAction *action : std::as_const(m_folderActions))
        action->setEnabled(hasFolder);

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
    restoreSavedGeometry();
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
        hide();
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

void MainWindow::restoreSavedGeometry()
{
    const QString setup = currentSetup();
    if (m_geometryRestored && (isVisible() || setup == m_geometrySetup))
        return;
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
        if (first)
            restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
        return;
    }
    const QRect saved = entry.value(GeometryField).toRect();
    if (!saved.isValid())
        return;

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
    const Folder *f = currentFolder();
    if (!f)
        return;
    FolderDialog dialog(m_store, *f, this);
    if (dialog.exec() == QDialog::Accepted)
        m_store->updateFolder(dialog.folder());
}

void MainWindow::removeFolder()
{
    const Folder *f = currentFolder();
    if (!f)
        return;
    const QUuid id = f->id;
    const auto answer = QMessageBox::question(
        this, tr("Remove folder"),
        tr("Remove \"%1\" from favdir? The folder itself is not touched.").arg(f->name));
    if (answer != QMessageBox::Yes)
        return;
    const QUuid next = currentBoard()->neighbourOf(id);
    m_store->removeFolder(id);
    currentBoard()->selectId(next, true);
}

void MainWindow::copyPath(const QUuid &id)
{
    const Folder *f = m_store->folder(id);
    if (!f)
        return;
    const QString path = QDir::toNativeSeparators(f->path);
    QApplication::clipboard()->setText(path);
    showMessage(tr("Copied %1").arg(path));
}

void MainWindow::moveToPriority(Priority priority)
{
    const Folder *f = currentFolder();
    if (!f || f->priority == priority)
        return;
    m_store->moveTo(f->id, f->active, priority);
}

void MainWindow::moveBy(int delta)
{
    if (const Folder *f = currentFolder())
        m_store->moveBy(f->id, delta);
}

void MainWindow::toggleActive()
{
    const Folder *f = currentFolder();
    if (!f)
        return;
    const QUuid id = f->id;
    const QString name = f->name;
    const bool nowActive = !f->active;
    const QUuid next = currentBoard()->neighbourOf(id);
    m_store->toggleActive(id);
    // Stay on this tab; the folder is selected on the other one for when the user switches.
    board(nowActive)->selectId(id);
    currentBoard()->selectId(next, true);
    showMessage(nowActive ? tr("%1 moved to Active.").arg(name)
                          : tr("%1 moved to Inactive.").arg(name));
}

void MainWindow::editActions()
{
    ActionsDialog dialog(m_store->actions(), this);
    if (dialog.exec() == QDialog::Accepted)
        m_store->setActions(dialog.actions());
}

void MainWindow::findMissingIcons()
{
    const QList<Folder> folders = MissingIconsDialog::foldersWithoutIcon(m_store->folders());
    const QString title = tr("Find missing icons");
    if (folders.isEmpty()) {
        QMessageBox::information(this, title, tr("Every folder already has an icon."));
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
            suggestions.append({f.id, f.name, f.path, found});
    }
    progress.setValue(int(folders.size()));

    if (suggestions.isEmpty()) {
        QMessageBox::information(
            this, title,
            folders.size() == 1
                ? tr("favdir found no image that looks like an icon in %1, the one folder without "
                     "an icon.").arg(folders.first().name)
                : tr("favdir found no image that looks like an icon in the %1 folders without one.")
                      .arg(folders.size()));
        return;
    }
    MissingIconsDialog dialog(suggestions, unmatched, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    int set = 0;
    for (const auto &[id, path] : dialog.chosen()) {
        const Folder *current = m_store->folder(id);
        // Left alone if it gained an icon or lost its path meanwhile.
        if (!current || !current->icon.isEmpty())
            continue;
        Folder f = *current;
        f.setIconFilePath(path);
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

void MainWindow::addSourcePageActions(QMenu &menu, const QString &path)
{
    // Read when the menu opens, so it follows the repository's remotes as they change.
    const QList<GitRemote::Remote> remotes = GitRemote::remotes(path);
    if (remotes.isEmpty())
        return;
    menu.addSeparator();
    const auto open = [this](const QUrl &url) {
        if (!QDesktopServices::openUrl(url))
            showMessage(tr("Could not open %1.").arg(url.toDisplayString()), true);
    };
    if (remotes.size() == 1) {
        const QUrl url = remotes.first().webUrl;
        menu.addAction(tr("Open on %1").arg(GitRemote::siteName(url)), this,
                       [open, url] { open(url); });
        return;
    }
    QMenu *sub = menu.addMenu(tr("Open &source page"));
    for (const GitRemote::Remote &r : remotes) {
        const QUrl url = r.webUrl;
        sub->addAction(tr("%1 on %2").arg(r.name, GitRemote::siteName(url)), this,
                       [open, url] { open(url); });
    }
}

void MainWindow::showContextMenu(const QUuid &id, const QPoint &globalPos)
{
    const Folder *f = m_store->folder(id);
    if (!f)
        return;
    QMenu menu(this);
    const QList<Action> actions = m_store->actionsFor(*f);
    for (int i = 0; i < actions.size(); ++i) {
        const QString label = i < 9 ? QStringLiteral("&%1  %2").arg(i + 1).arg(actions.at(i).name)
                                    : actions.at(i).name;
        menu.addAction(label, this, [this, id, i] { runAction(id, i); });
    }
    menu.addSeparator();
    if (!m_store->actions().isEmpty()) {
        // Show or hide library actions on this folder, including the optional ones.
        QMenu *library = menu.addMenu(tr("&Library actions"));
        for (const Action &a : m_store->actions()) {
            const QString label = a.allFolders ? a.name : tr("%1 (optional)").arg(a.name);
            QAction *toggle = library->addAction(label);
            toggle->setCheckable(true);
            toggle->setChecked(FolderStore::isShown(a, *f));
            connect(toggle, &QAction::toggled, this, [this, id, actionId = a.id](bool shown) {
                m_store->setActionShown(id, actionId, shown);
            });
        }
    }
    QMenu *move = menu.addMenu(tr("&Move to"));
    for (Priority p : AllPriorities) {
        QAction *a = move->addAction(priorityLabel(p), this, [this, p] { moveToPriority(p); });
        a->setEnabled(p != f->priority);
    }
    menu.addAction(f->active ? tr("Make &inactive") : tr("Make &active"), this,
                   &MainWindow::toggleActive);
    addSourcePageActions(menu, f->path);
    menu.addSeparator();
    QAction *copy = menu.addAction(tr("&Copy path"), this, [this, id] { copyPath(id); });
    copy->setShortcut(QKeySequence(QKeySequence::Copy));
    menu.addAction(tr("&Edit…"), this, &MainWindow::editFolder);
    menu.addAction(tr("&Remove…"), this, &MainWindow::removeFolder);
    menu.exec(globalPos);
}
