#pragma once

#include <QString>

#include <functional>

// Runs `git pull --ff-only` in a folder, in the background. It only moves the branch forward: when
// the local and the remote branch have both changed, it fails instead of merging.
namespace GitPull {

struct Result
{
    bool succeeded = false;
    QString message;  // one line: what changed, or why the pull failed
};

using Handler = std::function<void(const Result &result)>;

// Calls `onFinished` once: when the pull ends, or before returning if git cannot be started.
// git and ssh never wait for a password that nobody can type; the pull fails instead.
void start(const QString &folder, const Handler &onFinished);

// The line of git's standard output that says what the pull did, such as "2 files changed, 5
// insertions(+)" or "Already up to date.".
QString summary(const QString &output);

// git's standard error without its hints and its list of fetched branches, as one line.
QString failure(const QString &errorOutput);

} // namespace GitPull
