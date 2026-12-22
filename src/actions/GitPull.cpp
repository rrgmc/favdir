#include "GitPull.h"

#include "ActionRunner.h"
#include "WatchedProcess.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

#include <memory>

namespace GitPull {

namespace {
QString tr(const char *text)
{
    return QCoreApplication::translate("GitPull", text);
}

QProcessEnvironment environment()
{
    QProcessEnvironment env = ActionRunner::environmentForActions();
    // Without these, git and ssh could wait for ever for input on a console nobody sees. A
    // credential helper, an ssh agent or an SSH_ASKPASS program still works.
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
#ifdef Q_OS_MACOS
    // Apps started from the Dock do not get the shell's PATH, but git may need tools from
    // Homebrew, such as git-lfs.
    QStringList path = env.value(QStringLiteral("PATH")).split(u':', Qt::SkipEmptyParts);
    for (const QString &dir : {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin")}) {
        if (!path.contains(dir))
            path.append(dir);
    }
    env.insert(QStringLiteral("PATH"), path.join(u':'));
#endif
    return env;
}
} // namespace

void start(const QString &folder, const Handler &onFinished)
{
    if (!QFileInfo(folder).isDir()) {
        onFinished({false, tr("The folder \"%1\" does not exist.")
                               .arg(QDir::toNativeSeparators(folder))});
        return;
    }

    const QProcessEnvironment env = environment();
    auto process = std::make_unique<QProcess>();
    process->setProgram(ActionRunner::findProgram(QStringLiteral("git"), env));
    process->setArguments({QStringLiteral("pull"), QStringLiteral("--ff-only")});
    process->setProcessEnvironment(env);
    process->setWorkingDirectory(folder);

    const auto report = [onFinished](const WatchedProcess::Outcome &outcome) {
        if (outcome.succeeded()) {
            onFinished({true, summary(outcome.output)});
            return;
        }
        const QString reason = failure(outcome.errorOutput);
        onFinished({false, reason.isEmpty()
                               ? tr("git failed with exit code %1.").arg(outcome.exitCode)
                               : reason});
    };
    QString error;
    if (!WatchedProcess::start(process.release(), WatchedProcess::Output::Keep, report, &error))
        onFinished({false, error});
}

QString summary(const QString &output)
{
    // " 2 files changed, 5 insertions(+)". It is not always the last line: lines about created and
    // deleted files follow it. Lines about one file have a "|".
    static const QRegularExpression changes(QStringLiteral("^ \\d+ [^|]*$"));
    QString last;
    const QStringList lines = output.split(u'\n');
    for (const QString &line : lines) {
        if (changes.match(line).hasMatch())
            return WatchedProcess::oneLine(line);
        if (!line.trimmed().isEmpty())
            last = line;
    }
    return WatchedProcess::oneLine(last);
}

QString failure(const QString &errorOutput)
{
    // "   1a2b3c4..5d6e7f8  main -> origin/main", but not " ! [rejected] ...", which is an error.
    static const QRegularExpression fetchedRef(QStringLiteral("^ [^!].* -> "));
    QStringList kept;
    const QStringList lines = errorOutput.split(u'\n');
    for (const QString &line : lines) {
        if (!line.startsWith(QLatin1String("hint:")) && !line.startsWith(QLatin1String("From "))
            && !fetchedRef.match(line).hasMatch())
            kept.append(line);
    }
    return WatchedProcess::oneLine(kept.join(u'\n'));
}

} // namespace GitPull
