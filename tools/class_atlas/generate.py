"""Build the offline class atlas. Run from any directory with Python 3.11+."""
from __future__ import annotations

import ast
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import subprocess

import tree_sitter_cpp
import tree_sitter_java
from tree_sitter import Language, Parser

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / 'docs'
CPP = Parser(Language(tree_sitter_cpp.language()))
JAVA = Parser(Language(tree_sitter_java.language()))
AREAS = {
    'G-L': '全局逻辑', 'G-I': '全局交互', 'G-R': '全局渲染',
    'R-L': '单局逻辑', 'R-I': '单局交互', 'R-R': '单局渲染',
    'B-L': '战斗逻辑', 'B-I': '战斗交互', 'B-R': '战斗渲染',
    'APP': '应用与平台', 'LIB': '共享设施', 'NET': '云中继',
}
SOURCES = {
    **{'src/' + a + '/' + b: a[0].upper() + '-' + b[0].upper()
       for a in ('battle', 'global', 'run') for b in ('logic', 'interaction', 'rendering')},
    'src/shared': 'LIB', 'src/application': 'APP', 'proj.android/app/src': 'APP',
    'proj.android/app/jni/hellocpp': 'APP', 'server/spire_cloud_server.py': 'NET',
}
CLASSES, FREE, DEFS, FILES = [], [], [], {}
NAME = defaultdict(list)
WARNINGS = []


def sources():
    for folder, area in SOURCES.items():
        base = ROOT / folder
        paths = [base] if base.is_file() else sorted(base.rglob('*'))
        for path in paths:
            if path.suffix not in ('.h', '.hpp', '.cpp', '.java', '.py'):
                continue
            rel = path.relative_to(ROOT).as_posix()
            if area == 'B-L' and not rel.startswith(('src/battle/logic/include/core/',
                    'src/battle/logic/include/spire/', 'src/battle/logic/src/battle/')):
                continue
            yield rel, area, path.read_bytes().decode('utf-8-sig').replace('\r\n', '\n')


def clean(s):
    return ' '.join(re.sub(r'/\*.*?\*/|//[^\n]*', ' ', s, flags=re.S).split())


def txt(n):
    return n.text.decode() if n else ''


def field(n, key):
    return n.child_by_field_name(key)


def line(n):
    return n.start_point.row + 1


def record(q, kind, path, n, **more):
    r = dict(q=q, kind=kind, file=path, line=n, area=FILES[path], bases=[],
             funcs=[], fields=[], **more)
    CLASSES.append(r)
    NAME[q].append(r)
    return r


def flatten(node):
    # The atlas describes all platforms, including both conditional branches.
    for c in node.named_children:
        if c.type in ('preproc_if', 'preproc_elif', 'preproc_ifdef', 'preproc_else',
                      'declaration_list', 'linkage_specification'):
            yield from flatten(c)
        elif c.type in ('field_declaration', 'declaration') and field(c, 'type') and (
                field(c, 'type').type in ('class_specifier', 'struct_specifier', 'enum_specifier')
                and field(field(c, 'type'), 'body')):
            yield field(c, 'type')
        elif c.type == 'template_declaration':
            yield from flatten(c)
        else:
            yield c


def cpp(path, text):
    # Expand just this Cocos factory macro. Keep the original source lines.
    src = re.sub(r'\bCREATE_FUNC\((\w+)\)', r'static \1* create()', text).encode()
    root = CPP.parse(src).root_node
    lines = text.splitlines()

    def read(block, scope='', owner=None):
        default = 'private' if owner and owner['kind'] == 'class' else 'public'
        access = default
        for c in flatten(block):
            if c.type == 'access_specifier':
                access = txt(c)
            elif c.type == 'namespace_definition':
                name = txt(field(c, 'name')) or '(匿名)'
                read(field(c, 'body'), scope + name + '::')
            elif c.type in ('class_specifier', 'struct_specifier', 'enum_specifier'):
                body, name = field(c, 'body'), txt(field(c, 'name'))
                if not body or not name:
                    continue
                kind = c.type.split('_')[0]
                obj = record(scope + name, kind, path, line(c),
                             final=any(txt(i) == 'final' for i in c.named_children))
                if c.parent.type == 'template_declaration':
                    obj['template'] = clean(txt(field(c.parent, 'parameters')))
                if kind == 'enum':
                    obj['fields'] = [[clean(txt(i)), line(i), 'public']
                                     for i in body.named_children if i.type == 'enumerator']
                    continue
                for clause in (j for j in c.named_children if j.type == 'base_class_clause'):
                    mode = 'private' if kind == 'class' else 'public'
                    for j in clause.named_children:
                        if j.type == 'access_specifier':
                            mode = txt(j)
                        elif j.type != 'comment':
                            obj['bases'].append(dict(type=clean(txt(j)), access=mode))
                            mode = 'private' if kind == 'class' else 'public'
                read(body, obj['q'] + '::', obj)
            elif c.type in ('declaration', 'function_definition', 'field_declaration'):
                d = field(c, 'declarator')
                while d and d.type in ('pointer_declarator', 'reference_declarator',
                                       'attributed_declarator'):
                    d = field(d, 'declarator') or d.named_children[-1]
                if not d or d.type != 'function_declarator':
                    if owner and field(c, 'declarator'):
                        # Retain types and names, omit potentially large initializers.
                        end = max(x.end_byte for x in c.children_by_field_name('declarator'))
                        owner['fields'].append([clean(src[c.start_byte:end].decode()), line(c), access])
                    continue
                name = txt(field(d, 'declarator'))
                if not name:
                    continue
                args = field(d, 'parameters')
                params = [p for p in args.named_children if 'parameter' in p.type]
                arity = len(params)
                suffix = clean(src[args.end_byte:d.end_byte].decode())
                stop = next((j.start_byte for j in c.named_children
                             if j.type in ('compound_statement', 'field_initializer_list',
                                           'try_statement')), c.end_byte)
                sig = clean(src[c.start_byte:stop].decode()).rstrip(' ;')
                if c.parent.type == 'template_declaration':
                    sig = 'template' + clean(txt(field(c.parent, 'parameters'))) + ' ' + sig
                flags = [flag for flag in ('virtual', 'override', 'final', 'static')
                         if re.search(r'\b' + flag + r'\b', sig)]
                if re.search(r'=\s*0$', sig):
                    flags.append('pure')
                if 'CREATE_FUNC(' in lines[line(c)-1]:
                    flags.append('macro')
                f = dict(name=name, sig=sig, line=line(c), access=access, flags=flags,
                         key=[arity, 'const' in suffix])
                if owner:
                    owner['funcs'].append(f)
                else:
                    f.update(file=path, scope=scope)
                    if '::' in name:
                        DEFS.append(f)
                    else:
                        FREE.append(f)

    read(root)


def java(path, text):
    for cls in JAVA.parse(text.encode()).root_node.named_children:
        if cls.type != 'class_declaration':
            continue
        r = record('org.cocos2dx.cpp.' + txt(field(cls, 'name')), 'Java', path, line(cls))
        sup = txt(field(cls, 'superclass')).removeprefix('extends ')
        if sup:
            r['bases'].append(dict(type=sup, access='extends'))
        for n in field(cls, 'body').named_children:
            access = next((a for a in ('public', 'protected', 'private') if a in txt(n)), 'package')
            if n.type == 'field_declaration':
                r['fields'].append([clean(txt(n).split('=')[0]), line(n), access])
            if n.type == 'method_declaration':
                sig = clean(txt(n).split('{')[0])
                r['funcs'].append(dict(name=txt(field(n, 'name')), sig=sig, line=line(n),
                                     access=access, flags=['@Override'] if '@Override' in sig else []))


def python_server(path, text):
    def read(nodes, owner=None):
        for c in nodes:
            if isinstance(c, ast.ClassDef):
                read(c.body, record(c.name, 'Python', path, c.lineno))
            elif isinstance(c, (ast.AsyncFunctionDef, ast.FunctionDef)):
                ret = ' -> ' + ast.unparse(c.returns) if c.returns else ''
                pref = 'async ' if isinstance(c, ast.AsyncFunctionDef) else ''
                fn = dict(name=c.name, sig=f'{pref}def {c.name}({ast.unparse(c.args)}){ret}',
                          line=c.lineno, flags=[], access='Python')
                if owner:
                    owner['funcs'].append(fn)
                else:
                    FREE.append(dict(**fn, file=path, scope=''))
            elif isinstance(c, ast.AnnAssign) and owner:
                owner['fields'].append([ast.unparse(c.target) + ': ' + ast.unparse(c.annotation),
                                        c.lineno, 'Python'])
    read(ast.parse(text).body)


def resolve(name, scope, path):
    plain = re.sub('<.*>', '', name)
    parts = scope.split('::')
    while True:
        found = NAME.get('::'.join(parts + [plain]), [])
        if found:
            return next((r for r in found if r['file'] == path), found[0])
        if not parts:
            return None
        parts.pop()


def connect():
    for i, r in enumerate(CLASSES):
        r['id'] = i
    for r in CLASSES:
        for b in r['bases']:
            p = resolve(b['type'], r['q'], r['file'])
            b['id'] = p['id'] if p else b['type']
    for f in DEFS:
        pref, method = f['name'].rsplit('::', 1)
        r = resolve(pref, f['scope'].removesuffix('::'), f['file'])
        if not r:
            FREE.append(f)
            WARNINGS.append((f['file'], f['line'], f['name']))
            continue
        matches = [g for g in r['funcs'] if g['name'] == method and f['key'] == g['key']]
        if len(matches) > 1:
            def params(sig):
                raw = sig.split('(', 1)[-1].rsplit(')', 1)[0]
                return re.sub(r'\s+', '', re.sub(r'=[^,]*', '', raw))
            matches = [g for g in matches if params(g['sig']) == params(f['sig'])]
        if len(matches) == 1:
            matches[0].setdefault('impl', []).append([f['file'], f['line']])
        else:
            WARNINGS.append((f['file'], f['line'], f['name']))
    for r in CLASSES:
        for f in r['funcs']:
            if 'override' in f['flags'] and not f['name'].startswith('~'):
                def find(base):
                    if type(base['id']) is str:
                        return []
                    p = CLASSES[base['id']]
                    for m in p['funcs']:
                        if (m['name'], m['key']) == (f['name'], f['key']) and (
                                'virtual' in m['flags'] or 'override' in m['flags']):
                            return [p['id']]
                    return [x for b in p['bases'] for x in find(b)]
                f['from'] = [x for b in r['bases'] for x in find(b)]
    for f in FREE + [m for r in CLASSES for m in r['funcs']]:
        f.pop('key', None)


def run():
    for path, area, source in sources():
        FILES[path] = area
        {'.py': python_server, '.java': java}.get(Path(path).suffix, cpp)(path, source)
    connect()
    print(len(FILES), 'files,', Counter(r['kind'] for r in CLASSES))
    print(sum(len(r['funcs']) for r in CLASSES), 'members,', len(FREE), 'free functions,',
          len(DEFS), 'qualified definitions,', len(WARNINGS), 'unlinked')
    print(Counter(b['type'].split('<')[0] for r in CLASSES for b in r['bases']))
    for item in WARNINGS[:18]:
        print('Unlinked:', *item)


def write():
    import poster
    if WARNINGS:
        raise ValueError('Resolve unmatched out-of-class definitions before publishing.')
    revision = subprocess.check_output(
        ['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    data = dict(classes=CLASSES, free=FREE, files=FILES, areas=AREAS, version=revision[:7],
                github='../')
    graph = poster.render(data)
    (OUT / 'class-map.svg').write_text(graph, encoding='utf-8', newline='\n')
    template = (HERE / 'reader.html').read_text(encoding='utf-8')
    payload = json.dumps(data, ensure_ascii=False, separators=(',', ':')).replace('<', r'\u003c')
    html = template.replace('<!--POSTER-->', graph).replace('/*ATLAS*/null', payload)
    (OUT / 'class-atlas.html').write_text(html, encoding='utf-8', newline='\n')


if __name__ == '__main__':
    run()
    write()
