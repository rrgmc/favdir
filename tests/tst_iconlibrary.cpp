#include "model/Action.h"
#include "model/IconLibrary.h"
#include "ui/ActionIcon.h"
#include "ui/FolderIcon.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSet>
#include <QSvgRenderer>
#include <QTest>

#include <algorithm>

namespace {
// Whether any pixel of the picture is drawn.
bool isDrawn(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > 0)
                return true;
        }
    }
    return false;
}

// The most opaque colour of the picture.
QColor inkColor(const QPixmap &pixmap)
{
    const QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    QRgb best = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) > qAlpha(best))
                best = image.pixel(x, y);
        }
    }
    return QColor(best);
}
} // namespace

class TestIconLibrary : public QObject
{
    Q_OBJECT

private slots:
    void everyIconHasItsOwnId()
    {
        QVERIFY(IconLibrary::icons().size() > 5000);
        QSet<QString> ids;
        for (const IconLibrary::Icon &icon : IconLibrary::icons()) {
            QVERIFY2(!ids.contains(icon.id), qPrintable(icon.id));
            ids.insert(icon.id);
            QVERIFY2(!icon.title.isEmpty(), qPrintable(icon.id));
        }
    }

    // Qt can read and draw each of them.
    void everyIconDraws()
    {
        for (const IconLibrary::Icon &icon : IconLibrary::icons()) {
            QSvgRenderer renderer(IconLibrary::svg(icon, Qt::black));
            QVERIFY2(renderer.isValid(), qPrintable(icon.id));
            QImage image(24, 24, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            renderer.render(&painter);
            painter.end();
            QVERIFY2(isDrawn(image), qPrintable(icon.id));
        }
    }

    void searchFindsAiTools_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("id");
        QTest::newRow("claude") << "claude" << "brand:claude";
        QTest::newRow("chatgpt") << "ChatGPT" << "brand:openai";
        QTest::newRow("openai") << "openai" << "brand:openai";
        QTest::newRow("gemini") << "gemini" << "brand:googlegemini";
        QTest::newRow("antigravity") << "antigravity" << "brand:antigravity";
        QTest::newRow("line icon") << "square terminal" << "lucide:square-terminal";
    }

    void searchFindsAiTools()
    {
        QFETCH(QString, text);
        QFETCH(QString, id);
        const QList<const IconLibrary::Icon *> found = IconLibrary::search(text);
        QVERIFY(std::any_of(found.cbegin(), found.cend(),
                            [&id](const IconLibrary::Icon *icon) { return icon->id == id; }));
    }

    void searchOrder()
    {
        const QList<const IconLibrary::Icon *> found = IconLibrary::search(QStringLiteral("git"));
        QVERIFY(!found.isEmpty());
        QCOMPARE(found.first()->id, QStringLiteral("brand:git"));
        // "digit" is one of its keywords.
        QVERIFY(std::none_of(found.cbegin(), found.cend(), [](const IconLibrary::Icon *icon) {
            return icon->id == QStringLiteral("lucide:heading-1");
        }));
    }

    void searchWithoutText()
    {
        QCOMPARE(IconLibrary::search(QStringLiteral(" ")).size(), IconLibrary::icons().size());
        QVERIFY(IconLibrary::search(QStringLiteral("no such icon")).isEmpty());
    }

    // A logo keeps its colour, except where it would hardly show.
    void logoColor()
    {
        const auto ink = [](const char *id, const QColor &text, const QColor &background) {
            return inkColor(ActionIcon::pixmap(QString::fromLatin1(id), 48, 1, text, background));
        };
        QCOMPARE(ink("brand:claude", Qt::black, Qt::white), QColor(0xD9, 0x77, 0x57));
        QCOMPARE(ink("brand:openai", Qt::white, Qt::black), QColor(Qt::white));
        QCOMPARE(ink("lucide:square-terminal", Qt::blue, Qt::white), QColor(Qt::blue));
        QVERIFY(ActionIcon::pixmap(QStringLiteral("brand:nothing"), 48, 1, Qt::black, Qt::white)
                    .isNull());
    }

    // A folder row draws a bundled icon in the text color, and the box for an id it does not know.
    void folderIconDrawsBundled()
    {
        const auto painted = [](const char *source) {
            QImage image(48, 48, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            FolderIcon::paint(&painter, image.rect(), QString::fromLatin1(source), Qt::green,
                              Qt::blue, Qt::white, 1);
            painter.end();
            return inkColor(QPixmap::fromImage(image));
        };
        QCOMPARE(painted("lucide:folder"), QColor(Qt::blue));
        QCOMPARE(painted("brand:claude"), QColor(0xD9, 0x77, 0x57));
        QCOMPARE(painted("lucide:from-a-newer-version"), QColor(Qt::green));
        QCOMPARE(painted(""), QColor(Qt::green));
    }

    void everyIconHasAnId()
    {
        for (const IconLibrary::Icon &icon : IconLibrary::icons())
            QVERIFY2(IconLibrary::isId(icon.id), qPrintable(icon.id));
        QVERIFY(!IconLibrary::isId(QStringLiteral("assets/icon.png")));
        QVERIFY(!IconLibrary::isId({}));
    }

    void actionKeepsIcon()
    {
        Action a{QUuid::createUuid(), QStringLiteral("Claude"), QStringLiteral("claude")};
        QVERIFY(!a.toJson().contains(QStringLiteral("icon")));
        QVERIFY(!a.toJson().contains(QStringLiteral("iconOnly")));
        QCOMPARE(Action::fromJson(a.toJson()), a);
        a.icon = QStringLiteral("brand:claude");
        a.iconOnly = true;
        QCOMPARE(Action::fromJson(a.toJson()), a);
    }

    void hasLicenses()
    {
        QVERIFY(IconLibrary::licenses().contains(QStringLiteral("Lucide")));
    }
};

QTEST_MAIN(TestIconLibrary)
#include "tst_iconlibrary.moc"
