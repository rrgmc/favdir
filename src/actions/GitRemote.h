#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

// The web pages of the git remotes of a folder, read from the repository's config file without
// running git, so the context menu can offer "Open on GitHub" and "Git pull".
namespace GitRemote {

struct Remote
{
    QString name;  // "origin"
    QUrl webUrl;   // https://github.com/owner/repo
};

// The git config file of the repository that holds `folder` (the folder itself or one of its
// parents). Follows a `.git` file (worktrees, submodules) to the shared config. Empty if none.
QString configFile(const QString &folder);

// The remotes of the repository that holds `folder` with a web page, `origin` first.
QList<Remote> remotes(const QString &folder);

// Whether the repository that holds `folder` has a remote of any kind, also one without a web page,
// such as a folder on a server. False outside a repository.
bool hasRemote(const QString &folder);

// The remotes in the text of a git config file, in order of appearance (no web URL filtering).
QList<QPair<QString, QString>> parseRemotes(const QString &configText);

// The web page of a remote URL (https, ssh, scp-like `git@host:owner/repo.git`). Invalid for
// local paths and file URLs.
QUrl webUrl(const QString &remoteUrl);

// A short name for the site of a web URL: "GitHub", "GitLab", "Bitbucket", "Azure DevOps",
// "Codeberg", or else the host name.
QString siteName(const QUrl &webUrl);

}  // namespace GitRemote
