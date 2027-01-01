#include "IconFinder.h"

#include "AndroidIcon.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>

#include <algorithm>

namespace {

constexpr int MaxDepth = 6;             // folder levels below the root that are searched
constexpr int MaxEntries = 20000;       // files and folders looked at, at most
constexpr qint64 MaxFileSize = 4 << 20; // bigger images are pictures, not icons

// Folders that hold build output, dependencies or caches: never where a project keeps its icon,
// and often the largest part of a folder.
bool isSkippedFolder(const QString &name)
{
    static const QSet<QString> names{
        QStringLiteral("node_modules"), QStringLiteral("bower_components"),
        QStringLiteral("vendor"),       QStringLiteral("build"),
        QStringLiteral("builds"),       QStringLiteral("dist"),
        QStringLiteral("out"),          QStringLiteral("target"),
        QStringLiteral("bin"),          QStringLiteral("obj"),
        QStringLiteral("venv"),         QStringLiteral("env"),
        QStringLiteral("__pycache__"),  QStringLiteral("pods"),
        QStringLiteral("deriveddata"),  QStringLiteral("third_party"),
        QStringLiteral("thirdparty"),   QStringLiteral("external"),
        QStringLiteral("_deps"),        QStringLiteral("deps"),
        QStringLiteral("site-packages"), QStringLiteral("coverage"),
        QStringLiteral("tmp"),          QStringLiteral("temp"),
        QStringLiteral("cache"),
    };
    const QString lower = name.toLower();
    if (lower.startsWith(QLatin1Char('.')))
        return lower != QLatin1String(".github");
    return names.contains(lower) || lower.startsWith(QLatin1String("cmake-build"))
           || lower.startsWith(QLatin1String("build-"));
}

// Lower case, letters and digits only: "App_Icon" and "app-icon" both become "appicon".
QString key(const QString &text)
{
    QString result;
    for (const QChar c : text.toLower()) {
        if (c.isLetterOrNumber())
            result.append(c);
    }
    return result;
}

// The file name without its size suffix: "icon-256", "icon_512x512@2x" and "logo.32" give "icon"
// and "logo".
QString stem(const QString &completeBaseName)
{
    static const QRegularExpression sizeSuffix(
        QStringLiteral("[-_.@ ]?(\\d+x\\d+|\\d+|\\d+x)$"), QRegularExpression::CaseInsensitiveOption);
    QString s = completeBaseName;
    for (int i = 0; i < 3; ++i) {
        const QString shorter = QString(s).remove(sizeSuffix);
        if (shorter == s || shorter.isEmpty())
            break;
        s = shorter;
    }
    return key(s);
}

int nameScore(const QString &name, const QString &folderKey)
{
    if (name == QLatin1String("icon") || name == QLatin1String("appicon")
        || name == QLatin1String("applicationicon"))
        return 100;
    // Android's launcher icon: ic_launcher, in res/mipmap-*.
    if (name == QLatin1String("iclauncher") || name == QLatin1String("launcher")
        || name == QLatin1String("launchericon"))
        return 95;
    if (!folderKey.isEmpty() && name == folderKey)
        return 90;
    if (name == QLatin1String("logo") || name == QLatin1String("applogo"))
        return 85;
    if (name == QLatin1String("favicon"))
        return 70;
    if (name.contains(QLatin1String("icon")) || name.contains(QLatin1String("launcher")))
        return 60;
    if (name.contains(QLatin1String("logo")))
        return 55;
    return 0;
}

bool hasWordToAvoid(const QString &name)
{
    // Images whose names say they are not the icon itself, or only a layer or variant of it.
    static const QStringList words{
        QStringLiteral("screenshot"), QStringLiteral("banner"),     QStringLiteral("background"),
        QStringLiteral("splash"),     QStringLiteral("foreground"), QStringLiteral("monochrome"),
        QStringLiteral("tray"),       QStringLiteral("badge"),      QStringLiteral("social"),
        QStringLiteral("preview"),    QStringLiteral("header"),     QStringLiteral("cover"),
    };
    return std::any_of(words.cbegin(), words.cend(),
                       [&name](const QString &w) { return name.contains(w); });
}

bool isTestFolder(const QString &name)
{
    static const QSet<QString> names{
        QStringLiteral("test"),    QStringLiteral("tests"),    QStringLiteral("testdata"),
        QStringLiteral("fixtures"), QStringLiteral("example"), QStringLiteral("examples"),
        QStringLiteral("sample"),  QStringLiteral("samples"),  QStringLiteral("demo"),
    };
    return names.contains(name.toLower());
}

// Android vector drawables and adaptive icons (XML), which AndroidIcon draws: scalable, but
// drawn by favdir's own reading of the format, so below a large bitmap of the same icon.
constexpr int AndroidXmlScore = 12;

// docs/icon.png or docs/icon.svg at the root: the standard place where repositories keep a copy of
// their icon for tools like this one. Enough to beat any image found by its name.
constexpr int StandardPlaceScore = 100;

bool isStandardPlace(const QString &relativePath)
{
    return relativePath == QLatin1String("docs/icon.png")
           || relativePath == QLatin1String("docs/icon.svg");
}

// The icon format of the system favdir runs on comes before the other one, so a project with
// both shows its .ico on Windows and its .icns on macOS.
int formatScore(const QString &suffix)
{
    static const bool macOS = QSysInfo::productType() == QLatin1String("macos");
    if (suffix == QLatin1String("ico"))
        return macOS ? 8 : 10;
    if (suffix == QLatin1String("icns"))
        return macOS ? 10 : 8;
    if (suffix == QLatin1String("svg") || suffix == QLatin1String("svgz"))
        return 10;
    if (suffix == QLatin1String("png"))
        return 6;
    return 0;
}

// By the largest image in the file: an .ico or .icns holds several sizes.
int sizeScore(const QString &path)
{
    QSize size;
    for (const QSize &s : IconFinder::imageSizes(path)) {
        if (std::min(s.width(), s.height()) > std::min(size.width(), size.height()))
            size = s;
    }
    if (!size.isValid() || size.isEmpty())
        return 0;
    const int small = std::min(size.width(), size.height());
    const int large = std::max(size.width(), size.height());
    int score = 0;
    if (large * 4 > small * 5)  // wider or taller than 5:4: a banner or a picture
        score -= 30;
    if (small >= 128)
        score += 12;
    else if (small >= 64)
        score += 8;
    else if (small >= 32)
        score += 2;
    else
        score -= 10;
    return score;
}

struct Candidate
{
    QString path;
    int score = 0;
    int depth = 0;
};

} // namespace

QList<QSize> IconFinder::imageSizes(const QString &path)
{
    QImageReader reader(path);
    const int count = std::max(reader.imageCount(), 1);
    QList<QSize> sizes;
    for (int i = 0; i < count; ++i) {
        QImageReader one(path);
        if (i > 0 && !one.jumpToImage(i)) {
            sizes.append(QSize());
            continue;
        }
        QSize size = one.size();
        if (!size.isValid())  // ICNS tells the size only by decoding the image
            size = one.read().size();
        sizes.append(size);
    }
    return sizes;
}

QStringList IconFinder::readableSuffixes()
{
    static const QStringList iconFormats{
        QStringLiteral("png"),  QStringLiteral("svg"), QStringLiteral("svgz"),
        QStringLiteral("ico"),  QStringLiteral("icns"), QStringLiteral("webp"),
        QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("gif"),
        QStringLiteral("bmp"),
    };
    QSet<QString> supported;
    for (const QByteArray &format : QImageReader::supportedImageFormats())
        supported.insert(QString::fromLatin1(format).toLower());
    QStringList result;
    for (const QString &suffix : iconFormats) {
        if (supported.contains(suffix))
            result.append(suffix);
    }
    return result;
}

QStringList IconFinder::find(const QString &folder, int limit)
{
    const QFileInfo rootInfo(folder);
    if (!rootInfo.isDir())
        return {};
    const QString root = rootInfo.absoluteFilePath();
    const QString folderKey = key(rootInfo.fileName());
    const QSet<QString> suffixes = [] {
        const QStringList list = readableSuffixes();
        return QSet<QString>(list.cbegin(), list.cend());
    }();

    struct Pending
    {
        QString path;
        int depth;
        bool iconFolder;  // an ancestor below the root is named like icon or logo
        bool testFolder;  // an ancestor below the root holds tests or examples
    };
    QQueue<Pending> queue;
    queue.enqueue({root, 0, false, false});
    QList<Candidate> candidates;
    int seen = 0;

    // Breadth first, so the limit on work cuts the deepest folders first.
    while (!queue.isEmpty() && seen < MaxEntries) {
        const Pending dir = queue.dequeue();
        const QFileInfoList entries = QDir(dir.path).entryInfoList(
            QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden | QDir::NoSymLinks,
            QDir::Name);
        for (const QFileInfo &entry : entries) {
            if (++seen > MaxEntries)
                break;
            if (entry.isDir()) {
                if (dir.depth >= MaxDepth || entry.isJunction() || isSkippedFolder(entry.fileName()))
                    continue;
                const QString name = key(entry.fileName());
                queue.enqueue({entry.absoluteFilePath(), dir.depth + 1,
                               dir.iconFolder || name.contains(QLatin1String("icon"))
                                   || name.contains(QLatin1String("logo"))
                                   || name == QLatin1String("branding")
                                   || name.startsWith(QLatin1String("mipmap")),
                               dir.testFolder || isTestFolder(entry.fileName())});
                continue;
            }
            const QString suffix = entry.suffix().toLower();
            const bool androidXml = suffix == QLatin1String("xml");
            if ((!androidXml && !suffixes.contains(suffix))
                || entry.fileName().startsWith(QLatin1Char('.'))
                || entry.size() > MaxFileSize || entry.size() == 0)
                continue;

            const QString name = stem(entry.completeBaseName());
            int score = nameScore(name, folderKey);
            if (dir.iconFolder)
                score = score > 0 ? score + 25 : 35;
            if (score <= 0)
                continue;
            if (hasWordToAvoid(name))
                score -= 30;
            if (dir.testFolder)
                score -= 20;
            score -= 4 * dir.depth;
            if (androidXml) {
                // Checked last: most XML files are not drawables.
                if (!AndroidIcon::isIconXml(entry.absoluteFilePath()))
                    continue;
                score += AndroidXmlScore;
            } else {
                score += formatScore(suffix);
                score += sizeScore(entry.absoluteFilePath());
            }
            if (isStandardPlace(entry.absoluteFilePath().mid(root.size() + 1)))
                score += StandardPlaceScore;
            if (score > 0)
                candidates.append({entry.absoluteFilePath(), score, dir.depth});
        }
    }

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate &a, const Candidate &b) {
                         if (a.score != b.score)
                             return a.score > b.score;
                         return a.depth < b.depth;
                     });
    QStringList result;
    for (const Candidate &c : candidates) {
        if (result.size() >= limit)
            break;
        result.append(c.path);
    }
    return result;
}
