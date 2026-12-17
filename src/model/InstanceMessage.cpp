#include "model/InstanceMessage.h"

#include <QUrl>

namespace InstanceMessage {

namespace {
constexpr char ShowWord[] = "show";
constexpr char SelectWord[] = "select ";
} // namespace

QByteArray show()
{
    return QByteArray(ShowWord) + '\n';
}

QByteArray select(const QString &path)
{
    return show() + SelectWord + QUrl::toPercentEncoding(path) + '\n';
}

QList<Command> take(QByteArray *buffer)
{
    QList<Command> commands;
    qsizetype end;
    while ((end = buffer->indexOf('\n')) >= 0) {
        const QByteArray line = buffer->left(end).trimmed();
        buffer->remove(0, end + 1);
        if (line == ShowWord) {
            commands.append({Command::Kind::Show, {}});
        } else if (line.startsWith(SelectWord)) {
            const QString path = QUrl::fromPercentEncoding(line.mid(qsizetype(sizeof SelectWord) - 1));
            if (!path.isEmpty())
                commands.append({Command::Kind::Select, path});
        }
    }
    return commands;
}

} // namespace InstanceMessage
