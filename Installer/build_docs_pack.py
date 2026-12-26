"""Stage non-solid documentation archives without modifying the docs checkout."""

import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

import build_docs_index


def enabled_locales(config):
    """Read only the block-style plugins -> i18n -> languages configuration."""
    lines = []
    for number, raw in enumerate(config.read_text(encoding="utf-8-sig").splitlines(), 1):
        text = raw.lstrip(" ")
        if text and not text.startswith("#"):
            lines.append((number, len(raw) - len(text), text.rstrip()))

    def section(rows, key):
        # Only match direct children, not another plugin's language list.
        level = rows[0][1] if rows else 0
        matches = [i for i, (_, indent, text) in enumerate(rows)
                   if indent == level and re.fullmatch(key + r"\s*:\s*(?:#.*)?", text)]
        if len(matches) != 1:
            raise ValueError(f"{config}: expected one block-style {key} section under plugins/i18n/languages")
        start = matches[0] + 1
        end = start
        while end < len(rows) and rows[end][1] > level:
            end += 1
        return rows[start:end]

    languages = section(section(section(lines, "plugins"), r"- +i18n"), "languages")
    locales = {}
    pos = 0
    while pos < len(languages):
        number, indent, text = languages[pos]
        where = f"{config}:{number}"
        first = re.fullmatch(r"(- +)(.*)", text)
        if indent != languages[0][1] or not first:
            raise ValueError(f"{where}: expected a language list item starting with '- key: value'")
        column = indent + len(first[1])
        fields = {}
        line, value = number, first[2]
        while True:
            field = re.fullmatch(r"([\w-]+)\s*:(?: +(.*))?", value)
            if not field or field[1] in fields:
                raise ValueError(f"{config}:{line}: unsupported or duplicate language property: {value}")
            key = field[1]
            fields[key] = re.split(r"\s+#", field[2] or "", maxsplit=1)[0].strip()
            pos += 1
            # Ignore the contents of unrelated mappings such as nav_translations.
            if key not in ("locale", "build") and not fields[key]:
                while pos < len(languages) and languages[pos][1] > column:
                    pos += 1
            if pos == len(languages) or languages[pos][1] == indent:
                break
            line, depth, value = languages[pos]
            if depth != column:
                raise ValueError(f"{config}:{line}: inconsistent language property indentation")

        match = re.fullmatch(r"""(['"]?)([a-z]{2,3}(?:-[A-Z]{2})?)\1""", fields.get("locale", ""))
        if not match:
            raise ValueError(f"{where}: expected a locale such as ja or zh-CN")
        # MkDocs publishes the Simplified Chinese source tree as zh.
        code = "zh-CN" if match[2] == "zh" else match[2]
        if code in locales:
            raise ValueError(f"{where}: duplicate locale or package name: {code}")
        flag = fields.get("build", "").lower()
        if flag not in ("true", "false"):
            raise ValueError(f"{where}: {code} requires an explicit build: true or build: false")
        locales[code] = flag == "true"
        if locales[code] and code != "en" and not (config.parent / "docs" / code).is_dir():
            raise ValueError(f"{where}: missing source directory docs/{code}")
    if not locales.get("en"):
        raise ValueError(f"{config}: expected an enabled English locale (en)")
    return [code for code, enabled in locales.items() if enabled and code != "en"]


def pages(root):
    result = [p.relative_to(root) for folder in ("Content", "PlusContent")
              for p in (root / folder).rglob("*.md") if p.is_file()]
    if not result:
        raise ValueError("No documentation pages in " + str(root))
    return sorted(result)


def images(root, english=None):
    result = []
    for path in (root / "Media").rglob("*"):
        if not path.is_file() or path.suffix.lower() not in (
                ".png", ".gif", ".ico", ".jpg", ".jpeg", ".bmp", ".webp", ".svg"):
            continue
        rel = path.relative_to(root)
        if english and (english / rel).is_file() and path.read_bytes() == (english / rel).read_bytes():
            continue
        result.append(rel)
    return sorted(result)


def build(args, work):
    docs = args.repo.resolve() / "docs"
    locales = enabled_locales(args.repo / "mkdocs.yml") if args.localizations else []
    output = args.output.absolute()
    pending = {}
    listing = work / "members.txt"

    def pack(root, members, suffix=""):
        target = output.with_name(output.stem + suffix + output.suffix)
        archive = work / target.name
        pending[target] = archive if members else None
        if members:
            listing.write_text("".join(str(p) + "\n" for p in members), encoding="utf-8")
            subprocess.run([args.seven_zip, "a", "-t7z", "-ms=off", "-mx=9", "-scsUTF-8",
                            str(archive), "@" + str(listing)], cwd=root, check=True)

    # Stage English pages alongside their generated index, never in the checkout.
    stage = work / "english"
    members = []
    for rel in pages(docs):
        dest = stage / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(docs / rel, dest)
        members.append(rel)
    index = stage / "index.json"
    if build_docs_index.main([str(stage), args.settings, str(index)] + list(map(str, members))):
        raise ValueError("Could not build English index")
    if json.loads(index.read_text(encoding="utf-8"))["pageCount"] != len(members):
        raise ValueError("Incomplete English index")
    pack(stage, members + [Path("index.json")])
    if args.media:
        pack(docs, images(docs), "-media")
    for locale in locales:
        root = docs / locale
        pack(root, pages(root), "-" + locale)
        if args.media:
            pack(root, images(root, docs), "-media-" + locale)

    # Only publish after all requested archives succeeded. Retire a previously
    # generated media sidecar if the corresponding image set is now empty.
    for target, archive in pending.items():
        if archive:
            archive.replace(target)
            print("Wrote", target)
        elif target.is_file():
            target.unlink()
            print("Removed empty media package", target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("repo", type=Path)
    parser.add_argument("settings")
    parser.add_argument("seven_zip")
    parser.add_argument("output", type=Path)
    parser.add_argument("--media", action="store_true")
    parser.add_argument("--localizations", action="store_true")
    options = parser.parse_args()
    options.output.parent.mkdir(parents=True, exist_ok=True)
    try:
        with tempfile.TemporaryDirectory(dir=str(options.output.absolute().parent)) as tmp:
            build(options, Path(tmp))
    except (OSError, ValueError) as error:
        parser.error(str(error))
