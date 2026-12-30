#!/usr/bin/env python3
"""Builds resources/actionicons/icons.tsv, the icons that actions and folders can show, from
npm packages.

Run it to update the icons, and commit what it writes; the build does not run it. It reads the
packages as data and runs none of their code. In a new, empty folder:

    npm pack lucide-static simple-icons @lobehub/icons-static-svg
    for f in *.tgz; do mkdir "${f%.tgz}" && tar xzf "$f" -C "${f%.tgz}"; done

    python3 tools/make_action_icons.py <lucide>/package <simple-icons>/package <lobehub>/package

Then update the versions in resources/actionicons/LICENSES.txt.

Each line is one icon, in the order the icon dialog shows them, with tabs between the fields:

    id  title  colour  keywords  markup

`markup` is SVG for a 0 0 24 24 view box. `colour` is the brand's, as RRGGBB, for a filled shape;
it is empty for a line icon, which is drawn in the text colour.
"""

import json
import re
import sys
import unicodedata
from pathlib import Path

# Shown first. The logos Simple Icons does not have come from Lobe Icons.
AI_TOOLS = [
    # slug, title or None to keep it, more keywords
    ("claude", None, "anthropic"),
    ("claudecode", None, "anthropic"),
    ("openai", "ChatGPT", "openai gpt"),
    ("codex", "Codex", "openai chatgpt"),
    ("googlegemini", None, ""),
    ("antigravity", "Antigravity", "google gemini ide"),
    ("githubcopilot", None, ""),
    ("cursor", None, "ide"),
    ("windsurf", None, "ide"),
    ("ollama", None, "llm"),
    ("perplexity", None, ""),
    ("mistralai", None, ""),
    ("deepseek", None, ""),
    ("anthropic", None, "claude"),
]
FROM_LOBE = {"openai", "codex", "antigravity"}

SHAPES = {"path", "circle", "rect", "line", "ellipse", "polyline", "polygon"}
VALUE = re.compile(r"^[-+\w.,\s]*$")
REPLACEMENTS = {
    "+": "plus", ".": "dot", "&": "and", "đ": "d", "ħ": "h", "ı": "i", "ĸ": "k",
    "ŀ": "l", "ł": "l", "ß": "ss", "ŧ": "t", "ø": "o",
}


def slug_of(entry):
    """Simple Icons' own rule for a slug that its data leaves out."""
    if entry.get("slug"):
        return entry["slug"]
    text = "".join(REPLACEMENTS.get(c, c) for c in entry["title"].lower())
    return re.sub(r"[^a-z\d]", "", unicodedata.normalize("NFD", text))


def line(icon_id, title, colour, keywords, markup):
    fields = [icon_id, title, colour, " ".join(dict.fromkeys(keywords)), markup]
    if any("\t" in f or "\n" in f for f in fields):
        raise SystemExit(f"{icon_id}: a field holds a tab or a line break")
    return "\t".join(fields)


def filled(svg_file):
    """The one path of a single-colour logo."""
    svg = svg_file.read_text(encoding="utf-8")
    paths = re.findall(r'<path\b[^>]*?\sd="([^"]*)"', svg)
    if len(paths) != 1 or not VALUE.match(paths[0]):
        raise SystemExit(f"{svg_file.name}: expected one plain path")
    rule = ' fill-rule="evenodd"' if "evenodd" in svg else ""
    return f'<path{rule} d="{paths[0]}"/>'


def lucide(package):
    nodes = json.loads((package / "icon-nodes.json").read_text(encoding="utf-8"))
    tags = json.loads((package / "tags.json").read_text(encoding="utf-8"))
    for name in sorted(nodes):
        markup = ""
        for shape, attributes in nodes[name]:
            if shape not in SHAPES or not all(VALUE.match(str(v)) for v in attributes.values()):
                raise SystemExit(f"{name}: unexpected markup")
            markup += f"<{shape}" + "".join(f' {k}="{v}"' for k, v in attributes.items()) + "/>"
        title = name.replace("-", " ").capitalize()
        yield line(f"lucide:{name}", title, "", [t.lower() for t in tags.get(name, [])], markup)


def brands(simple, lobe):
    icons = {}
    for entry in json.loads((simple / "data/simple-icons.json").read_text(encoding="utf-8")):
        slug = slug_of(entry)
        aliases = [a.lower() for a in entry.get("aliases", {}).get("aka", [])]
        icons[slug] = (entry["title"], entry["hex"].upper(), aliases,
                       filled(simple / "icons" / f"{slug}.svg"))
    for slug in FROM_LOBE:
        # Once Simple Icons has the logo, take it from there.
        if slug in icons:
            raise SystemExit(f"Simple Icons now has {slug}: remove it from FROM_LOBE")
        icons[slug] = (slug, "000000", [], filled(lobe / "icons" / f"{slug}.svg"))
    return icons


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    lucide_dir, simple_dir, lobe_dir = map(Path, sys.argv[1:])
    logos = brands(simple_dir, lobe_dir)
    lines = []
    for slug, title, keywords in AI_TOOLS:
        own_title, colour, aliases, markup = logos.pop(slug)
        lines.append(line(f"brand:{slug}", title or own_title, colour,
                          ["ai", *keywords.split(), *aliases], markup))
    lines += lucide(lucide_dir)
    for slug, (title, colour, aliases, markup) in sorted(logos.items(),
                                                        key=lambda i: i[1][0].casefold()):
        lines.append(line(f"brand:{slug}", title, colour, aliases, markup))

    out = Path(__file__).parent.parent / "resources/actionicons/icons.tsv"
    with open(out, "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(lines) + "\n")
    print(f"wrote {len(lines)} icons, {out.stat().st_size / 1e6:.1f} MB")


main()
