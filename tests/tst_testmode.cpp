// Test mode: --data and FAVDIR_DATA_FILE put the data file and QSettings in a folder of their own,
// and give the single-instance lock a key that tells test copies apart. A test program of its
// own, as setUp changes the format QSettings uses for the whole process.

#include "model/TestMode.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

class TestTestMode : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    static QString clean(const QString &path) { return QDir::cleanPath(QFileInfo(path).absoluteFilePath()); }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("favdir"));
        QCoreApplication::setApplicationName(QStringLiteral("favdir"));
    }

    void cleanup() { qunsetenv("FAVDIR_DATA_FILE"); }

    // Off: the installed copy's lock and title stay as they were.
    void off()
    {
        qunsetenv("FAVDIR_DATA_FILE");
        TestMode::setUp({});
        QVERIFY(!TestMode::isOn());
        QVERIFY(TestMode::instanceKey().isEmpty());
        QVERIFY(TestMode::dataFile().isEmpty());
        QCOMPARE(TestMode::appTitle(), QStringLiteral("favdir"));
    }

    void dataFolder()
    {
        const QString folder = m_dir.filePath(QStringLiteral("one"));
        TestMode::setUp(folder);
        QVERIFY(TestMode::isOn());
        QVERIFY(QFileInfo(folder).isDir());
        QCOMPARE(TestMode::dataFile(), clean(folder + QStringLiteral("/favdir.json")));
        QCOMPARE(TestMode::folder(), QDir::toNativeSeparators(clean(folder)));
        QVERIFY(TestMode::appTitle().contains(QStringLiteral("(test: ")));
        // Every QSettings is an INI file in the folder now.
        QSettings settings;
        QCOMPARE(settings.format(), QSettings::IniFormat);
        QVERIFY2(clean(settings.fileName()).startsWith(clean(folder) + QLatin1Char('/')),
                 qPrintable(settings.fileName()));
        const QString one = TestMode::instanceKey();
        QVERIFY(!one.isEmpty());

        // Another folder is another lock.
        TestMode::setUp(m_dir.filePath(QStringLiteral("two")));
        QVERIFY(TestMode::instanceKey() != one);
    }

    void dataFileAlone()
    {
        const QString file = m_dir.filePath(QStringLiteral("three/data.json"));
        qputenv("FAVDIR_DATA_FILE", file.toUtf8());
        TestMode::setUp({});
        QVERIFY(TestMode::isOn());
        QCOMPARE(TestMode::dataFile(), clean(file));
        QCOMPARE(TestMode::folder(), QDir::toNativeSeparators(clean(m_dir.filePath(QStringLiteral("three")))));

        // With --data too, the variable still names the file.
        TestMode::setUp(m_dir.filePath(QStringLiteral("four")));
        QCOMPARE(TestMode::dataFile(), clean(file));
        QCOMPARE(TestMode::folder(), QDir::toNativeSeparators(clean(m_dir.filePath(QStringLiteral("four")))));
    }
};

QTEST_GUILESS_MAIN(TestTestMode)
#include "tst_testmode.moc"
