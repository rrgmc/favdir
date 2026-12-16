// WindowPlacement: one name per monitor setup, and a saved geometry kept on the screens there are,
// also on a screen left of the primary one, at negative coordinates.
#include "ui/WindowPlacement.h"

#include <QTest>

class TestWindowPlacement : public QObject
{
    Q_OBJECT

private slots:
    void setupKey()
    {
        const QRect primary(0, 0, 3440, 1440);
        const QRect left(-2560, 0, 2560, 1080);
        QCOMPARE(WindowPlacement::setupKey({primary, left}),
                 QStringLiteral("2560x1080-2560+0,3440x1440+0+0"));
        // The order the screens come in does not matter.
        QCOMPARE(WindowPlacement::setupKey({left, primary}),
                 WindowPlacement::setupKey({primary, left}));
        // With the primary monitor switched away, the setup is another one.
        QCOMPARE(WindowPlacement::setupKey({QRect(0, 0, 2560, 1080)}),
                 QStringLiteral("2560x1080+0+0"));
    }

    void placed_data()
    {
        QTest::addColumn<QRect>("saved");
        QTest::addColumn<QList<QRect>>("available");
        QTest::addColumn<QRect>("expected");

        const QRect primary(0, 0, 3440, 1392);
        const QRect left(-2560, 0, 2560, 1032);
        const QList<QRect> both{primary, left};

        QTest::newRow("on the primary screen") << QRect(1000, 385, 1055, 810) << both
                                               << QRect(1000, 385, 1055, 810);
        QTest::newRow("on the left screen") << QRect(-2000, 100, 1000, 700) << both
                                            << QRect(-2000, 100, 1000, 700);
        // With the primary monitor switched away, the left one is the primary, at the origin.
        const QList<QRect> leftAlone{QRect(0, 0, 2560, 1032)};
        QTest::newRow("primary switched away, kept inside")
            << QRect(1000, 385, 1055, 810) << leftAlone << QRect(1000, 214, 1055, 810);
        QTest::newRow("screen gone, centred on the primary")
            << QRect(-2000, 100, 1000, 700) << leftAlone << QRect(780, 166, 1000, 700);
        QTest::newRow("too tall for the screen") << QRect(-2000, 100, 1000, 1200) << both
                                                 << QRect(-2000, 31, 1000, 993);
        QTest::newRow("past the right edge") << QRect(3000, 200, 800, 600) << both
                                             << QRect(2632, 200, 800, 600);
        QTest::newRow("title bar above the top") << QRect(500, 5, 800, 600) << both
                                                 << QRect(500, 31, 800, 600);
        // The centre below the left screen: it goes to the screen it overlaps most.
        QTest::newRow("centre on no screen") << QRect(-900, 900, 1000, 400) << both
                                             << QRect(-1008, 624, 1000, 400);
    }

    void placed()
    {
        QFETCH(QRect, saved);
        QFETCH(QList<QRect>, available);
        QFETCH(QRect, expected);
        const QMargins frame(8, 31, 8, 8);
        QCOMPARE(WindowPlacement::placed(saved, available, frame), expected);
    }
};

QTEST_GUILESS_MAIN(TestWindowPlacement)
#include "tst_windowplacement.moc"
