#include "ActionRunner.h"

#include "WatchedProcess.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <userenv.h>
#endif

namespace ActionRunner {

namespace {
QString tr(const char *text)
{
    return QCoreApplication::translate("ActionRunner", text);
}

// Starts a shell command and reports a non-zero exit through `onFailure`.
bool startWatched(QProcess *process, const QString &actionName,
                  const FailureHandler &onFailure, QString *error)
{
    const auto report = [actionName, onFailure](const WatchedProcess::Outcome &outcome) {
        if (!onFailure || outcome.succeeded())
            return;
        QString message = outcome.crashed ? tr("\"%1\" stopped unexpectedly.").arg(actionName)
                                          : tr("\"%1\" failed with exit code %2.")
                                                .arg(actionName)
                                                .arg(outcome.exitCode);
        const QString output = WatchedProcess::oneLine(outcome.errorOutput);
        if (!output.isEmpty())
            message += QLatin1Char(' ') + output;
        onFailure(message);
    };
    return WatchedProcess::start(process, WatchedProcess::Output::Discard, report, error);
}
} // namespace

QProcessEnvironment environmentForActions()
{
#ifdef Q_OS_WIN
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &token))
        return QProcessEnvironment::systemEnvironment();
    void *block = nullptr;
    const bool created = CreateEnvironmentBlock(&block, token, FALSE);
    CloseHandle(token);
    if (!created)
        return QProcessEnvironment::systemEnvironment();

    // The block is a list of NAME=value strings, ended by an empty string. Entries that start
    // with '=' (such as "=C:=C:\") hold per-drive directories, not variables.
    QProcessEnvironment env;
    for (auto *entry = static_cast<const wchar_t *>(block); *entry; entry += wcslen(entry) + 1) {
        const QString text = QString::fromWCharArray(entry);
        const qsizetype equals = text.indexOf(QLatin1Char('='), 1);
        if (text.startsWith(QLatin1Char('=')) || equals < 0)
            continue;
        env.insert(text.left(equals), text.mid(equals + 1));
    }
    DestroyEnvironmentBlock(block);
    return env;
#else
    return QProcessEnvironment::systemEnvironment();
#endif
}

QString findProgram(const QString &program, const QProcessEnvironment &env)
{
#ifdef Q_OS_WIN
    // Windows looks for the program on favdir's own PATH, which may be out of date.
    if (!program.contains(QLatin1Char('/')) && !program.contains(QLatin1Char('\\'))) {
        const QString found = QStandardPaths::findExecutable(
            program, env.value(QStringLiteral("PATH")).split(QLatin1Char(';'), Qt::SkipEmptyParts));
        if (!found.isEmpty())
            return found;
    }
#else
    Q_UNUSED(env);
#endif
    return program;
}

QString expand(const QString &command, const Folder &folder)
{
    static const QRegularExpression placeholder(QStringLiteral(R"(\{(path|name)(:url)?\})"));

    QString result;
    qsizetype last = 0;
    for (const QRegularExpressionMatch &match : placeholder.globalMatch(command)) {
        result += QStringView(command).mid(last, match.capturedStart() - last);
        QString value = match.capturedView(1) == QLatin1String("path")
                            ? QDir::toNativeSeparators(folder.path)
                            : folder.name;
        if (match.hasCaptured(2))
            value = QString::fromLatin1(QUrl::toPercentEncoding(value));
        result += value;
        last = match.capturedEnd();
    }
    result += QStringView(command).mid(last);
    return result;
}

std::optional<Invocation> prepare(const Action &action, const Folder &folder, QString *error)
{
    const QString command = action.command.trimmed();
    if (command.isEmpty()) {
        if (error)
            *error = tr("The action \"%1\" has no command.").arg(action.name);
        return std::nullopt;
    }

    Invocation inv;
    inv.workingDirectory = folder.path;

    if (command == QLatin1String(Action::OpenCommand)) {
        inv.kind = Invocation::Kind::OpenFolder;
        return inv;
    }

    const QString expanded = expand(command, folder);
    if (action.shell) {
#ifdef Q_OS_WIN
        inv.program = QStringLiteral("cmd.exe");
        inv.nativeArguments = QStringLiteral("/c ") + expanded;
#else
        inv.program = QStringLiteral("/bin/sh");
        inv.arguments = {QStringLiteral("-c"), expanded};
#endif
        return inv;
    }

    QStringList parts = QProcess::splitCommand(expanded);
    if (parts.isEmpty()) {
        if (error)
            *error = tr("The command of \"%1\" could not be parsed.").arg(action.name);
        return std::nullopt;
    }
    inv.program = parts.takeFirst();
    inv.arguments = parts;
    return inv;
}

bool run(const Action &action, const Folder &folder, QString *error,
         const FailureHandler &onFailure)
{
    if (!QFileInfo(folder.path).isDir()) {
        if (error)
            *error = tr("The folder \"%1\" does not exist.").arg(QDir::toNativeSeparators(folder.path));
        return false;
    }

    const std::optional<Invocation> inv = prepare(action, folder, error);
    if (!inv)
        return false;

    if (inv->kind == Invocation::Kind::OpenFolder) {
        if (QDesktopServices::openUrl(QUrl::fromLocalFile(folder.path)))
            return true;
        if (error)
            *error = tr("The folder could not be opened.");
        return false;
    }

    const QProcessEnvironment env = environmentForActions();
    auto process = std::make_unique<QProcess>();
    process->setProgram(inv->nativeArguments.isEmpty() ? findProgram(inv->program, env)
                                                   : inv->program);
    process->setProcessEnvironment(env);
    process->setArguments(inv->arguments);
    process->setWorkingDirectory(inv->workingDirectory);
#ifdef Q_OS_WIN
    if (!inv->nativeArguments.isEmpty())
        process->setNativeArguments(inv->nativeArguments);
#endif
    if (action.shell)
        return startWatched(process.release(), action.name, onFailure, error);

    if (process->startDetached())
        return true;
    if (error)
        *error = tr("\"%1\" could not be started: %2").arg(inv->program, process->errorString());
    return false;
}

} // namespace ActionRunner
