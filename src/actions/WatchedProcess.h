#pragma once

#include <QString>

#include <functional>

class QProcess;

// Runs a command in the background and reports how it ended.
namespace WatchedProcess {

struct Outcome
{
    bool crashed = false;
    int exitCode = 0;
    QString output;       // standard output, only with Output::Keep
    QString errorOutput;  // standard error

    bool succeeded() const { return !crashed && exitCode == 0; }
};

// Whether standard output is kept for the outcome. A command that may run for long, such as a dev
// server, should discard it.
enum class Output { Discard, Keep };

using Handler = std::function<void(const Outcome &outcome)>;

// Starts `process`, whose program, arguments, environment and folder are set, without standard
// input and without a console window. Takes ownership of it. Calls `onFinished` when it ends.
// Returns false and sets `error` when it cannot be started.
bool start(QProcess *process, Output output, const Handler &onFinished, QString *error = nullptr);

// `text` as one line, shortened for the status bar.
QString oneLine(const QString &text);

} // namespace WatchedProcess
