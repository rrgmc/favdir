#include "model/InstanceMessage.h"

#include <QTest>

using InstanceMessage::Command;

class TestInstanceMessage : public QObject
{
    Q_OBJECT

private slots:
    void showRoundTrips()
    {
        QByteArray buffer = InstanceMessage::show();
        QCOMPARE(InstanceMessage::take(&buffer), (QList<Command>{{Command::Kind::Show, {}}}));
        QVERIFY(buffer.isEmpty());
    }

    // A path with spaces, a newline and non-ASCII letters comes back whole, after a "show" line
    // for running copies that know nothing else.
    void selectRoundTrips()
    {
        const QString path = QStringLiteral("C:/My Projects/ação\nnext");
        QByteArray buffer = InstanceMessage::select(path);
        QVERIFY(buffer.startsWith("show\n"));
        QCOMPARE(InstanceMessage::take(&buffer),
                 (QList<Command>{{Command::Kind::Show, {}}, {Command::Kind::Select, path}}));
    }

    // A line read in parts is taken once it is complete.
    void partialLineWaits()
    {
        const QByteArray message = InstanceMessage::select(QStringLiteral("/tmp/a"));
        const qsizetype cut = message.size() - 3;
        QByteArray buffer = message.left(cut);
        QCOMPARE(InstanceMessage::take(&buffer).size(), 1);  // the "show" line only
        buffer.append(message.mid(cut));
        QCOMPARE(InstanceMessage::take(&buffer),
                 (QList<Command>{{Command::Kind::Select, QStringLiteral("/tmp/a")}}));
        QVERIFY(buffer.isEmpty());
    }

    void unknownAndEmptyLinesIgnored()
    {
        QByteArray buffer = "hello\nselect \n\r\nshow\r\n";
        QCOMPARE(InstanceMessage::take(&buffer), (QList<Command>{{Command::Kind::Show, {}}}));
    }
};

QTEST_GUILESS_MAIN(TestInstanceMessage)
#include "tst_instancemessage.moc"
