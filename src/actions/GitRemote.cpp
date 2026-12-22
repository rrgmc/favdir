#include "GitRemote.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>

namespace GitRemote {

namespace {

QString readText(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    // Config files are small; a cap keeps a stray huge file from stalling the menu.
    return QString::fromUtf8(file.read(1024 * 1024));
}

// The git directory a `.git` file points to ("gitdir: <path>"), relative to `dir`.
QString gitDirFromFile(const QString &gitFile, const QDir &dir)
{
    const QString text = readText(gitFile).trimmed();
    static const QLatin1String prefix("gitdir:");
    if (!text.startsWith(prefix))
        return {};
    const QString target = text.mid(prefix.size()).trimmed();
    return target.isEmpty() ? QString() : QDir::cleanPath(dir.absoluteFilePath(target));
}

// A config value without its quotes and trailing comment.
QString configValue(QString value)
{
    value = value.trimmed();
    if (value.startsWith(u'"')) {
        const qsizetype end = value.indexOf(u'"', 1);
        return end < 0 ? value.mid(1) : value.mid(1, end - 1);
    }
    static const QRegularExpression comment(QStringLiteral("\\s+[#;].*$"));
    return value.remove(comment).trimmed();
}

}  // namespace

QString configFile(const QString &folder)
{
    if (folder.isEmpty())
        return {};
    QDir dir(folder);
    if (!dir.exists())
        return {};
    dir.makeAbsolute();
    for (;;) {
        const QFileInfo dotGit(dir.filePath(QStringLiteral(".git")));
        QString gitDir;
        if (dotGit.isDir())
            gitDir = dotGit.absoluteFilePath();
        else if (dotGit.isFile())
            gitDir = gitDirFromFile(dotGit.absoluteFilePath(), dir);
        if (!gitDir.isEmpty()) {
            // A linked worktree keeps its config in the main repository's git directory.
            const QString common = readText(gitDir + QStringLiteral("/commondir")).trimmed();
            if (!common.isEmpty())
                gitDir = QDir::cleanPath(QDir(gitDir).absoluteFilePath(common));
            const QString config = gitDir + QStringLiteral("/config");
            return QFileInfo::exists(config) ? config : QString();
        }
        if (!dir.cdUp())
            return {};
    }
}

QList<QPair<QString, QString>> parseRemotes(const QString &configText)
{
    static const QRegularExpression section(
        QStringLiteral("^\\[\\s*remote\\s+\"((?:[^\"\\\\]|\\\\.)*)\"\\s*\\]"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression urlKey(QStringLiteral("^url\\s*=(.*)$"),
                                           QRegularExpression::CaseInsensitiveOption);

    QList<QPair<QString, QString>> result;
    QString current;  // The remote whose section we are in, or empty.
    bool inRemote = false;
    const QStringList lines = configText.split(u'\n');
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(u'[')) {
            const QRegularExpressionMatch m = section.match(line);
            inRemote = m.hasMatch();
            current = inRemote ? m.captured(1) : QString();
            continue;
        }
        if (!inRemote)
            continue;
        const QRegularExpressionMatch m = urlKey.match(line);
        if (!m.hasMatch())
            continue;
        // A remote may list several URLs; the first is the one git fetches from.
        const bool seen = std::any_of(result.cbegin(), result.cend(),
                                      [&](const auto &r) { return r.first == current; });
        if (!seen)
            result.append({current, configValue(m.captured(1))});
    }
    return result;
}

QUrl webUrl(const QString &remoteUrl)
{
    const QString text = remoteUrl.trimmed();
    QString scheme = QStringLiteral("https");
    QString host;
    QString path;
    int port = -1;

    if (text.contains(QLatin1String("://"))) {
        const QUrl url(text);
        if (!url.isValid())
            return {};
        const QString s = url.scheme().toLower();
        if (s == QLatin1String("http") || s == QLatin1String("https")) {
            scheme = s;
            port = url.port();
        } else if (s != QLatin1String("ssh") && s != QLatin1String("git")
                   && s != QLatin1String("git+ssh") && s != QLatin1String("ssh+git")) {
            return {};  // file://, ext::, and the like have no web page.
        }
        host = url.host();
        path = url.path();
    } else {
        // scp-like syntax: [user@]host:path. A host of one letter is a Windows drive.
        static const QRegularExpression scp(QStringLiteral("^(?:[^@/\\\\]+@)?([^:/\\\\]{2,}):(.+)$"));
        const QRegularExpressionMatch m = scp.match(text);
        if (!m.hasMatch())
            return {};
        host = m.captured(1);
        path = m.captured(2);
    }

    host = host.toLower();
    while (path.startsWith(u'/'))
        path.remove(0, 1);
    while (path.endsWith(u'/'))
        path.chop(1);
    if (path.endsWith(QLatin1String(".git")))
        path.chop(4);
    if (host.isEmpty() || path.isEmpty() || path.contains(QLatin1String("..")))
        return {};

    // Azure DevOps uses a different path over ssh than on the web.
    if (host == QLatin1String("ssh.dev.azure.com") || host == QLatin1String("vs-ssh.visualstudio.com")) {
        QStringList parts = path.split(u'/');
        if (parts.size() != 4 || parts.at(0) != QLatin1String("v3"))
            return {};
        if (host == QLatin1String("ssh.dev.azure.com")) {
            host = QStringLiteral("dev.azure.com");
            path = QStringLiteral("%1/%2/_git/%3").arg(parts.at(1), parts.at(2), parts.at(3));
        } else {
            host = parts.at(1) + QStringLiteral(".visualstudio.com");
            path = QStringLiteral("%1/_git/%2").arg(parts.at(2), parts.at(3));
        }
    }

    QUrl result;
    result.setScheme(scheme);
    result.setHost(host);
    if (port > 0)
        result.setPort(port);
    result.setPath(u'/' + path);
    return result.isValid() ? result : QUrl();
}

QString siteName(const QUrl &webUrl)
{
    const QString host = webUrl.host().toLower();
    const auto is = [&](QLatin1String domain) {
        return host == domain || host.endsWith(u'.' + domain);
    };
    if (is(QLatin1String("github.com")))
        return QStringLiteral("GitHub");
    if (is(QLatin1String("gitlab.com")) || host.startsWith(QLatin1String("gitlab.")))
        return QStringLiteral("GitLab");
    if (is(QLatin1String("bitbucket.org")))
        return QStringLiteral("Bitbucket");
    if (is(QLatin1String("dev.azure.com")) || is(QLatin1String("visualstudio.com")))
        return QStringLiteral("Azure DevOps");
    if (is(QLatin1String("codeberg.org")))
        return QStringLiteral("Codeberg");
    if (is(QLatin1String("sr.ht")))
        return QStringLiteral("SourceHut");
    return host;
}

bool hasRemote(const QString &folder)
{
    const QString config = configFile(folder);
    return !config.isEmpty() && !parseRemotes(readText(config)).isEmpty();
}

QList<Remote> remotes(const QString &folder)
{
    const QString config = configFile(folder);
    if (config.isEmpty())
        return {};
    QList<Remote> result;
    for (const auto &[name, url] : parseRemotes(readText(config))) {
        const QUrl web = webUrl(url);
        if (!web.isValid())
            continue;
        if (name == QLatin1String("origin"))
            result.prepend({name, web});
        else
            result.append({name, web});
    }
    return result;
}

}  // namespace GitRemote
