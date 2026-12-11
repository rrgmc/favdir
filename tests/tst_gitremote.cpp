#include "actions/GitRemote.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

namespace {
void writeFile(const QString &path, const QByteArray &text)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

const QByteArray Config = R"([core]
	bare = false
[remote "origin"]
	url = git@github.com:owner/repo.git
	fetch = +refs/heads/*:refs/remotes/origin/*
[branch "master"]
	url = not-a-remote
[remote "mirror"]
	url = https://gitlab.com/group/sub/repo.git
[remote "local"]
	url = /srv/git/repo.git
)";
}  // namespace

class TestGitRemote : public QObject
{
    Q_OBJECT

private slots:
    void webUrl_data()
    {
        QTest::addColumn<QString>("remote");
        QTest::addColumn<QString>("web");
        QTest::newRow("scp") << "git@github.com:owner/repo.git" << "https://github.com/owner/repo";
        QTest::newRow("scp no user") << "github.com:owner/repo" << "https://github.com/owner/repo";
        QTest::newRow("https") << "https://github.com/owner/repo.git"
                               << "https://github.com/owner/repo";
        QTest::newRow("https user") << "https://user:token@gitlab.com/group/sub/repo.git/"
                                    << "https://gitlab.com/group/sub/repo";
        QTest::newRow("http port") << "http://git.example.com:8080/team/repo"
                                   << "http://git.example.com:8080/team/repo";
        QTest::newRow("ssh port") << "ssh://git@git.example.com:2222/team/repo.git"
                                  << "https://git.example.com/team/repo";
        QTest::newRow("upper host") << "git@GitHub.com:Owner/Repo.git"
                                    << "https://github.com/Owner/Repo";
        QTest::newRow("azure ssh") << "git@ssh.dev.azure.com:v3/org/proj/repo"
                                   << "https://dev.azure.com/org/proj/_git/repo";
        QTest::newRow("azure vs ssh") << "org@vs-ssh.visualstudio.com:v3/org/proj/repo"
                                      << "https://org.visualstudio.com/proj/_git/repo";
        QTest::newRow("azure https") << "https://org@dev.azure.com/org/proj/_git/repo"
                                     << "https://dev.azure.com/org/proj/_git/repo";
        QTest::newRow("unix path") << "/srv/git/repo.git" << "";
        QTest::newRow("relative path") << "../repo" << "";
        QTest::newRow("windows path") << "C:/git/repo.git" << "";
        QTest::newRow("windows backslash") << "C:\\git\\repo" << "";
        QTest::newRow("file url") << "file:///srv/git/repo.git" << "";
        QTest::newRow("no path") << "https://github.com/" << "";
        QTest::newRow("empty") << "" << "";
    }

    void webUrl()
    {
        QFETCH(QString, remote);
        QFETCH(QString, web);
        const QUrl url = GitRemote::webUrl(remote);
        QCOMPARE(url.isValid() ? url.toString() : QString(), web);
    }

    void siteName()
    {
        QCOMPARE(GitRemote::siteName(QUrl("https://github.com/a/b")), QStringLiteral("GitHub"));
        QCOMPARE(GitRemote::siteName(QUrl("https://gitlab.com/a/b")), QStringLiteral("GitLab"));
        QCOMPARE(GitRemote::siteName(QUrl("https://gitlab.example.com/a/b")),
                 QStringLiteral("GitLab"));
        QCOMPARE(GitRemote::siteName(QUrl("https://bitbucket.org/a/b")),
                 QStringLiteral("Bitbucket"));
        QCOMPARE(GitRemote::siteName(QUrl("https://dev.azure.com/o/p/_git/r")),
                 QStringLiteral("Azure DevOps"));
        QCOMPARE(GitRemote::siteName(QUrl("https://codeberg.org/a/b")), QStringLiteral("Codeberg"));
        QCOMPARE(GitRemote::siteName(QUrl("https://git.example.com/a/b")),
                 QStringLiteral("git.example.com"));
        QCOMPARE(GitRemote::siteName(QUrl("https://notgithub.com/a/b")),
                 QStringLiteral("notgithub.com"));
    }

    void parseRemotes()
    {
        const auto remotes = GitRemote::parseRemotes(QString::fromUtf8(
            Config + "[remote \"q\"]\n\turl = \"https://x.org/a/b\" ; note\n\turl = second\n"));
        QCOMPARE(remotes.size(), 4);
        QCOMPARE(remotes.at(0).first, QStringLiteral("origin"));
        QCOMPARE(remotes.at(0).second, QStringLiteral("git@github.com:owner/repo.git"));
        QCOMPARE(remotes.at(1).first, QStringLiteral("mirror"));
        QCOMPARE(remotes.at(2).first, QStringLiteral("local"));
        QCOMPARE(remotes.at(3).second, QStringLiteral("https://x.org/a/b"));
    }

    void remotesFromRepository()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QDir root(tmp.path());
        QVERIFY(root.mkpath(QStringLiteral(".git")));
        QVERIFY(root.mkpath(QStringLiteral("src/deep")));
        // origin comes first even when the config lists it later.
        writeFile(root.filePath(QStringLiteral(".git/config")),
                  "[remote \"upstream\"]\n\turl = https://bitbucket.org/team/repo\n" + Config);

        const auto remotes = GitRemote::remotes(root.filePath(QStringLiteral("src/deep")));
        QCOMPARE(remotes.size(), 3);  // The local path has no web page.
        QCOMPARE(remotes.at(0).name, QStringLiteral("origin"));
        QCOMPARE(remotes.at(0).webUrl, QUrl("https://github.com/owner/repo"));
        QCOMPARE(remotes.at(1).name, QStringLiteral("upstream"));
        QCOMPARE(remotes.at(2).name, QStringLiteral("mirror"));
    }

    void remotesFromLinkedWorktree()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QDir root(tmp.path());
        QVERIFY(root.mkpath(QStringLiteral("main/.git/worktrees/wt")));
        QVERIFY(root.mkpath(QStringLiteral("wt")));
        writeFile(root.filePath(QStringLiteral("main/.git/config")), Config);
        writeFile(root.filePath(QStringLiteral("main/.git/worktrees/wt/commondir")), "../..\n");
        writeFile(root.filePath(QStringLiteral("wt/.git")), "gitdir: ../main/.git/worktrees/wt\n");

        const auto remotes = GitRemote::remotes(root.filePath(QStringLiteral("wt")));
        QCOMPARE(remotes.size(), 2);
        QCOMPARE(remotes.at(0).webUrl, QUrl("https://github.com/owner/repo"));
    }

    void noRepository()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        // A temporary folder may sit inside a repository on some machines; compare with the
        // parent's answer instead of assuming none.
        QCOMPARE(GitRemote::configFile(tmp.path()),
                 GitRemote::configFile(QFileInfo(tmp.path()).absolutePath()));
        QVERIFY(GitRemote::remotes(tmp.filePath(QStringLiteral("missing"))).isEmpty());
        QVERIFY(GitRemote::remotes(QString()).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestGitRemote)
#include "tst_gitremote.moc"
