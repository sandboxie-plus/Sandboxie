#!/usr/bin/env python3
# Lists the texts of the troubleshooting scripts for Wine that are shown to
# the user - tr('...') in the scripts, name and description in their headers
# and in layout.json - and says which of them a language file lacks, or has
# and nobody asks for any more.
#
#   Tools/wbie_strings.py                 the texts, one a line (as JSON strings)
#   Tools/wbie_strings.py lang_de.json    what that file lacks / has too much
#
import json, os, re, sys

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'SandMan', 'Troubleshooting', 'wbie')

def unescape(text):
    out, i = [], 0
    while i < len(text):
        c = text[i]
        if c == '\\' and i + 1 < len(text):
            n = text[i + 1]
            out.append({'n': '\n', 't': '\t', "'": "'", '"': '"', '\\': '\\'}.get(n, n))
            i += 2
        else:
            out.append(c)
            i += 1
    return ''.join(out)

def texts():
    found = []
    def add(text):
        if text and text not in found:
            found.append(text)
    layout = json.load(open(os.path.join(root, 'layout.json'), encoding='utf-8'))
    for entry in layout.get('entries', []):
        add(entry.get('name'))
        add(entry.get('description'))
    for folder, _, names in sorted(os.walk(root)):
        for name in sorted(names):
            if not name.endswith('.js'):
                continue
            script = open(os.path.join(folder, name), encoding='utf-8').read()
            header = script[:script.find('*/')] if script.startswith('/*') else ''
            library = re.search(r'^\*\s*group:\s*library\s*$', header, re.M) is not None
            for key in ('name', 'description'):
                m = re.search(r'^\*\s*' + key + r':\s*(.+?)\s*$', header, re.M)
                if m and not library:
                    add(m.group(1))
            for m in re.finditer(r"\btr\(\s*'((?:\\.|[^'\\])*)'", script):
                add(unescape(m.group(1)))
    return found

if __name__ == '__main__':
    all_texts = texts()
    if len(sys.argv) < 2:
        for text in all_texts:
            print(json.dumps(text, ensure_ascii=False))
        sys.exit(0)
    path = sys.argv[1]
    if not os.path.isabs(path) and not os.path.exists(path):
        path = os.path.join(root, path)
    have = json.load(open(path, encoding='utf-8-sig'))
    missing = [t for t in all_texts if t not in have]
    extra = [t for t in have if t not in all_texts]
    for text in missing:
        print('missing: ' + json.dumps(text, ensure_ascii=False))
    for text in extra:
        print('not used: ' + json.dumps(text, ensure_ascii=False))
    print('%d texts, %d missing, %d not used' % (len(all_texts), len(missing), len(extra)))
    sys.exit(1 if missing or extra else 0)
