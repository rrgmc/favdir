#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// What a second favdir process tells the running one over the SingleInstance socket: one
// command per line, so a reader can act on each line as it arrives.
//
//   show               show the window
//   select <path>      show the window with the folder at <path> selected, or offer to add it;
//                      the path is percent-encoded UTF-8, so a newline or a space in it is safe
//
// A reader ignores lines it does not know, and favdir 1.14 and older only look for "show", so
// select() starts with a "show" line: an older running copy at least comes forward.
namespace InstanceMessage {

struct Command {
    enum class Kind { Show, Select };
    Kind kind = Kind::Show;
    QString path;  // Select only

    bool operator==(const Command &) const = default;
};

QByteArray show();
QByteArray select(const QString &path);

// Splits complete lines off the front of `buffer` and returns their commands; a trailing partial
// line stays in `buffer` for the next read.
QList<Command> take(QByteArray *buffer);

} // namespace InstanceMessage
