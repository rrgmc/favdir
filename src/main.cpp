#include "model/FolderStore.h"
#include "model/InstanceMessage.h"
#include "model/TestMode.h"
#include "platform/GlobalHotkey.h"
#include "platform/SingleInstance.h"
#include "ui/Icons.h"
#include "ui/LoginItem.h"
#ifdef Q_OS_MACOS
#include "ui/MacApp.h"
#endif
#include "ui/MainWindow.h"
#include "ui/UpdateNotifier.h"
#ifdef Q_OS_WIN
#include "ui/DialogScreens.h"
#include "ui/WinDesktop.h"
#endif

#include <QApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QTimer>

namespace {

// Loads the store. A file that cannot be parsed is renamed aside so it is never overwritten,
// and favdir starts empty.
void loadStore(FolderStore &store)
{
    QString error;
    if (store.load(&error))
        return;
    const QString backup = store.filePath() + QStringLiteral(".broken-")
                           + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QFile::rename(store.filePath(), backup);
    QMessageBox::warning(nullptr, QStringLiteral("favdir"),
                         QCoreApplication::translate("main",
                                                     "%1 could not be read (%2). It was renamed to "
                                                     "%3 and favdir starts with an empty list.")
                             .arg(QDir::toNativeSeparators(store.filePath()), error,
                                  QDir::toNativeSeparators(backup)));
    store.load();
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("favdir"));
    QApplication::setOrganizationName(QStringLiteral("favdir"));
    QApplication::setApplicationVersion(QStringLiteral(FAVDIR_VERSION));
    QApplication::setWindowIcon(Icons::appIcon());
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    const QCommandLineOption help = parser.addHelpOption();
    const QCommandLineOption hiddenOption(
        QStringLiteral("hidden"), QStringLiteral("Start in the tray without the window, as at sign-in."));
    const QCommandLineOption dataOption(
        QStringLiteral("data"),
        QStringLiteral("Test mode: keep the data and the settings in <folder>, and run beside the "
                       "installed favdir."),
        QStringLiteral("folder"));
    const QCommandLineOption selectOption(
        QStringLiteral("select"),
        QStringLiteral("Show the window with the folder <path> selected, or offer to add it when it "
                       "is not in the list. Goes to the running favdir when there is one."),
        QStringLiteral("path"));
    parser.addOption(hiddenOption);
    parser.addOption(dataOption);
    parser.addOption(selectOption);
    // parse(), not process(): an argument favdir does not know is no reason to stop.
    parser.parse(app.arguments());
    if (parser.isSet(help))
        parser.showHelp();
    // Before the lock and before any QSettings: a test copy has its own of both.
    TestMode::setUp(parser.value(dataOption));

    // Absolute here: the running copy has a working folder of its own.
    const QString select = parser.isSet(selectOption)
                               ? QDir::cleanPath(QDir::current().absoluteFilePath(parser.value(selectOption)))
                               : QString();

    SingleInstance instance;
    if (!instance.start(select.isEmpty() ? InstanceMessage::show() : InstanceMessage::select(select)))
        return 0;

    FolderStore store(TestMode::isOn() ? TestMode::dataFile() : FolderStore::defaultFilePath());
    loadStore(store);
    if (store.isNew())
        store.save();
    QObject::connect(&app, &QApplication::aboutToQuit, &store, &FolderStore::flush);

    MainWindow window(&store);
    QObject::connect(&instance, &SingleInstance::showRequested, &window, &MainWindow::showAndFocus);
    QObject::connect(&instance, &SingleInstance::selectRequested, &window, &MainWindow::revealPath,
                     Qt::QueuedConnection);

    // New releases: at most once a day while the setting is on, and from Help > Check for updates.
    UpdateNotifier updates(&store, &window);
    QObject::connect(&window, &MainWindow::checkForUpdatesRequested, &updates,
                     &UpdateNotifier::checkNow);
    updates.start();

    GlobalHotkey hotkey;
    QObject::connect(&hotkey, &GlobalHotkey::activated, &window, &MainWindow::toggleVisible);
    const auto registerHotkey = [&] {
        QString error;
        hotkey.setShortcut(QKeySequence::fromString(store.settings().hotkey,
                                                    QKeySequence::PortableText),
                           &error);
        window.setHotkeyError(error);
    };
    QObject::connect(&store, &FolderStore::settingsChanged, &window, registerHotkey);
    registerHotkey();

#ifdef Q_OS_MACOS
    // Clicking the Dock icon while the window is hidden brings it back.
    MacApp::whenReopened([&window] {
        if (!window.isVisible())
            window.showAndFocus();
    });
    MacApp::attachModalDialogs();
#endif
#ifdef Q_OS_WIN
    WinDesktop::keepDialogsWithOwner();
    DialogScreens::install();
#endif

    // Starting at sign-in keeps favdir in the tray until it is called. Windows passes --hidden;
    // macOS passes no arguments, so LoginItem reads it from the launch event.
    const bool hidden = parser.isSet(hiddenOption);
    LoginItem::whenLaunched([&window, hidden, select](bool atSignIn) {
        if (!select.isEmpty())
            // Once the event loop runs: it may ask whether to add the folder.
            QTimer::singleShot(0, &window, [&window, select] { window.revealPath(select); });
        else if (!hidden && !atSignIn)
            window.showAndFocus();
    });
    return app.exec();
}
