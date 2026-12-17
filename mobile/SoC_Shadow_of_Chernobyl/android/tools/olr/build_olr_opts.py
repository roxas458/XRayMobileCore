#!/usr/bin/env python3
"""Вкладка «Игра» опций OLR: узел opt_gameplay_mobile_olr собирается из узла ТЧ (opt_gameplay_mobile_soc) нового общего слоя.

Раньше у OLR был урезанный узел, и новые строки порта (установка модов, «Повелитель Зоны», язык, поле зрения, скроллбар)
в нём отсутствовали, а скрипт ui_mm_opt_mobile.script их ждёт. Теперь узел берётся целиком, а положение строк подгоняется
под вкладку мода (у мода свои элементы слева): правый столбец от x=245, левый -- x=20.
Запуск: python3 build_olr_opts.py <ui_mm_opt_touch.xml общий> <куда писать>
"""
import re, sys

src, dst = sys.argv[1], sys.argv[2]
s = open(src, encoding='utf-8').read()
m = re.search(r'\t<opt_gameplay_mobile_soc>.*?\t</opt_gameplay_mobile_soc>\n', s, re.S)
assert m, "нет узла opt_gameplay_mobile_soc"
node = m.group(0).replace('opt_gameplay_mobile_soc', 'opt_gameplay_mobile_olr')

# Положения (x, y) строк под вкладку мода: имя элемента -> (x, y).
POS = {
    'check_autosave': (20, 252), 'check_zm': (20, 278),
    'check_mods': (245, 200), 'btn_install_mod': (245, 226), 'btn_delete_mods': (331, 226),
    'check_intro': (245, 252), 'check_fps': (245, 278),
    # Нижние кнопки на 10 ниже, чем у мода (y 290), иначе они налезают на строку «Счётчик FPS».
    'btn_updates': (342, 302),
}
def move(node, name, x, y):
    return re.sub(r'(<%s )x="[-0-9.]+" y="[-0-9.]+"' % name, r'\1x="%d" y="%d"' % (x, y), node, count=1)
for n, (x, y) in POS.items():
    node = move(node, n, x, y)

out = s[:m.end()] if False else s
# старый узел OLR заменяем новым
old = re.search(r'\t<opt_gameplay_mobile_olr>.*?\t</opt_gameplay_mobile_olr>\n', out, re.S)
if old:
    out = out[:old.start()] + node + out[old.end():]
else:
    out = out[:m.end()] + node + out[m.end():]
open(dst, 'w', encoding='utf-8', newline='').write(out)
print("узел OLR:", node.count('\n'), "строк ->", dst)
