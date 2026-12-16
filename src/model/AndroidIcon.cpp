#include "AndroidIcon.h"

#include <QBuffer>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QXmlStreamReader>

#include <optional>
#include <vector>

namespace {

constexpr qint64 MaxXmlSize = 1 << 20;   // resource files are small; bigger ones are not icons
constexpr int MaxReferenceDepth = 8;     // nested @color and @drawable references followed
constexpr double AdaptiveSize = 108;     // an adaptive icon layer, in dp
constexpr double AdaptiveVisible = 72;   // the part of it a launcher shows
constexpr double AdaptiveRadius = 16;    // corner radius of the shape it is shown in

// One XML element, with its attributes by local name ("android:fillColor" is "fillColor").
struct Node
{
    QString name;
    QHash<QString, QString> attrs;
    std::vector<Node> children;
    QString text;

    QString attr(const QString &key) const { return attrs.value(key); }
};

// Reads the element the reader stands on, up to its end.
bool readNode(QXmlStreamReader &xml, Node &node)
{
    node.name = xml.name().toString();
    for (const QXmlStreamAttribute &a : xml.attributes())
        node.attrs.insert(a.name().toString(), a.value().toString());
    while (!xml.atEnd()) {
        switch (xml.readNext()) {
        case QXmlStreamReader::StartElement:
            node.children.emplace_back();
            if (!readNode(xml, node.children.back()))
                return false;
            break;
        case QXmlStreamReader::Characters:
            node.text += xml.text();
            break;
        case QXmlStreamReader::EndElement:
            return true;
        default:
            break;
        }
    }
    return false;
}

std::optional<Node> readXml(const QString &path)
{
    QFile file(path);
    if (file.size() > MaxXmlSize || !file.open(QIODevice::ReadOnly))
        return std::nullopt;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement) {
            Node root;
            if (readNode(xml, root) && !xml.hasError())
                return root;
            return std::nullopt;
        }
    }
    return std::nullopt;
}

QString number(double value)
{
    return QString::number(value, 'g', 6);
}

// "108dp", "24", "1.5" and the like; `fallback` for anything else, such as @dimen references.
double dimension(const QString &text, double fallback)
{
    QString s = text.trimmed();
    while (!s.isEmpty() && s.back().isLetter())
        s.chop(1);
    bool ok = false;
    const double value = s.toDouble(&ok);
    return ok ? value : fallback;
}

double attrNumber(const Node &node, const QString &key, double fallback)
{
    return dimension(node.attr(key), fallback);
}

// #RGB, #ARGB, #RRGGBB and #AARRGGBB.
QColor hexColor(const QString &text)
{
    const QString s = text.trimmed();
    if (!s.startsWith(QLatin1Char('#')))
        return {};
    const QString hex = s.mid(1);
    bool ok = false;
    const quint32 v = hex.toUInt(&ok, 16);
    if (!ok)
        return {};
    const auto nibble = [v](int shift) { return int((v >> shift) & 0xF) * 17; };
    const auto byte = [v](int shift) { return int((v >> shift) & 0xFF); };
    switch (hex.size()) {
    case 3:
        return QColor(nibble(8), nibble(4), nibble(0));
    case 4:
        return QColor(nibble(8), nibble(4), nibble(0), nibble(12));
    case 6:
        return QColor(byte(16), byte(8), byte(0));
    case 8:
        return QColor(byte(16), byte(8), byte(0), byte(24));
    default:
        return {};
    }
}

QString svgColor(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

// What a fill or stroke attribute of the SVG says: a colour or a gradient, and its opacity.
struct Paint
{
    QString value = QStringLiteral("none");
    double opacity = 1;
    bool isNone() const { return value == QLatin1String("none"); }
};

class Converter
{
public:
    explicit Converter(const QString &path)
        : m_res(QFileInfo(path).absoluteDir().absoluteFilePath(QStringLiteral("..")))
    {
    }

    QByteArray document(const QString &path)
    {
        const std::optional<Node> root = readXml(path);
        if (!root)
            return {};
        QString body;
        double width = 0;
        double height = 0;
        QString viewBox;
        if (root->name == QLatin1String("adaptive-icon")) {
            const QRectF full(0, 0, AdaptiveSize, AdaptiveSize);
            const QString foreground = layer(*root, QStringLiteral("foreground"), full);
            if (foreground.isEmpty())
                return {};
            const double inset = (AdaptiveSize - AdaptiveVisible) / 2;
            m_defs += QStringLiteral("<clipPath id=\"launcher-shape\"><rect x=\"%1\" y=\"%1\" "
                                     "width=\"%2\" height=\"%2\" rx=\"%3\" ry=\"%3\"/></clipPath>")
                          .arg(number(inset), number(AdaptiveVisible), number(AdaptiveRadius));
            body = QStringLiteral("<g clip-path=\"url(#launcher-shape)\">%1%2</g>")
                       .arg(layer(*root, QStringLiteral("background"), full), foreground);
            width = height = AdaptiveVisible;
            viewBox = QStringLiteral("%1 %1 %2 %2").arg(number(inset), number(AdaptiveVisible));
        } else if (root->name == QLatin1String("vector")) {
            const double vw = attrNumber(*root, QStringLiteral("viewportWidth"), 0);
            const double vh = attrNumber(*root, QStringLiteral("viewportHeight"), 0);
            body = vector(*root, QRectF(0, 0, vw, vh));
            width = attrNumber(*root, QStringLiteral("width"), vw);
            height = attrNumber(*root, QStringLiteral("height"), vh);
            viewBox = QStringLiteral("0 0 %1 %2").arg(number(vw), number(vh));
        }
        if (body.isEmpty() || width <= 0 || height <= 0)
            return {};
        return QStringLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" "
                              "xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"%1\" "
                              "height=\"%2\" viewBox=\"%3\"><defs>%4</defs>%5</svg>")
            .arg(number(width), number(height), viewBox, m_defs, body)
            .toUtf8();
    }

private:
    // The background or foreground of an adaptive icon: a reference or an element inside it.
    QString layer(const Node &icon, const QString &name, const QRectF &box)
    {
        for (const Node &child : icon.children) {
            if (child.name != name)
                continue;
            if (!child.attr(QStringLiteral("drawable")).isEmpty())
                return reference(child.attr(QStringLiteral("drawable")), box);
            if (!child.children.empty())
                return element(child.children.front(), box);
        }
        return {};
    }

    // A drawable or colour reference drawn into `box`.
    QString reference(const QString &ref, const QRectF &box)
    {
        const QColor c = color(ref);
        if (c.isValid())
            return rect(box, c);
        for (const QString type : {QStringLiteral("drawable"), QStringLiteral("mipmap")}) {
            const QString prefix = QLatin1Char('@') + type + QLatin1Char('/');
            if (ref.startsWith(prefix))
                return file(resourceFile(type, ref.mid(prefix.size())), box);
        }
        return {};
    }

    QString file(const QString &path, const QRectF &box)
    {
        if (path.isEmpty() || m_depth >= MaxReferenceDepth)
            return {};
        if (QFileInfo(path).suffix().compare(QLatin1String("xml"), Qt::CaseInsensitive) != 0)
            return image(path, box);
        const std::optional<Node> root = readXml(path);
        if (!root)
            return {};
        ++m_depth;
        const QString result = element(*root, box);
        --m_depth;
        return result;
    }

    // A drawable element: the kinds a launcher icon layer is made of.
    QString element(const Node &node, const QRectF &box)
    {
        if (node.name == QLatin1String("vector"))
            return vector(node, box);
        if (node.name == QLatin1String("inset"))
            return inset(node, box);
        if (node.name == QLatin1String("shape"))
            return shape(node, box);
        if (node.name == QLatin1String("color"))
            return rect(box, color(node.attr(QStringLiteral("color"))));
        if (node.name == QLatin1String("bitmap"))
            return reference(node.attr(QStringLiteral("src")), box);
        if (node.name == QLatin1String("layer-list")) {
            QString result;
            for (const Node &item : node.children) {
                if (item.name != QLatin1String("item"))
                    continue;
                const QRectF inner = box.adjusted(
                    attrNumber(item, QStringLiteral("left"), 0),
                    attrNumber(item, QStringLiteral("top"), 0),
                    -attrNumber(item, QStringLiteral("right"), 0),
                    -attrNumber(item, QStringLiteral("bottom"), 0));
                if (!item.attr(QStringLiteral("drawable")).isEmpty())
                    result += reference(item.attr(QStringLiteral("drawable")), inner);
                else if (!item.children.empty())
                    result += element(item.children.front(), inner);
            }
            return result;
        }
        return {};
    }

    QString rect(const QRectF &box, const QColor &c, double radius = 0)
    {
        if (!c.isValid() || c.alpha() == 0)
            return {};
        QString corners;
        if (radius > 0)
            corners = QStringLiteral(" rx=\"%1\" ry=\"%1\"").arg(number(radius));
        return QStringLiteral("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\"%5 fill=\"%6\" "
                              "fill-opacity=\"%7\"/>")
            .arg(number(box.x()), number(box.y()), number(box.width()), number(box.height()),
                 corners, svgColor(c), number(c.alphaF()));
    }

    // A PNG, WebP or JPEG layer, embedded as PNG.
    QString image(const QString &path, const QRectF &box)
    {
        const QImage img(path);
        if (img.isNull())
            return {};
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (!img.save(&buffer, "PNG"))
            return {};
        return QStringLiteral("<image x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" "
                              "preserveAspectRatio=\"none\" "
                              "xlink:href=\"data:image/png;base64,%5\"/>")
            .arg(number(box.x()), number(box.y()), number(box.width()), number(box.height()),
                 QString::fromLatin1(png.toBase64()));
    }

    // Insets are a fraction ("16%") or a size in the units of the box.
    QString inset(const Node &node, const QRectF &box)
    {
        const auto side = [&node](const QString &key, double size) {
            QString text = node.attr(key);
            if (text.isEmpty())
                text = node.attr(QStringLiteral("inset"));
            if (text.trimmed().endsWith(QLatin1Char('%')))
                return dimension(text.trimmed().chopped(1), 0) / 100 * size;
            return dimension(text, 0);
        };
        const QRectF inner = box.adjusted(side(QStringLiteral("insetLeft"), box.width()),
                                          side(QStringLiteral("insetTop"), box.height()),
                                          -side(QStringLiteral("insetRight"), box.width()),
                                          -side(QStringLiteral("insetBottom"), box.height()));
        if (!node.attr(QStringLiteral("drawable")).isEmpty())
            return reference(node.attr(QStringLiteral("drawable")), inner);
        if (!node.children.empty())
            return element(node.children.front(), inner);
        return {};
    }

    // A solid rectangle or oval.
    QString shape(const Node &node, const QRectF &box)
    {
        QColor fill;
        double radius = 0;
        for (const Node &child : node.children) {
            if (child.name == QLatin1String("solid"))
                fill = color(child.attr(QStringLiteral("color")));
            else if (child.name == QLatin1String("corners"))
                radius = attrNumber(child, QStringLiteral("radius"), 0);
        }
        if (!fill.isValid() || fill.alpha() == 0)
            return {};
        if (node.attr(QStringLiteral("shape")) == QLatin1String("oval")) {
            return QStringLiteral("<ellipse cx=\"%1\" cy=\"%2\" rx=\"%3\" ry=\"%4\" fill=\"%5\" "
                                  "fill-opacity=\"%6\"/>")
                .arg(number(box.center().x()), number(box.center().y()),
                     number(box.width() / 2), number(box.height() / 2), svgColor(fill),
                     number(fill.alphaF()));
        }
        return rect(box, fill, radius);
    }

    QString vector(const Node &node, const QRectF &box)
    {
        const double vw = attrNumber(node, QStringLiteral("viewportWidth"), 0);
        const double vh = attrNumber(node, QStringLiteral("viewportHeight"), 0);
        if (vw <= 0 || vh <= 0 || box.isEmpty())
            return {};
        const QColor savedTint = m_tint;
        m_tint = color(node.attr(QStringLiteral("tint")));
        const QString content = children(node.children);
        m_tint = savedTint;
        if (content.isEmpty())
            return {};
        QString opacity;
        const double alpha = attrNumber(node, QStringLiteral("alpha"), 1);
        if (alpha < 1)
            opacity = QStringLiteral(" opacity=\"%1\"").arg(number(alpha));
        return QStringLiteral("<g transform=\"translate(%1 %2) scale(%3 %4)\"%5>%6</g>")
            .arg(number(box.x()), number(box.y()), number(box.width() / vw),
                 number(box.height() / vh), opacity, content);
    }

    // The paths and groups of a vector or group. A clip-path clips what follows it.
    QString children(const std::vector<Node> &nodes)
    {
        QString result;
        int clips = 0;
        for (const Node &child : nodes) {
            if (child.name == QLatin1String("path")) {
                result += path(child);
            } else if (child.name == QLatin1String("group")) {
                const QString content = children(child.children);
                if (!content.isEmpty())
                    result += QStringLiteral("<g transform=\"%1\">%2</g>")
                                  .arg(groupTransform(child), content);
            } else if (child.name == QLatin1String("clip-path")) {
                const QString d = child.attr(QStringLiteral("pathData")).toHtmlEscaped();
                if (d.isEmpty())
                    continue;
                const QString id = newId(QStringLiteral("clip"));
                m_defs += QStringLiteral("<clipPath id=\"%1\"><path d=\"%2\"/></clipPath>")
                              .arg(id, d);
                result += QStringLiteral("<g clip-path=\"url(#%1)\">").arg(id);
                ++clips;
            }
        }
        for (int i = 0; i < clips; ++i)
            result += QStringLiteral("</g>");
        return result;
    }

    // Android scales, then rotates about the pivot, then translates.
    static QString groupTransform(const Node &group)
    {
        const double px = attrNumber(group, QStringLiteral("pivotX"), 0);
        const double py = attrNumber(group, QStringLiteral("pivotY"), 0);
        const double tx = attrNumber(group, QStringLiteral("translateX"), 0);
        const double ty = attrNumber(group, QStringLiteral("translateY"), 0);
        return QStringLiteral("translate(%1 %2) rotate(%3) scale(%4 %5) translate(%6 %7)")
            .arg(number(tx + px), number(ty + py),
                 number(attrNumber(group, QStringLiteral("rotation"), 0)),
                 number(attrNumber(group, QStringLiteral("scaleX"), 1)),
                 number(attrNumber(group, QStringLiteral("scaleY"), 1)), number(-px),
                 number(-py));
    }

    QString path(const Node &node)
    {
        const QString d = node.attr(QStringLiteral("pathData")).toHtmlEscaped();
        if (d.isEmpty())
            return {};
        const Paint fill = paint(node, QStringLiteral("fillColor"), QStringLiteral("fillAlpha"));
        Paint stroke = paint(node, QStringLiteral("strokeColor"), QStringLiteral("strokeAlpha"));
        const double strokeWidth = attrNumber(node, QStringLiteral("strokeWidth"), 0);
        if (strokeWidth <= 0)
            stroke = Paint();
        if (fill.isNone() && stroke.isNone())
            return {};

        QString result = QStringLiteral("<path d=\"%1\" fill=\"%2\"").arg(d, fill.value);
        if (!fill.isNone()) {
            result += QStringLiteral(" fill-opacity=\"%1\"").arg(number(fill.opacity));
            if (node.attr(QStringLiteral("fillType")) == QLatin1String("evenOdd"))
                result += QStringLiteral(" fill-rule=\"evenodd\"");
        }
        if (!stroke.isNone()) {
            result += QStringLiteral(" stroke=\"%1\" stroke-opacity=\"%2\" stroke-width=\"%3\" "
                                     "stroke-miterlimit=\"%4\"")
                          .arg(stroke.value, number(stroke.opacity), number(strokeWidth),
                               number(attrNumber(node, QStringLiteral("strokeMiterLimit"), 4)));
            const QString cap = node.attr(QStringLiteral("strokeLineCap"));
            if (cap == QLatin1String("round") || cap == QLatin1String("square"))
                result += QStringLiteral(" stroke-linecap=\"%1\"").arg(cap);
            const QString join = node.attr(QStringLiteral("strokeLineJoin"));
            if (join == QLatin1String("round") || join == QLatin1String("bevel"))
                result += QStringLiteral(" stroke-linejoin=\"%1\"").arg(join);
        }
        return result + QStringLiteral("/>");
    }

    // A fill or stroke: an attribute colour, or a gradient in an <aapt:attr> child. A tint on
    // the vector replaces the colour and keeps its alpha, as Android's default SRC_IN does.
    Paint paint(const Node &node, const QString &colorKey, const QString &alphaKey)
    {
        const double alpha = attrNumber(node, alphaKey, 1);
        const Node *gradientNode = nullptr;
        for (const Node &child : node.children) {
            if (child.name == QLatin1String("attr")
                && child.attr(QStringLiteral("name")).endsWith(QLatin1Char(':') + colorKey)) {
                for (const Node &g : child.children) {
                    if (g.name == QLatin1String("gradient"))
                        gradientNode = &g;
                }
            }
        }
        Paint result;
        if (gradientNode) {
            if (m_tint.isValid()) {
                result.value = svgColor(m_tint);
                result.opacity = m_tint.alphaF() * alpha;
                return result;
            }
            QColor first;
            const QString id = gradient(*gradientNode, &first);
            if (!id.isEmpty()) {
                result.value = QStringLiteral("url(#%1)").arg(id);
                result.opacity = alpha;
            } else if (first.isValid()) {
                result.value = svgColor(first);
                result.opacity = first.alphaF() * alpha;
            }
            return result;
        }
        const QString text = node.attr(colorKey);
        if (text.isEmpty())
            return result;
        QColor c = color(text);
        if (!c.isValid())
            c = Qt::black;  // a theme attribute such as ?attr/colorPrimary
        if (m_tint.isValid())
            c = QColor(m_tint.red(), m_tint.green(), m_tint.blue(),
                       qRound(c.alpha() * m_tint.alphaF()));
        if (c.alpha() == 0)
            return result;
        result.value = svgColor(c);
        result.opacity = c.alphaF() * alpha;
        return result;
    }

    // A linear or radial gradient as an SVG definition; its id, or empty for a sweep gradient,
    // which SVG has not, with its first colour in `first`.
    QString gradient(const Node &node, QColor *first)
    {
        QList<QPair<double, QColor>> stops;
        for (const Node &item : node.children) {
            if (item.name == QLatin1String("item"))
                stops.append({attrNumber(item, QStringLiteral("offset"), 0),
                              color(item.attr(QStringLiteral("color")))});
        }
        if (stops.isEmpty()) {
            stops.append({0, color(node.attr(QStringLiteral("startColor")))});
            if (!node.attr(QStringLiteral("centerColor")).isEmpty())
                stops.append({0.5, color(node.attr(QStringLiteral("centerColor")))});
            stops.append({1, color(node.attr(QStringLiteral("endColor")))});
        }
        *first = stops.front().second;
        const QString type = node.attr(QStringLiteral("type"));
        QString spread = QStringLiteral("pad");
        if (node.attr(QStringLiteral("tileMode")) == QLatin1String("repeat"))
            spread = QStringLiteral("repeat");
        else if (node.attr(QStringLiteral("tileMode")) == QLatin1String("mirror"))
            spread = QStringLiteral("reflect");

        QString stopText;
        for (const auto &[offset, c] : stops) {
            const QColor stopColor = c.isValid() ? c : QColor(Qt::black);
            stopText += QStringLiteral("<stop offset=\"%1\" stop-color=\"%2\" "
                                       "stop-opacity=\"%3\"/>")
                            .arg(number(offset), svgColor(stopColor), number(stopColor.alphaF()));
        }
        const QString id = newId(QStringLiteral("gradient"));
        if (type.isEmpty() || type == QLatin1String("linear")) {
            m_defs += QStringLiteral("<linearGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" "
                                     "x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\" "
                                     "spreadMethod=\"%6\">%7</linearGradient>")
                          .arg(id, number(attrNumber(node, QStringLiteral("startX"), 0)),
                               number(attrNumber(node, QStringLiteral("startY"), 0)),
                               number(attrNumber(node, QStringLiteral("endX"), 0)),
                               number(attrNumber(node, QStringLiteral("endY"), 0)), spread,
                               stopText);
            return id;
        }
        if (type == QLatin1String("radial")) {
            m_defs += QStringLiteral("<radialGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" "
                                     "cx=\"%2\" cy=\"%3\" r=\"%4\" spreadMethod=\"%5\">%6"
                                     "</radialGradient>")
                          .arg(id, number(attrNumber(node, QStringLiteral("centerX"), 0)),
                               number(attrNumber(node, QStringLiteral("centerY"), 0)),
                               number(attrNumber(node, QStringLiteral("gradientRadius"), 0)),
                               spread, stopText);
            return id;
        }
        return {};
    }

    QString newId(const QString &kind)
    {
        return QStringLiteral("%1-%2").arg(kind).arg(++m_ids);
    }

    // A literal colour, @android:color/…, or @color/… from res/values*/ or res/color*/.
    QColor color(const QString &text, int depth = 0)
    {
        const QString s = text.trimmed();
        if (s.startsWith(QLatin1Char('#')))
            return hexColor(s);
        if (s.startsWith(QLatin1String("@android:color/"))) {
            const QString name = s.mid(15);
            if (name == QLatin1String("white"))
                return Qt::white;
            if (name == QLatin1String("black"))
                return Qt::black;
            if (name == QLatin1String("transparent"))
                return Qt::transparent;
            return {};
        }
        if (!s.startsWith(QLatin1String("@color/")) || depth >= MaxReferenceDepth)
            return {};
        const QString name = s.mid(7);
        readColors();
        if (m_colors.contains(name))
            return color(m_colors.value(name), depth + 1);
        // A colour state list: the item for the default state, which comes last.
        const std::optional<Node> list = readXml(resourceFile(QStringLiteral("color"), name));
        if (list && list->name == QLatin1String("selector") && !list->children.empty())
            return color(list->children.back().attr(QStringLiteral("color")), depth + 1);
        return {};
    }

    void readColors()
    {
        if (m_colorsRead)
            return;
        m_colorsRead = true;
        // "values" first, so its colours win over qualified folders such as values-night.
        for (const QString &dir : resourceFolders(QStringLiteral("values"))) {
            const QFileInfoList files =
                QDir(dir).entryInfoList({QStringLiteral("*.xml")}, QDir::Files, QDir::Name);
            for (const QFileInfo &file : files) {
                const std::optional<Node> root = readXml(file.absoluteFilePath());
                if (!root || root->name != QLatin1String("resources"))
                    continue;
                for (const Node &item : root->children) {
                    const QString name = item.attr(QStringLiteral("name"));
                    if (item.name == QLatin1String("color") && !m_colors.contains(name))
                        m_colors.insert(name, item.text.trimmed());
                }
            }
        }
    }

    // The folders of res for a resource type: the plain one first, then the qualified ones,
    // night mode last.
    QStringList resourceFolders(const QString &type) const
    {
        QStringList plain;
        QStringList qualified;
        QStringList night;
        const QFileInfoList dirs = QDir(m_res).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot,
                                                             QDir::Name);
        for (const QFileInfo &dir : dirs) {
            const QString name = dir.fileName();
            if (name == type)
                plain.append(dir.absoluteFilePath());
            else if (name.startsWith(type + QLatin1Char('-')))
                (name.contains(QLatin1String("night")) ? night : qualified)
                    .append(dir.absoluteFilePath());
        }
        return plain + qualified + night;
    }

    // The file for @type/name: XML first, then the densest bitmap.
    QString resourceFile(const QString &type, const QString &name) const
    {
        static const QStringList densities{
            QStringLiteral("xxxhdpi"), QStringLiteral("xxhdpi"), QStringLiteral("xhdpi"),
            QStringLiteral("hdpi"),    QStringLiteral("mdpi"),   QStringLiteral("ldpi"),
        };
        QString best;
        int bestRank = -1;
        for (const QString &dir : resourceFolders(type)) {
            const QString folder = QFileInfo(dir).fileName();
            int densityRank = 0;
            for (int i = 0; i < densities.size(); ++i) {
                if (folder.contains(QLatin1Char('-') + densities.at(i))) {
                    densityRank = int(densities.size()) - i;
                    break;
                }
            }
            for (const QString suffix : {QStringLiteral("xml"), QStringLiteral("png"),
                                         QStringLiteral("webp"), QStringLiteral("jpg")}) {
                const QString candidate = dir + QLatin1Char('/') + name + QLatin1Char('.') + suffix;
                if (!QFileInfo::exists(candidate))
                    continue;
                const int rank = suffix == QLatin1String("xml") ? 100 : densityRank;
                if (rank > bestRank) {
                    best = candidate;
                    bestRank = rank;
                }
            }
        }
        return best;
    }

    QString m_res;
    QString m_defs;
    int m_ids = 0;
    int m_depth = 0;
    QColor m_tint;
    QHash<QString, QString> m_colors;
    bool m_colorsRead = false;
};

} // namespace

namespace {
// The name of the document's root element, reading no further.
QString rootElement(const QString &path)
{
    QFile file(path);
    if (file.size() > MaxXmlSize || !file.open(QIODevice::ReadOnly))
        return {};
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement)
            return xml.name().toString();
    }
    return {};
}
} // namespace

bool AndroidIcon::isIconXml(const QString &path)
{
    const QString root = rootElement(path);
    return root == QLatin1String("vector") || root == QLatin1String("adaptive-icon");
}

QByteArray AndroidIcon::toSvg(const QString &path)
{
    return Converter(path).document(path);
}

QImage AndroidIcon::render(const QString &path, int pixels)
{
    if (pixels <= 0)
        return {};
    QByteArray svg = toSvg(path);
    if (svg.isEmpty())
        return {};
    QBuffer buffer(&svg);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "svg");
    const QSize natural = reader.size();
    if (!natural.isValid() || natural.isEmpty())
        return {};
    reader.setScaledSize(natural.scaled(pixels, pixels, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull() || rootElement(path) != QLatin1String("adaptive-icon"))
        return image;
    // Qt's SVG reader (6.10) ignores the clip-path that rounds the corners: round them here.
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainterPath shape;
    const double radius = AdaptiveRadius / AdaptiveVisible * image.width();
    shape.addRoundedRect(QRectF(image.rect()), radius, radius);
    QPainterPath outside;
    outside.addRect(QRectF(image.rect()));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillPath(outside.subtracted(shape), Qt::transparent);
    painter.end();
    return image;
}
