#pragma once

#include <QString>
#include <QStringList>

// Looks for image files in a folder that are likely its icon: files named like icon, logo or
// favicon (or launcher, as Android names it), files in folders named that way (and mipmap), and
// files named after the folder itself. Ranks them by name, format, depth and pixel size. Besides
// the image formats, it reads Android's XML vector drawables and adaptive icons (AndroidIcon).
// Nothing in it knows any particular project layout.
namespace IconFinder {

// Absolute paths of the candidates, best first. The search goes a few levels deep, skips hidden
// folders and the usual build and dependency folders, and stops after a fixed amount of work,
// so a huge folder costs no more than a small one.
QStringList find(const QString &folder, int limit = 30);

// The image formats a candidate may have: the icon formats Qt can read here.
QStringList readableSuffixes();

} // namespace IconFinder
