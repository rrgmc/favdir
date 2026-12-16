#include "model/IconFinder.h"

#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

namespace {
void writeImage(const QString &path, int width, int height)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::darkCyan);
    QVERIFY2(image.save(path), qPrintable(path));
}
} // namespace

class TestIconFinder : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        QVERIFY(m_tmp.isValid());
        // A fixed folder name, which the ranking compares file names with.
        m_root = m_tmp.filePath(QStringLiteral("myproj"));
        QDir(m_root).removeRecursively();
        QVERIFY(QDir().mkpath(m_root));
    }

    void ranksLikelyIconsFirst()
    {
        writeImage(m_root + QStringLiteral("/assets/icon-256.png"), 256, 256);
        writeImage(m_root + QStringLiteral("/assets/icon-16.png"), 16, 16);
        writeImage(m_root + QStringLiteral("/resources/myproj.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/icons/app.png"), 64, 64);
        writeImage(m_root + QStringLiteral("/logo-banner.png"), 600, 200);

        const QStringList found = IconFinder::find(m_root);
        QStringList relative;
        for (const QString &path : found)
            relative.append(QDir(m_root).relativeFilePath(path));
        QCOMPARE(relative, (QStringList{
                               QStringLiteral("assets/icon-256.png"),
                               QStringLiteral("resources/myproj.png"),
                               QStringLiteral("assets/icon-16.png"),
                               QStringLiteral("icons/app.png"),
                               QStringLiteral("logo-banner.png"),
                           }));
    }

    void ignoresUnrelatedAndSkippedFiles()
    {
        writeImage(m_root + QStringLiteral("/photo.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/docs/screenshot.png"), 800, 600);
        writeImage(m_root + QStringLiteral("/node_modules/pkg/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/build/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/.cache/icon.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/a/b/c/d/e/icon.png"), 128, 128);
        QVERIFY(IconFinder::find(m_root).isEmpty());
    }

    void findsInGithubFolderAndRespectsLimit()
    {
        writeImage(m_root + QStringLiteral("/.github/logo.png"), 128, 128);
        writeImage(m_root + QStringLiteral("/icon.png"), 128, 128);
        const QStringList found = IconFinder::find(m_root);
        QCOMPARE(found.size(), 2);
        QCOMPARE(QFileInfo(found.first()).fileName(), QStringLiteral("icon.png"));
        QCOMPARE(IconFinder::find(m_root, 1).size(), 1);
    }

    void missingFolderFindsNothing()
    {
        QVERIFY(IconFinder::find(m_root + QStringLiteral("/missing")).isEmpty());
    }

    // svg comes from qtsvg and icns and webp from qtimageformats, which the setup scripts install.
    void readableSuffixesIncludeIconFormats()
    {
        const QStringList suffixes = IconFinder::readableSuffixes();
        for (const char *suffix : {"png", "ico", "svg", "icns", "webp"})
            QVERIFY2(suffixes.contains(QLatin1String(suffix)), suffix);
    }

private:
    QTemporaryDir m_tmp;
    QString m_root;
};

QTEST_GUILESS_MAIN(TestIconFinder)
#include "tst_iconfinder.moc"
