"""A dependency-free vector poster. Source IDs are also used by the offline reader."""
from html import escape
from math import ceil
import re

# Labels describe representative entry points. Family membership is always parsed.
ROWS = [
    ('01', '会话与战斗对象', [('GameSession', '两套客户端共用会话'), ('Combatant', '角色与怪物共享属性'),
                        ('IAction', '动作接口与模板基类'), ('IState', '状态回调')]),
    ('02', '战斗输入与呈现', [('IBattleSessionFlow', '战斗结束与放弃'), ('IDeckViewData', '主牌组数据'),
                         ('IGameFlowHandler', '暂停与导航'), ('IBattleInputHandler', '指针与滚轮'),
                         ('IBattleLayoutQuery', '命中检测'), ('IBattleUiFeedback', '拖动与提示')]),
    ('03', '通信与内容', [('IMultiplayerTransport', '指令与快照'), ('IContentCatalog', '内容查询')]),
    ('04', '平台与外部基类', [('cocos2d::Application', '私有继承'), ('Cocos2dxActivity', 'Android 入口'),
                           ('ui::EditBoxDelegate', '移动端输入框'), ('std::streambuf', '命令行输出'),
                           ('cocos2d::Layer', '战斗交互层')]),
    ('05', '场景与控件', [('cocos2d::Scene', '场景'), ('cocos2d::Node', '直接继承 Node 的控件')]),
    ('06', '规则的具体实现', [('ActionBase', '每个动作传入自身与 CombatEngine'),
                          ('IPotionEffect', '药水效果'), ('IMonsterAI', '怪物行动策略')]),
]
MATRIX = [
    ('全局', ['GameSession', 'UserSettings'], ['TouchInputField', 'TitleScene · 交互方法'], ['TitleScene', 'MultiplayerLobbyScene']),
    ('单局', ['RunState', 'ShopModel'], ['bindMapInput()', 'ShopScene · 交互方法'], ['MapScene', 'ShopScene']),
    ('战斗', ['BattleService', 'CombatEngine'], ['CombatScene', 'BattleInteractionLayer'], ['BattleRenderer', 'Playback']),
]


def short(r):
    if r['kind'] == 'Java':
        return r['q'].split('.')[-1]
    name = r['q'].replace('spire::', '').split('::')
    return '::'.join(name[-2:]) if name[-1] == 'Impl' else name[-1]


def render(data):
    items = data['classes']
    rows = []
    ink, grey, paper = '#122e44', '#486078', '#f5f7fa'
    colors = ['#135dac', '#097465', '#8449a5']
    W = 1680

    def box(x, y, w, h, color, edge='none', radius=9):
        rows.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}" fill="{color}" stroke="{edge}"/>')

    def text(x, y, value, size=19, color=ink, bold=False, mono=False, maxw=0):
        value = str(value)
        length = sum(1 if ord(k) < 128 else 1.72 for k in value)
        if maxw:
            size = min(size, round(maxw / max(1, length * .63), 1))
        family = 'Consolas, monospace' if mono else 'Segoe UI, sans-serif'
        rows.append(f'<text x="{x}" y="{y}" font-family="{family}" font-size="{size}" '
                    f'font-weight="{650 if bold else 400}" fill="{color}">{escape(value)}</text>')

    def method(f):
        if 'pure' in f['flags']:
            return 'P  ' + f['name'] + '()'
        if 'virtual' in f['flags']:
            return 'V  ' + f['name'] + '()'
        if 'override' in f['flags'] or '@Override' in f['flags']:
            return 'R  ' + f['name'] + '()'
        return f['name'] + '()'

    groups = {}
    for r in items:
        for b in r['bases']:
            parent = items[b['id']] if isinstance(b['id'], int) else None
            key = short(parent) if parent else b['type']
            groups.setdefault(key, (parent, []))[1].append(r)

    box(0, 0, W, 154, ink, radius=0)
    text(54, 42, 'SPIRE CAMPAIGN    /    CODE ATLAS                                     ' + data['version'], 20, '#87d8ca', True, True)
    text(51, 104, '项目架构与类继承图', 47, '#ffffff', True)
    text(900, 59, 'P  纯虚函数      V  虚函数      R  重写或覆盖', 21, '#ecf2f9', True)
    text(900, 99, '空心三角指向基类。右侧同组的类型分别直接继承它。', 19, '#ccdae8')
    text(900, 130, '多重继承会重复出现。图中选列方法，完整签名见类索引。', 18, '#ccdae8')
    text(52, 208, '九层分工', 30, ink, True)
    text(232, 206, '按职责列出代表类型或函数。同一场景的方法可以分布在两个目录。', 20, grey)
    for k, title in enumerate(['逻辑  /  规则与状态', '交互  /  输入与提交', '渲染  /  画面与反馈']):
        x = 188 + k * 485
        box(x, 230, 469, 49, colors[k])
        text(x + 20, 262, title, 21, '#ffffff', True)
    for index, (title, *modules) in enumerate(MATRIX):
        y = 291 + 83 * index
        text(54, y + 45, title, 24, ink, True)
        for col, names in enumerate(modules):
            x = 188 + col * 485
            box(x, y, 469, 73, '#ffffff', '#d2dee7')
            for j, label in enumerate(names):
                text(x + 20, y + 29 + 27 * j, label, 20, colors[col], True, True, 430)
    y = 565
    for num, title, families in ROWS:
        text(52, y + 29, num, 23, colors[0], True, True)
        text(110, y + 29, title, 28, ink, True)
        if num == '02':
            text(525, y + 29, 'CombatScene 还继承 cocos2d::Scene。BattleRenderer 同时实现两个接口。', 19, grey)
        if num == '05':
            text(525, y + 29, 'Cocos2d-x 中 Scene 与 Layer 也继承 Node。这里只统计项目直接声明的关系。', 19, grey)
        y += 51
        for i, (key, note) in enumerate(families):
            parent, derived = groups.pop(key)
            wide = num in ('05', '06')
            x = 52 if wide or i % 2 == 0 else 854
            width, split = (1576, 360) if wide else (774, 331)
            cols = (3 if key == 'ActionBase' else 4) if wide else 1
            dh = 41 if wide else 34
            h = max(111 if wide else 105, 22 + dh * ceil(len(derived)/cols))
            if num == '03':
                h = max(h, 125)
            col = colors[1] if parent else colors[0]
            box(x, y, width, h, '#ffffff', '#cddbe4')
            if parent:
                rows.append(f'<g data-id="{parent["id"]}">')
            text(x+17, y+23, note, 16, grey, maxw=split-52)
            text(x+17, y+52, key, 22, col, True, True, split-50)
            if parent:
                fs = [f for f in parent['funcs'] if not f['name'].startswith('~')]
                fs.sort(key=lambda f: 0 if 'pure' in f['flags'] else 1)
                if key == 'Combatant':
                    fs = [f for f in parent['funcs'] if f['name'] == '~Combatant']
                for j, f in enumerate(fs[:1 if h < 140 else 3]):
                    text(x+17, y+81+23*j, method(f), 17, grey, mono=True, maxw=split-50)
                rows.append('</g>')
            else:
                text(x+17, y+81, '外部类型', 17, grey)
            a, t = x + split - 24, y + h//2
            rows.append(f'<path d="M{a} {t}l16 -9v18z M{a+16} {t}h25" fill="none" stroke="{col}" stroke-width="2"/>')
            start = x + split + 17
            box(start, y + 8, width-split-26, h-16, '#ecf5f2' if parent else '#edf4fd')
            cw = (width-split-32)/cols
            for n, sub in enumerate(derived):
                xx, yy = start + (n%cols)*cw + 12, y + 12 + (n//cols+.5)*dh + (h-22-ceil(len(derived)/cols)*dh)/2
                rows.append(f'<g data-id="{sub["id"]}">')
                label = short(sub)
                over = [f for f in sub['funcs'] if set(f['flags']) & {'override', '@Override'} and not f['name'].startswith('~')]
                if parent:
                    # A multi-base class must illustrate this particular interface.
                    over = [f for f in over if parent['id'] in f.get('from', [])]
                    over.sort(key=lambda f: f['name'] != fs[0]['name'] if fs else False)
                with_method = not wide and len(derived) == 1 and over
                text(xx, yy+5-(13 if with_method else 0), label, 19, ink, True, True, cw-19)
                if with_method:
                    text(xx, yy+21, method(over[0]), 17, col, mono=True, maxw=cw-20)
                rows.append('</g>')
            if wide or i % 2 or i+1 == len(families):
                y += h + 14
        y += 21
    if groups:
        raise ValueError('New base classes need a poster section: ' + ', '.join(groups))
    box(52, y, 1576, 80, ink)
    count = sum(len(r['bases']) for r in items)
    text(76, y+33, f'{count} 条直接继承关系  ·  仅统计项目端声明  ·  模板按基类汇总  ·  图中的 C++ 继承除特别注明外均为 public', 20, '#ffffff')
    text(76, y+61, '独立类型与未实现接口可查 class-atlas.html。云中继通过协议与客户端通信，没有跨语言继承。', 18, '#ccdae8')
    H = y + 120
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" '
            f'role="img" aria-label="九层与直接继承关系"><rect width="100%" height="100%" fill="{paper}"/>\n'
            + '\n'.join(rows) + '\n</svg>\n')
