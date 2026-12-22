#include "actions/GitPull.h"
#include "actions/GitRemote.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>

#include <memory>
#include <optional>

// Skips the test without git. Cloning is slow, so only the tests that pull do it.
#define CREATE_REPOSITORIES() \
    if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) \
        QSKIP("git is not installed"); \
    QVERIFY(createRepositories())

// Pulls between repositories in a temporary folder with the real git.
class TestGitPull : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        // Keep the user's git configuration out of the test. Git for Windows cannot read the null
        // device as a file.
        QVERIFY(m_config.open());
        qputenv("GIT_CONFIG_GLOBAL", QFile::encodeName(m_config.fileName()));
        qputenv("GIT_CONFIG_NOSYSTEM", "1");
        for (const char *who : {"AUTHOR", "COMMITTER"}) {
            qputenv((QByteArray("GIT_") + who + "_NAME").constData(), "Test");
            qputenv((QByteArray("GIT_") + who + "_EMAIL").constData(), "test@example.com");
        }
    }

    void pullsNewCommits()
    {
        CREATE_REPOSITORIES();
        QVERIFY(commit("one", "second.txt"));
        QVERIFY(git({"push", "origin", "HEAD"}, "one"));

        const GitPull::Result result = pull("two");
        QVERIFY2(result.succeeded, qPrintable(result.message));
        QVERIFY2(result.message.startsWith(QLatin1String("1 file changed")),
                 qPrintable(result.message));
        QVERIFY(QFile::exists(path("two/second.txt")));
    }

    void nothingToPull()
    {
        CREATE_REPOSITORIES();
        const GitPull::Result result = pull("two");
        QVERIFY2(result.succeeded, qPrintable(result.message));
        QVERIFY(!result.message.isEmpty());
    }

    // Both sides have a new commit: the pull fails and leaves the branch alone.
    void divergedBranchFails()
    {
        CREATE_REPOSITORIES();
        QVERIFY(commit("one", "second.txt"));
        QVERIFY(git({"push", "origin", "HEAD"}, "one"));
        QVERIFY(commit("two", "third.txt"));

        const GitPull::Result result = pull("two");
        QVERIFY(!result.succeeded);
        QVERIFY2(result.message.startsWith(QLatin1String("fatal:")), qPrintable(result.message));
        QVERIFY(!QFile::exists(path("two/second.txt")));
    }

    void missingFolderFails()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        const GitPull::Result result = pull("missing");
        QVERIFY(!result.succeeded);
        QVERIFY(!result.message.isEmpty());
    }

    void summaryLine_data()
    {
        QTest::addColumn<QString>("output");
        QTest::addColumn<QString>("expected");
        QTest::newRow("current") << "Already up to date.\n" << "Already up to date.";
        QTest::newRow("created file")
            << "Updating 1a2b3c4..5d6e7f8\nFast-forward\n 1 | 2 ++\n 1 file changed, 2 insertions(+)\n"
               " create mode 100644 1\n"
            << "1 file changed, 2 insertions(+)";
        QTest::newRow("empty") << "" << "";
    }

    void summaryLine()
    {
        QFETCH(QString, output);
        QTEST(GitPull::summary(output), "expected");
    }

    void failureText_data()
    {
        QTest::addColumn<QString>("errorOutput");
        QTest::addColumn<QString>("expected");
        QTest::newRow("diverged")
            << "From example.com:owner/repo\n   1a2b3c4..5d6e7f8  main       -> origin/main\n"
               " * [new branch]      x          -> origin/x\nhint: Diverging branches\nhint:\n"
               "fatal: Not possible to fast-forward, aborting.\n"
            << "fatal: Not possible to fast-forward, aborting.";
        QTest::newRow("rejected")
            << "From example.com:owner/repo\n ! [rejected]  v1 -> v1  (would clobber existing tag)\n"
            << "! [rejected] v1 -> v1 (would clobber existing tag)";
        QTest::newRow("access")
            << "Permission denied (publickey).\nfatal: Could not read from remote repository.\n"
            << "Permission denied (publickey). fatal: Could not read from remote repository.";
    }

    void failureText()
    {
        QFETCH(QString, errorOutput);
        QTEST(GitPull::failure(errorOutput), "expected");
    }

    void remoteIsNeeded()
    {
        CREATE_REPOSITORIES();
        // The remote is a local folder: it can be pulled, but it has no web page.
        QVERIFY(GitRemote::hasRemote(path("two")));
        QVERIFY(GitRemote::remotes(path("two")).isEmpty());
        QVERIFY(git({"init", "local"}));
        QVERIFY(!GitRemote::hasRemote(path("local")));
        QVERIFY(QDir(m_dir->path()).mkdir(QStringLiteral("plain")));
        QVERIFY(!GitRemote::hasRemote(path("plain")));
    }

private:
    QString path(const char *name) const { return m_dir->filePath(QString::fromLatin1(name)); }

    // A server repository with one commit, and its clones "one" and "two".
    bool createRepositories()
    {
        m_dir = std::make_unique<QTemporaryDir>();
        return m_dir->isValid() && git({"init", "--bare", "server"}) && git({"clone", "server", "one"})
               && commit("one", "first.txt") && git({"push", "origin", "HEAD"}, "one")
               && git({"clone", "server", "two"});
    }

    bool git(const QStringList &arguments, const char *folder = ".")
    {
        QProcess process;
        process.setWorkingDirectory(path(folder));
        process.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process.start(QStringLiteral("git"), arguments);
        return process.waitForFinished() && process.exitStatus() == QProcess::NormalExit
               && process.exitCode() == 0;
    }

    bool commit(const char *repository, const char *file)
    {
        QFile f(path(repository) + QLatin1Char('/') + QLatin1String(file));
        if (!f.open(QIODevice::WriteOnly) || f.write("text\n") < 0)
            return false;
        f.close();
        return git({"add", "."}, repository) && git({"commit", "-m", "change"}, repository);
    }

    GitPull::Result pull(const char *folder)
    {
        std::optional<GitPull::Result> result;
        GitPull::start(path(folder), [&result](const GitPull::Result &r) { result = r; });
        if (!QTest::qWaitFor([&result] { return result.has_value(); }, 30000))
            return {false, QStringLiteral("timed out")};
        return *result;
    }

    QTemporaryFile m_config;
    std::unique_ptr<QTemporaryDir> m_dir;
};

QTEST_GUILESS_MAIN(TestGitPull)
#include "tst_gitpull.moc"
