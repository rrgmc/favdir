#include "model/FolderStore.h"
#include "model/SectionModel.h"
#include "ui/FolderDelegate.h"
#include "ui/ActionIconDialog.h"
#include "ui/ActionTableEditor.h"
#include "ui/ActionsDialog.h"
#include "ui/FolderDialog.h"
#include "ui/HiddenPlace.h"
#include "ui/MainWindow.h"
#include "ui/MissingIconsDialog.h"
#include "ui/PriorityBoard.h"
#include "ui/SectionView.h"
#include "ui/SettingsDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTableWidget>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>

#include <functional>

namespace {
QStringList names(const QList<Folder> &folders)
{
    QStringList result;
    for (const Folder &f : folders)
        result.append(f.name);
    return result;
}
} // namespace

// Drives the main window with key presses on the offscreen platform.
class TestMainWindow : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Keep QSettings (window geometry) away from the real application's.
        QCoreApplication::setOrganizationName(QStringLiteral("favdir-tests"));
    }

    void init()
    {
        QVERIFY(m_dir.isValid());
        m_store = std::make_unique<FolderStore>(m_dir.filePath(QStringLiteral("favdir.json")));
        m_store->setAutoSave(false);
        QVERIFY(m_store->load());
        // A harmless action so that running one can be observed without opening anything.
        m_store->setActions({Action{QUuid::createUuid(), QStringLiteral("Noop"),
                                    QStringLiteral("exit 0"), true}});
        const auto add = [this](const QString &name, Priority p) {
            QDir(m_dir.path()).mkpath(name);
            Folder f;
            f.name = name;
            f.path = m_dir.filePath(name);
            f.priority = p;
            m_ids.insert(name, m_store->addFolder(f));
        };
        add(QStringLiteral("a"), Priority::High);
        add(QStringLiteral("b"), Priority::High);
        add(QStringLiteral("c"), Priority::Medium);
        add(QStringLiteral("d"), Priority::Low);

        m_window = std::make_unique<MainWindow>(m_store.get());
        m_window->showAndFocus();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        m_filter = m_window->findChild<QLineEdit *>();
        QVERIFY(m_filter);
        QTRY_COMPARE(QApplication::focusWidget(), m_filter);
    }

    // The right-click menu offers Git pull only in a repository with a remote, and shows its result.
    void gitPullFromMenu()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        const auto git = [](const QString &folder, const QStringList &arguments) {
            QProcess process;
            process.setWorkingDirectory(folder);
            process.start(QStringLiteral("git"), arguments);
            return process.waitForFinished() && process.exitCode() == 0;
        };
        const QString a = m_store->folder(m_ids.value(QStringLiteral("a")))->path;
        QVERIFY(git(a, {"init"}));
        const auto remove = qScopeGuard([&a] { QDir(a + QStringLiteral("/.git")).removeRecursively(); });

        QTest::keyClick(m_filter, Qt::Key_Down);
        QWidget *list = QApplication::focusWidget();
        QVERIFY(qobject_cast<SectionView *>(list));
        QVERIFY(!clickInContextMenu(list, QStringLiteral("Git pull")));

        // The remote does not exist, so the pull fails without any network access.
        QVERIFY(git(a, {"remote", "add", "origin", m_dir.filePath(QStringLiteral("no-server"))}));
        QVERIFY(clickInContextMenu(list, QStringLiteral("Git pull")));
        QVERIFY(m_window->statusBar()->currentMessage().startsWith(QLatin1String("Git pull: a")));
        QTRY_VERIFY_WITH_TIMEOUT(m_window->statusBar()->currentMessage().startsWith(
                                     QLatin1String("Git pull failed: a: ")),
                                 30000);
    }

    // The right-click menu copies the address of the repository's web page, whatever the remote's
    // form, and lists the remotes when there are several.
    void copyWebUrlFromMenu()
    {
        const QString gitDir =
            m_store->folder(m_ids.value(QStringLiteral("a")))->path + QStringLiteral("/.git");
        QVERIFY(QDir().mkpath(gitDir));
        const auto remove = qScopeGuard([&gitDir] { QDir(gitDir).removeRecursively(); });
        const auto writeConfig = [&gitDir](const QByteArray &text) {
            QFile file(gitDir + QStringLiteral("/config"));
            return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
        };
        QClipboard *clipboard = QApplication::clipboard();
        clipboard->setText(QStringLiteral("before"));

        QTest::keyClick(m_filter, Qt::Key_Down);
        QWidget *list = QApplication::focusWidget();
        QVERIFY(qobject_cast<SectionView *>(list));

        // A remote without a web page has no URL to copy.
        const QByteArray local = "[remote \"backup\"]\n\turl = /srv/git/app.git\n";
        QVERIFY(writeConfig(local));
        QVERIFY(!clickInContextMenu(list, QStringLiteral("Copy GitHub URL")));
        QCOMPARE(clipboard->text(), QStringLiteral("before"));

        const QByteArray origin = "[remote \"origin\"]\n\turl = git@github.com:owner/app.git\n";
        QVERIFY(writeConfig(local + origin));
        QVERIFY(clickInContextMenu(list, QStringLiteral("Copy GitHub URL")));
        QCOMPARE(clipboard->text(), QStringLiteral("https://github.com/owner/app"));
        QCOMPARE(m_window->statusBar()->currentMessage(),
                 QStringLiteral("Copied https://github.com/owner/app"));

        // The URL leaves out a user name and token in the remote.
        QVERIFY(writeConfig(
            origin + "[remote \"mirror\"]\n\turl = https://me:token@gitlab.com/group/app.git\n"));
        QVERIFY(clickInContextMenu(list, QStringLiteral("Copy source page URL"),
                                   QStringLiteral("mirror on GitLab")));
        QCOMPARE(clipboard->text(), QStringLiteral("https://gitlab.com/group/app"));
    }

    // An icon inside the folder is stored relative to it, one elsewhere by its absolute path.
    void folderDialogStoresIconPath()
    {
        const Folder folder = *m_store->folder(m_ids.value(QStringLiteral("a")));
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::darkCyan);
        QDir(folder.path).mkpath(QStringLiteral("assets"));
        const QString inside = folder.path + QStringLiteral("/assets/icon.png");
        const QString outside = m_dir.filePath(QStringLiteral("logo.png"));
        QVERIFY(image.save(inside));
        QVERIFY(image.save(outside));

        FolderDialog dialog(m_store.get(), folder, m_window.get());
        QVERIFY(dialog.iconSource().isEmpty());
        QVERIFY(dialog.folder().icon.isEmpty());
        dialog.setIconSource(QDir::toNativeSeparators(inside));
        QCOMPARE(dialog.folder().icon, QStringLiteral("assets/icon.png"));
        dialog.setIconSource(outside);
        QCOMPARE(dialog.folder().icon, outside);
        dialog.setIconSource({});
        QVERIFY(dialog.folder().icon.isEmpty());

        Folder withIcon = folder;
        withIcon.icon = QStringLiteral("assets/icon.png");
        FolderDialog reopened(m_store.get(), withIcon, m_window.get());
        QCOMPARE(reopened.iconSource(), inside);
        QCOMPARE(reopened.folder().icon, QStringLiteral("assets/icon.png"));
    }

    // Bundled… sets the id of an icon that comes with favdir, and the row draws it.
    void folderDialogSetsBundledIcon()
    {
        const Folder folder = *m_store->folder(m_ids.value(QStringLiteral("a")));
        FolderDialog dialog(m_store.get(), folder, m_window.get());
        QPushButton *bundled = nullptr;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("Bun&dled…"))
                bundled = b;
        QVERIFY(bundled);
        const auto clickAnd = [bundled](const std::function<void(ActionIconDialog *)> &choose) {
            QTimer::singleShot(0, [choose] {
                auto *picker = qobject_cast<ActionIconDialog *>(QApplication::activeModalWidget());
                QVERIFY(picker);
                choose(picker);
            });
            bundled->click();
        };

        clickAnd([](ActionIconDialog *picker) {
            picker->findChild<QLineEdit *>()->setText(QStringLiteral("briefcase"));
            picker->accept();
        });
        const QString id = QStringLiteral("lucide:briefcase");
        QCOMPARE(dialog.iconSource(), id);
        QCOMPARE(dialog.folder().icon, id);

        // It opens on the icon there is, and canceling keeps it.
        clickAnd([&id](ActionIconDialog *picker) {
            QCOMPARE(picker->iconId(), id);
            picker->findChild<QLineEdit *>()->setText(QStringLiteral("house"));
            picker->reject();
        });
        QCOMPARE(dialog.folder().icon, id);

        Folder other = folder;
        other.icon = QStringLiteral("lucide:from-a-newer-version");
        FolderDialog reopened(m_store.get(), other, m_window.get());
        QCOMPARE(reopened.folder().icon, other.icon);

        clickAnd([](ActionIconDialog *picker) {
            for (QPushButton *b : picker->findChildren<QPushButton *>())
                if (b->text() == QStringLiteral("&No icon"))
                    b->click();
        });
        QVERIFY(dialog.folder().icon.isEmpty());
    }

    // Find in folder lists an SVG icon with a preview: the setup scripts install Qt's svg plugin.
    void folderDialogFindsSvgIcon()
    {
        const Folder folder = *m_store->folder(m_ids.value(QStringLiteral("a")));
        QVERIFY(QDir(folder.path).mkpath(QStringLiteral("assets/icon")));
        QFile svg(folder.path + QStringLiteral("/assets/icon/icon.svg"));
        QVERIFY(svg.open(QIODevice::WriteOnly));
        svg.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"64\" height=\"64\">"
                  "<rect width=\"64\" height=\"64\" fill=\"teal\"/></svg>");
        svg.close();

        FolderDialog dialog(m_store.get(), folder, m_window.get());
        QPushButton *find = nullptr;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text().startsWith(QStringLiteral("&Find in folder")))
                find = b;
        QVERIFY(find);

        // Reads the picker once it is open, then closes it.
        QStringList listed;
        bool previewed = false;
        QTimer::singleShot(0, [&] {
            QWidget *modal = QApplication::activeModalWidget();
            if (!modal)
                return;
            if (auto *list = modal->findChild<QListWidget *>()) {
                for (int i = 0; i < list->count(); ++i) {
                    listed.append(QDir::fromNativeSeparators(list->item(i)->text()));
                    if (listed.last() == QStringLiteral("assets/icon/icon.svg"))
                        previewed = !list->item(i)->icon().isNull();
                }
            }
            qobject_cast<QDialog *>(modal)->reject();
        });
        find->click();
        QVERIFY2(listed.contains(QStringLiteral("assets/icon/icon.svg")),
                 qPrintable(listed.join(QStringLiteral(", "))));
        QVERIFY(previewed);
    }

    // Each folder keeps its own placeholder colour.
    void folderDialogKeepsPlaceholderColour()
    {
        Folder folder = *m_store->folder(m_ids.value(QStringLiteral("a")));
        folder.placeholderColor = QColor(0x20, 0x40, 0x60);
        FolderDialog dialog(m_store.get(), folder, m_window.get());
        QCOMPARE(dialog.placeholderColor(), QColor(0x20, 0x40, 0x60));
        QCOMPARE(dialog.folder().placeholderColor, QColor(0x20, 0x40, 0x60));
        dialog.setPlaceholderColor({});
        QVERIFY(!dialog.folder().placeholderColor.isValid());
        dialog.setPlaceholderColor(QColor(Qt::red));
        QCOMPARE(dialog.folder().placeholderColor, QColor(Qt::red));
    }

    // Tools > Find missing icons suggests an icon for each folder without one, all checked; an
    // unchecked one is left without.
    void findMissingIconsSetsCheckedOnes()
    {
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::darkCyan);
        for (const QString name : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")})
            QVERIFY(image.save(m_store->folder(m_ids.value(name))->path + QStringLiteral("/icon.png")));
        // c already has an icon, so it is not offered; d has no image.
        Folder c = *m_store->folder(m_ids.value(QStringLiteral("c")));
        c.icon = QStringLiteral("icon.png");
        m_store->updateFolder(c);

        QAction *find = nullptr;
        for (QAction *a : m_window->findChildren<QAction *>())
            if (a->text() == QStringLiteral("Find &missing icons…"))
                find = a;
        QVERIFY(find);

        // Read and answered once it is open; checks run after it closes, so a failure cannot
        // leave it waiting.
        QStringList offered;
        QHash<QString, QString> suggested;
        bool allChecked = true;
        QString note;
        QTimer poll;
        poll.setInterval(10);
        connect(&poll, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<MissingIconsDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            poll.stop();
            QTreeWidget *list = dialog->list();
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                QTreeWidgetItem *item = list->topLevelItem(i);
                offered.append(item->text(0));
                suggested.insert(item->text(0), QDir::fromNativeSeparators(item->text(1)));
                allChecked = allChecked && item->checkState(0) == Qt::Checked;
                if (item->text(0) == QStringLiteral("b"))
                    item->setCheckState(0, Qt::Unchecked);
            }
            for (QLabel *label : dialog->findChildren<QLabel *>())
                note += label->text();
            dialog->accept();
        });
        poll.start();
        find->trigger();

        QCOMPARE(offered, (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
        QVERIFY(allChecked);
        QCOMPARE(suggested.value(QStringLiteral("b")), QStringLiteral("icon.png"));
        QVERIFY2(note.contains(QStringLiteral("One other folder")), qPrintable(note));
        QCOMPARE(m_store->folder(m_ids.value(QStringLiteral("a")))->icon,
                 suggested.value(QStringLiteral("a")));
        QVERIFY(m_store->folder(m_ids.value(QStringLiteral("b")))->icon.isEmpty());
        QVERIFY(m_store->folder(m_ids.value(QStringLiteral("d")))->icon.isEmpty());
    }

    // A folder that shows a bundled icon is offered too, unchecked, and changes only when checked.
    void findMissingIconsOffersBundledOnes()
    {
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::darkCyan);
        const QString bundled = QStringLiteral("lucide:folder");
        for (const QString name : {QStringLiteral("a"), QStringLiteral("b")}) {
            Folder folder = *m_store->folder(m_ids.value(name));
            QVERIFY(image.save(folder.path + QStringLiteral("/icon.png")));
            folder.icon = bundled;
            m_store->updateFolder(folder);
        }

        QAction *find = nullptr;
        for (QAction *a : m_window->findChildren<QAction *>())
            if (a->text() == QStringLiteral("Find &missing icons…"))
                find = a;
        QVERIFY(find);

        QStringList offered;
        bool noneChecked = true;
        QTimer poll;
        poll.setInterval(10);
        connect(&poll, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<MissingIconsDialog *>(QApplication::activeModalWidget());
            if (!dialog)
                return;
            poll.stop();
            noneChecked = dialog->chosen().isEmpty();
            QTreeWidget *list = dialog->list();
            for (int i = 0; i < list->topLevelItemCount(); ++i) {
                QTreeWidgetItem *item = list->topLevelItem(i);
                offered.append(item->text(0));
                if (item->text(0) == QStringLiteral("a"))
                    item->setCheckState(0, Qt::Checked);
            }
            dialog->accept();
        });
        poll.start();
        find->trigger();

        QCOMPARE(offered, (QStringList{QStringLiteral("a"), QStringLiteral("b")}));
        QVERIFY(noneChecked);
        QCOMPARE(m_store->folder(m_ids.value(QStringLiteral("a")))->icon, QStringLiteral("icon.png"));
        QCOMPARE(m_store->folder(m_ids.value(QStringLiteral("b")))->icon, bundled);
    }

    // Choose another opens the picker on the folder's candidates; the pick replaces the
    // suggestion and checks the folder again.
    void missingIconsChooseAnother()
    {
        const Folder folder = *m_store->folder(m_ids.value(QStringLiteral("a")));
        const QString first = folder.path + QStringLiteral("/icon.png");
        const QString second = folder.path + QStringLiteral("/logo.png");
        MissingIconsDialog dialog({{folder.id, folder.name, folder.path, {first, second}}}, 0,
                                  m_window.get());
        QTreeWidgetItem *item = dialog.list()->topLevelItem(0);
        QVERIFY(item);
        item->setCheckState(0, Qt::Unchecked);
        QVERIFY(dialog.chosen().isEmpty());

        QPushButton *other = nullptr;
        for (QPushButton *b : dialog.findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("&Choose another…"))
                other = b;
        QVERIFY(other);
        int listed = -1;
        int startRow = -1;
        QTimer::singleShot(0, [&] {
            QWidget *modal = QApplication::activeModalWidget();
            auto *list = modal ? modal->findChild<QListWidget *>() : nullptr;
            if (!list)
                return;
            listed = list->count();
            startRow = list->currentRow();
            list->setCurrentRow(1);
            qobject_cast<QDialog *>(modal)->accept();
        });
        other->click();
        QCOMPARE(listed, 2);
        QCOMPARE(startRow, 0);
        QCOMPARE(dialog.chosen(), (QList<std::pair<QUuid, QString>>{{folder.id, second}}));
        QCOMPARE(item->text(1), QStringLiteral("logo.png"));
    }

    void cleanup()
    {
        m_window.reset();
        m_store.reset();
        // The temporary folder is shared, so files a test made must not reach the next one.
        for (const QString &name : m_ids.keys())
            QDir(m_dir.filePath(name)).removeRecursively();
        m_ids.clear();
    }

    // The window comes back where it was, saved under the current monitor setup.
    void geometryRestoredForSetup()
    {
        m_window.reset();
        QSettings().remove(QStringLiteral("window"));
        m_window = std::make_unique<MainWindow>(m_store.get());
        m_window->showAndFocus();
        const QRect geometry(60, 70, 400, 300);
        m_window->setGeometry(geometry);
        QTRY_COMPARE(m_window->geometry(), geometry);
        m_window.reset();

        QSettings settings;
        const QString setup = settings.value(QStringLiteral("window/lastSetup")).toString();
        QVERIFY(!setup.isEmpty());
        QVERIFY(settings.contains(QStringLiteral("window/placements/") + setup));

        m_window = std::make_unique<MainWindow>(m_store.get());
        m_window->showAndFocus();
        QTRY_COMPARE(m_window->geometry(), geometry);
    }

    // A geometry saved for screens that are gone lands on the screens there are.
    void geometryFromAnotherSetupKeptOnScreen()
    {
        m_window.reset();
        const QString other = QStringLiteral("9000x9000+5000+5000");
        {
            QSettings settings;
            settings.remove(QStringLiteral("window"));
            settings.setValue(QStringLiteral("window/placements/") + other,
                              QVariantMap{{QStringLiteral("geometry"), QRect(5200, 5200, 400, 300)},
                                          {QStringLiteral("maximized"), false}});
            settings.setValue(QStringLiteral("window/lastSetup"), other);
        }
        m_window = std::make_unique<MainWindow>(m_store.get());
        m_window->showAndFocus();
        const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
        QTRY_VERIFY(available.contains(m_window->frameGeometry()));
        QCOMPARE(m_window->size(), QSize(400, 300));
    }

    // Hidden to the tray, the window goes back where it was, though something moved it while
    // hidden (Windows does when a monitor leaves).
    void hiddenWindowReturnsToItsPlace()
    {
        const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
        const QRect place(available.topLeft() + QPoint(60, 70), QSize(400, 300));
        m_window->setGeometry(place);
        QTRY_COMPARE(m_window->geometry(), place);

        HiddenPlace hidden;
        hidden.hide(m_window.get());
        QVERIFY(!m_window->isVisible());
        const QPoint pushed(available.topLeft() + QPoint(5, 5));
        m_window->move(pushed);
        QTRY_COMPARE(m_window->pos(), pushed);

        hidden.restore();
        m_window->showAndFocus();
        QTRY_COMPARE(m_window->geometry(), place);
    }

    // A maximized window comes back maximized, with its normal geometry kept.
    void hiddenWindowStaysMaximized()
    {
        const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
        const QRect place(available.topLeft() + QPoint(60, 70), QSize(400, 300));
        m_window->setGeometry(place);
        QTRY_COMPARE(m_window->geometry(), place);
        m_window->showMaximized();
        QTRY_VERIFY(m_window->isMaximized());

        HiddenPlace hidden;
        hidden.hide(m_window.get());
        m_window->setWindowState(Qt::WindowNoState);
        m_window->setGeometry(QRect(available.topLeft() + QPoint(5, 5), QSize(300, 200)));

        hidden.restore();
        m_window->showAndFocus();
        QTRY_VERIFY(m_window->isMaximized());
        m_window->showNormal();
        QTRY_COMPARE(m_window->geometry(), place);
    }

    // A place on a screen that is gone is not taken back.
    void hiddenWindowLeftOffGoneScreen()
    {
        HiddenPlace hidden;
        m_window->setGeometry(QRect(-50000, -50000, 400, 300));
        hidden.hide(m_window.get());
        const QRect available = QGuiApplication::primaryScreen()->availableGeometry();
        const QRect pushed(available.topLeft() + QPoint(5, 5), QSize(400, 300));
        m_window->setGeometry(pushed);
        hidden.restore();
        m_window->showAndFocus();
        QTRY_COMPARE(m_window->geometry(), pushed);
    }

    void dragNearEdgeScrollsBoard()
    {
        for (int i = 0; i < 30; ++i) {
            Folder f;
            f.name = QStringLiteral("extra%1").arg(i);
            f.path = m_dir.path();
            f.priority = Priority::Low;
            m_store->addFolder(f);
        }
        m_window->resize(400, 300);
        auto *board = qobject_cast<PriorityBoard *>(
            m_window->findChild<QTabWidget *>()->currentWidget());
        QVERIFY(board);
        QScrollBar *bar = board->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0);
        bar->setValue(0);

        // A drag over a header, held near the bottom edge, scrolls down until it leaves.
        QMimeData mime;
        mime.setText(QStringLiteral("x"));
        QWidget *content = board->widget();
        const QPoint bottom = board->viewport()->mapToGlobal(
            QPoint(board->viewport()->width() / 2, board->viewport()->height() - 4));
        QCursor::setPos(bottom);
        QDragEnterEvent enter(content->mapFromGlobal(bottom), Qt::MoveAction, &mime,
                              Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(content, &enter);
        QTRY_VERIFY(bar->value() > 0);
        QDragLeaveEvent leave;
        QApplication::sendEvent(content, &leave);
        const int stopped = bar->value();
        QTest::qWait(100);
        QCOMPARE(bar->value(), stopped);

        // The wheel scrolls the board while the cursor is over it.
        board->scrollByWheel(-120);
        QVERIFY(bar->value() > stopped);
    }

    void arrowKeysCrossSections()
    {
        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("a"));
        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("b"));
        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("c"));
        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("d"));
        key(Qt::Key_Down);  // last one: stays
        QCOMPARE(currentName(), QStringLiteral("d"));
        key(Qt::Key_Up);
        QCOMPARE(currentName(), QStringLiteral("c"));
    }

    void shortcutsMoveFolders()
    {
        key(Qt::Key_Down);
        key(Qt::Key_Down);
        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("c"));

        key(Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(names(m_store->section(true, Priority::High)), (QStringList{"a", "b", "c"}));
        QTRY_COMPARE(currentName(), QStringLiteral("c"));

        key(Qt::Key_Up, Qt::ControlModifier | Qt::ShiftModifier);
        QCOMPARE(names(m_store->section(true, Priority::High)), (QStringList{"a", "c", "b"}));

        key(Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(names(m_store->section(true, Priority::Low)), (QStringList{"d", "c"}));

        key(Qt::Key_I, Qt::ControlModifier);
        QCOMPARE(names(m_store->section(false, Priority::Low)), (QStringList{"c"}));
        // The selection stays on the Active tab, on the folder that took c's place.
        auto *tabs = m_window->findChild<QTabWidget *>();
        QCOMPARE(tabs->currentIndex(), 0);
        QTRY_COMPARE(currentName(), QStringLiteral("d"));
    }

    // Move to leaves the list where it is, though the folder lands out of sight.
    void moveToKeepsScrollPosition()
    {
        for (int i = 0; i < 30; ++i) {
            Folder f;
            f.name = QStringLiteral("extra%1").arg(i);
            f.path = m_dir.path();
            f.priority = Priority::Low;
            m_store->addFolder(f);
        }
        m_window->resize(400, 300);
        auto *board = qobject_cast<PriorityBoard *>(
            m_window->findChild<QTabWidget *>()->currentWidget());
        QVERIFY(board);
        QScrollBar *bar = board->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0);

        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("a"));
        bar->setValue(0);

        key(Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(m_store->section(true, Priority::Low).last().name, QStringLiteral("a"));
        QTRY_COMPARE(currentName(), QStringLiteral("a"));
        QTest::qWait(50);
        QCOMPARE(bar->value(), 0);

        // Moving through the list still follows the current folder.
        const QList<Folder> low = m_store->section(true, Priority::Low);
        board->selectId(low.at(low.size() - 2).id);
        QTRY_VERIFY(bar->value() > 0);
    }

    void typingInListFilters()
    {
        key(Qt::Key_Down);
        QTest::keyClicks(QApplication::focusWidget(), QStringLiteral("x"));
        QCOMPARE(m_filter->text(), QStringLiteral("x"));
        QCOMPARE(QApplication::focusWidget(), m_filter);
        key(Qt::Key_Escape);
        QCOMPARE(m_filter->text(), QString());
        QVERIFY(m_window->isVisible());
    }

    void enterInFilterRunsFirstMatch()
    {
        // The filter also matches paths, and the temporary folder has a random name, so filter on
        // a word that cannot turn up in it by chance.
        QDir(m_dir.path()).mkpath(QStringLiteral("needle"));
        Folder needle;
        needle.name = QStringLiteral("needle");
        needle.path = m_dir.filePath(QStringLiteral("needle"));
        needle.priority = Priority::Low;
        m_store->addFolder(needle);

        QTest::keyClicks(m_filter, QStringLiteral("needle"));
        key(Qt::Key_Return);
        QCOMPARE(currentName(), QStringLiteral("needle"));
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: needle"));
    }

    void numberKeyRunsAction()
    {
        key(Qt::Key_Down);
        key(Qt::Key_1);
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: a"));
        // There is no second action; nothing happens.
        m_window->statusBar()->clearMessage();
        key(Qt::Key_2);
        QCOMPARE(m_window->statusBar()->currentMessage(), QString());
    }

    void chipClicksRunAction()
    {
        auto *board = qobject_cast<PriorityBoard *>(
            m_window->findChild<QTabWidget *>()->currentWidget());
        QVERIFY(board);
        SectionView *view = nullptr;
        for (SectionView *v : board->findChildren<SectionView *>())
            if (v->model()->rowCount() > 0
                && v->model()->index(0, 0).data().toString() == QStringLiteral("a"))
                view = v;
        QVERIFY(view);
        const QModelIndex first = view->model()->index(0, 0);
        const QList<QRect> chips = FolderDelegate::chipRects(
            view->visualRect(first), view->fontMetrics(),
            first.data(SectionModel::ActionsRole).value<QList<Action>>());
        QCOMPARE(chips.size(), 1);
        const QPoint centre = chips.first().center();

        // A left click runs the action and leaves the window shown.
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, centre);
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: a"));
        QVERIFY(m_window->isVisible() && !m_window->isMinimized());

        // A middle click runs it and hides the window (minimises it, without a tray).
        m_window->statusBar()->clearMessage();
        QTest::mouseClick(view->viewport(), Qt::MiddleButton, Qt::NoModifier, centre);
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: a"));
        QTRY_VERIFY(!m_window->isVisible() || m_window->isMinimized());

        // Ctrl+click (Cmd+click on macOS) does the same.
        m_window->showAndFocus();
        QTRY_VERIFY(m_window->isVisible() && !m_window->isMinimized());
        m_window->statusBar()->clearMessage();
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::ControlModifier, centre);
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: a"));
        QTRY_VERIFY(!m_window->isVisible() || m_window->isMinimized());
    }

    void copyShortcutCopiesPath()
    {
        QClipboard *clipboard = QApplication::clipboard();
        // In the filter, Copy copies the filter text, not a path.
        QTest::keyClicks(m_filter, QStringLiteral("zz"));
        m_filter->selectAll();
        key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), QStringLiteral("zz"));
        m_filter->clear();

        key(Qt::Key_Down);
        QCOMPARE(currentName(), QStringLiteral("a"));
        key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(clipboard->text(), QDir::toNativeSeparators(m_dir.filePath(QStringLiteral("a"))));
    }

    // Ctrl+click adds and removes folders, also in another section; a plain click starts over.
    void clicksSelectSeveralFolders()
    {
        clickFolder(QStringLiteral("a"));
        QCOMPARE(selectedNames(), QStringList{"a"});
        clickFolder(QStringLiteral("c"), Qt::ControlModifier);
        QCOMPARE(selectedNames(), (QStringList{"a", "c"}));
        clickFolder(QStringLiteral("b"), Qt::ControlModifier);
        QCOMPARE(selectedNames(), (QStringList{"a", "b", "c"}));
        clickFolder(QStringLiteral("a"), Qt::ControlModifier);
        QCOMPARE(selectedNames(), (QStringList{"b", "c"}));
        clickFolder(QStringLiteral("d"));
        QCOMPARE(selectedNames(), QStringList{"d"});
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(selectedNames(), (QStringList{"a", "b", "c", "d"}));
        // A click on an action button runs it on that folder alone, and selects only it.
        const QRect chip = chipRect(QStringLiteral("b"));
        QTest::mouseClick(viewOf(QStringLiteral("b"))->viewport(), Qt::LeftButton,
                          Qt::NoModifier, chip.center());
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: b"));
        QCOMPARE(selectedNames(), QStringList{"b"});
    }

    void shiftArrowExtendsSelection()
    {
        key(Qt::Key_Down);
        key(Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(selectedNames(), (QStringList{"a", "b"}));
        key(Qt::Key_Up, Qt::ShiftModifier);
        QCOMPARE(selectedNames(), QStringList{"a"});
    }

    void commandsActOnSelection()
    {
        clickFolder(QStringLiteral("a"));
        clickFolder(QStringLiteral("c"), Qt::ControlModifier);
        QVERIFY(qobject_cast<SectionView *>(QApplication::focusWidget()));

        key(Qt::Key_C, Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),
                 QDir::toNativeSeparators(m_dir.filePath(QStringLiteral("a"))) + QLatin1Char('\n')
                     + QDir::toNativeSeparators(m_dir.filePath(QStringLiteral("c"))));

        key(Qt::Key_Return);
        QCOMPARE(m_window->statusBar()->currentMessage(), QStringLiteral("Noop: 2 folders"));

        // They move together, keep their order and stay selected.
        key(Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(names(m_store->section(true, Priority::Low)), (QStringList{"d", "a", "c"}));
        QTRY_COMPARE(selectedNames(), (QStringList{"a", "c"}));

        key(Qt::Key_I, Qt::ControlModifier);
        QCOMPARE(names(m_store->section(false, Priority::Low)), (QStringList{"a", "c"}));
        QCOMPARE(m_window->statusBar()->currentMessage(),
                 QStringLiteral("2 folders moved to Inactive."));
        QTRY_COMPARE(selectedNames(), QStringList{"d"});
    }

    void removeAsksOnceForSelection()
    {
        clickFolder(QStringLiteral("a"));
        clickFolder(QStringLiteral("b"), Qt::ControlModifier);
        QTimer::singleShot(0, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            QVERIFY(box->text().contains(QStringLiteral("2 folders")));
            box->button(QMessageBox::Yes)->click();
        });
        key(Qt::Key_Delete);
        QCOMPARE(names(m_store->folders()), (QStringList{"c", "d"}));
    }

    void tabShortcutSwitches()
    {
        auto *tabs = m_window->findChild<QTabWidget *>();
        QCOMPARE(tabs->currentIndex(), 0);
#ifdef Q_OS_MACOS
        key(Qt::Key_Tab, Qt::MetaModifier);
#else
        key(Qt::Key_Tab, Qt::ControlModifier);
#endif
        QCOMPARE(tabs->currentIndex(), 1);
    }

    void actionTableReordersWithKeys()
    {
        ActionTableEditor editor(ActionTableEditor::Mode::Library);
        const auto action = [](const char *name) {
            return Action{QUuid::createUuid(), QString::fromLatin1(name), QStringLiteral("x"),
                          false, true};
        };
        editor.setActions({action("a"), action("b"), action("c")});
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        auto *table = editor.findChild<QTableWidget *>();
        QVERIFY(table);
        table->setFocus();
        table->setCurrentCell(0, 0);

        const auto order = [&editor] {
            QStringList names;
            for (const Action &a : editor.actions())
                names.append(a.name);
            return names;
        };
        const Qt::KeyboardModifiers mods = Qt::ControlModifier | Qt::ShiftModifier;
        QTest::keyClick(table, Qt::Key_Down, mods);
        QCOMPARE(order(), (QStringList{"b", "a", "c"}));
        QTest::keyClick(table, Qt::Key_Down, mods);
        QCOMPARE(order(), (QStringList{"b", "c", "a"}));
        QTest::keyClick(table, Qt::Key_Down, mods);  // already last
        QCOMPARE(order(), (QStringList{"b", "c", "a"}));
        QTest::keyClick(table, Qt::Key_Up, mods);
        QCOMPARE(order(), (QStringList{"b", "a", "c"}));
        QCOMPARE(table->currentRow(), 1);
    }

    // Wrapped text makes a dialog's height depend on its width, which the layout's minimum size
    // ignores. With larger text (macOS's controls are larger) the dialogs still fit their content.
    void dialogsFitWrappedText()
    {
        const QFont font = QApplication::font();
        QFont larger = font;
        if (font.pointSizeF() > 0)
            larger.setPointSizeF(font.pointSizeF() * 1.5);
        else
            larger.setPixelSize(font.pixelSize() * 3 / 2);
        QApplication::setFont(larger);
        const auto restore = qScopeGuard([&font] { QApplication::setFont(font); });

        ActionsDialog actions(m_store->actions(), m_window.get());
        QVERIFY2(actions.height() >= actions.layout()->totalHeightForWidth(actions.width()),
                 qPrintable(QStringLiteral("%1 < %2").arg(actions.height()).arg(
                     actions.layout()->totalHeightForWidth(actions.width()))));
        FolderDialog folder(m_store.get(), *m_store->folder(m_ids.value(QStringLiteral("a"))),
                            m_window.get());
        QVERIFY(folder.height() >= folder.layout()->totalHeightForWidth(folder.width()));
    }

    // The hotkey hint keeps its key symbol intact (it stays out of the translated text).
    void settingsHintShowsKeySymbol()
    {
        SettingsDialog dialog(m_store->settings(), QString(), true, m_window.get());
        bool found = false;
        for (const QLabel *label : dialog.findChildren<QLabel *>())
            found = found || label->text().endsWith(QStringLiteral("Win/\u2318."));
        QVERIFY(found);
    }

    // An icon makes the button wider, and icon only narrower. An unknown icon shows the name.
    void chipShowsIcon()
    {
        const QFontMetrics fm = m_window->fontMetrics();
        const auto width = [&fm](const QString &icon, bool iconOnly) {
            Action a{QUuid::createUuid(), QStringLiteral("A long name"), QStringLiteral("x")};
            a.icon = icon;
            a.iconOnly = iconOnly;
            return FolderDelegate::chipRects(QRect(0, 0, 800, 40), fm, {a}).first().width();
        };
        const int nameOnly = width({}, false);
        QVERIFY(width(QStringLiteral("brand:claude"), false) > nameOnly);
        QVERIFY(width(QStringLiteral("brand:claude"), true) < nameOnly);
        QCOMPARE(width({}, true), nameOnly);
        QCOMPARE(width(QStringLiteral("brand:from-a-newer-version"), true), nameOnly);
    }

    // Clicking the icon cell opens the picker; its choice is part of the action.
    void actionTableChoosesIcon()
    {
        ActionTableEditor editor(ActionTableEditor::Mode::Library);
        editor.setActions({Action{QUuid::createUuid(), QStringLiteral("a"), QStringLiteral("x"),
                                  false, true}});
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        auto *table = editor.findChild<QTableWidget *>();
        QVERIFY(table);
        const auto clickIconAnd = [table](const std::function<void(ActionIconDialog *)> &choose) {
            QTimer::singleShot(0, [choose] {
                auto *dialog = qobject_cast<ActionIconDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                choose(dialog);
            });
            QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier,
                              table->visualItemRect(table->item(0, 0)).center());
        };

        clickIconAnd([](ActionIconDialog *dialog) {
            dialog->findChild<QLineEdit *>()->setText(QStringLiteral("chatgpt"));
            dialog->accept();
        });
        QCOMPARE(editor.actions().first().icon, QStringLiteral("brand:openai"));
        QVERIFY(!editor.actions().first().iconOnly);
        table->item(0, 2)->setCheckState(Qt::Checked);
        QVERIFY(editor.actions().first().iconOnly);

        clickIconAnd([](ActionIconDialog *dialog) {
            QCOMPARE(dialog->iconId(), QStringLiteral("brand:openai"));
            for (QPushButton *b : dialog->findChildren<QPushButton *>())
                if (b->text() == QStringLiteral("&No icon"))
                    b->click();
        });
        QVERIFY(editor.actions().first().icon.isEmpty());
    }

    void actionLibraryAsksBeforeRemoving()
    {
        ActionTableEditor editor(ActionTableEditor::Mode::Library);
        editor.setActions({Action{QUuid::createUuid(), QStringLiteral("a"), QStringLiteral("x"),
                                  false, true}});
        editor.show();
        QVERIFY(QTest::qWaitForWindowExposed(&editor));
        auto *table = editor.findChild<QTableWidget *>();
        QVERIFY(table);
        table->setCurrentCell(0, 1);
        QPushButton *remove = nullptr;
        for (QPushButton *b : editor.findChildren<QPushButton *>())
            if (b->text() == QStringLiteral("&Remove"))
                remove = b;
        QVERIFY(remove);

        // Answers the confirmation once it is open.
        const auto answerWith = [](QMessageBox::StandardButton button) {
            QTimer::singleShot(0, [button] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->button(button)->click();
            });
        };
        answerWith(QMessageBox::No);
        remove->click();
        QCOMPARE(editor.actions().size(), 1);
        answerWith(QMessageBox::Yes);
        remove->click();
        QCOMPARE(editor.actions().size(), 0);
    }

    // --select: a listed folder is selected on its own tab, through a filter that hides it.
    void revealSelectsListedFolder()
    {
        Folder d = *m_store->folder(m_ids.value(QStringLiteral("d")));
        d.active = false;
        m_store->updateFolder(d);
        auto *tabs = m_window->findChild<QTabWidget *>();
        QVERIFY(tabs);
        QCOMPARE(tabs->currentIndex(), 0);

        m_filter->setText(QStringLiteral("zzz"));
        m_window->revealPath(QDir::toNativeSeparators(m_dir.filePath(QStringLiteral("d"))));
        QCOMPARE(tabs->currentIndex(), 1);
        QVERIFY(m_filter->text().isEmpty());
        QCOMPARE(currentName(), QStringLiteral("d"));

        // A filter that shows the folder stays.
        m_filter->setText(QStringLiteral("b"));
        m_window->revealPath(m_dir.filePath(QStringLiteral("b")) + QStringLiteral("/"));
        QCOMPARE(tabs->currentIndex(), 0);
        QCOMPARE(m_filter->text(), QStringLiteral("b"));
        QCOMPARE(currentName(), QStringLiteral("b"));
    }

    // --select with a folder not in the list asks before adding it.
    void revealOffersToAddUnlistedFolder()
    {
        const QString path = m_dir.filePath(QStringLiteral("unlisted"));
        QVERIFY(QDir().mkpath(path));
        const auto answerWith = [](const QString &text) {
            QTimer::singleShot(0, [text] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                for (QAbstractButton *b : box->buttons())
                    if (b->text() == text)
                        b->click();
            });
        };
        const qsizetype before = m_store->folders().size();

        answerWith(QStringLiteral("Cancel"));
        m_window->revealPath(path);
        QCOMPARE(m_store->folders().size(), before);

        answerWith(QStringLiteral("&Add"));
        m_window->revealPath(path);
        QCOMPARE(m_store->folders().size(), before + 1);
        QVERIFY(m_store->folderWithPath(path));
        // The offscreen platform does not give the window back its activation when the question
        // closes, as a desktop does.
        m_window->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
        QTRY_COMPARE(currentName(), QStringLiteral("unlisted"));
    }

    // A second path while the question is open does not ask again on top of it.
    void revealDoesNotStackQuestions()
    {
        const QString first = m_dir.filePath(QStringLiteral("first"));
        const QString second = m_dir.filePath(QStringLiteral("second"));
        QVERIFY(QDir().mkpath(first));
        QVERIFY(QDir().mkpath(second));
        int questions = 0;
        QTimer::singleShot(0, [&] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            ++questions;
            m_window->revealPath(second);  // returns at once: no second question
            if (QApplication::activeModalWidget() != box)
                ++questions;
            box->reject();
        });
        m_window->revealPath(first);
        QCOMPARE(questions, 1);
        QVERIFY(!m_store->folderWithPath(first));
        QVERIFY(!m_store->folderWithPath(second));
    }

    // A path that is not a folder is reported, not offered.
    void revealIgnoresMissingFolder()
    {
        bool asked = false;
        QTimer::singleShot(0, [&asked] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                asked = true;
                box->reject();
            }
        });
        const qsizetype before = m_store->folders().size();
        m_window->revealPath(m_dir.filePath(QStringLiteral("no-such-folder")));
        QCoreApplication::processEvents();
        QVERIFY(!asked);
        QCOMPARE(m_store->folders().size(), before);
    }

private:
    // Opens the menu of the current folder of `list` and clicks the item with that text, or the item
    // `subItem` of the submenu with that text. False without one.
    bool clickInContextMenu(QWidget *list, const QString &text, const QString &subItem = {})
    {
        const auto itemOf = [](const QMenu *menu, const QString &label) -> QAction * {
            for (QAction *action : menu->actions()) {
                if (action->text().remove(QLatin1Char('&')) == label)
                    return action;
            }
            return nullptr;
        };
        bool found = false;
        QTimer::singleShot(0, this, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            if (!menu)
                return;
            QAction *action = itemOf(menu, text);
            if (action && !subItem.isEmpty()) {
                action = action->menu() ? itemOf(action->menu(), subItem) : nullptr;
                if (action) {
                    found = true;
                    action->trigger();
                }
            } else if (action) {
                found = true;
                menu->setActiveAction(action);
                QTest::keyClick(menu, Qt::Key_Return);
                return;
            }
            menu->close();
        });
        QContextMenuEvent event(QContextMenuEvent::Keyboard, QPoint(), list->mapToGlobal(QPoint()));
        QApplication::sendEvent(list, &event);
        return found;
    }

    void key(Qt::Key k, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QWidget *target = QApplication::focusWidget();
        QVERIFY(target);
        QTest::keyClick(target, k, mods);
    }

    PriorityBoard *currentBoard() const
    {
        return qobject_cast<PriorityBoard *>(m_window->findChild<QTabWidget *>()->currentWidget());
    }

    // The list on the current tab that shows the folder, and the folder's row in it.
    SectionView *viewOf(const QString &name, QModelIndex *index = nullptr) const
    {
        for (SectionView *view : currentBoard()->findChildren<SectionView *>()) {
            const int row = view->sectionModel()->rowOf(m_ids.value(name));
            if (row >= 0) {
                if (index)
                    *index = view->model()->index(row, 0);
                return view;
            }
        }
        return nullptr;
    }

    QRect chipRect(const QString &name) const
    {
        QModelIndex index;
        SectionView *view = viewOf(name, &index);
        if (!view)
            return {};
        return FolderDelegate::chipRects(view->visualRect(index), view->fontMetrics(),
                                         index.data(SectionModel::ActionsRole).value<QList<Action>>())
            .value(0);
    }

    // Clicks the folder's icon, away from its action buttons.
    void clickFolder(const QString &name, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QModelIndex index;
        SectionView *view = viewOf(name, &index);
        QVERIFY(view);
        const QRect rect = view->visualRect(index);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, mods,
                          QPoint(rect.left() + 16, rect.center().y()));
    }

    QStringList selectedNames() const
    {
        QStringList result;
        for (const QUuid &id : currentBoard()->selectedIds()) {
            const Folder *f = m_store->folder(id);
            result.append(f ? f->name : QStringLiteral("<none>"));
        }
        return result;
    }

    QString currentName() const
    {
        auto *view = qobject_cast<SectionView *>(QApplication::focusWidget());
        if (!view)
            return QStringLiteral("<no list focused>");
        const Folder *f = m_store->folder(view->currentId());
        return f ? f->name : QStringLiteral("<none>");
    }

    QTemporaryDir m_dir;
    std::unique_ptr<FolderStore> m_store;
    std::unique_ptr<MainWindow> m_window;
    QLineEdit *m_filter = nullptr;
    QHash<QString, QUuid> m_ids;
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
