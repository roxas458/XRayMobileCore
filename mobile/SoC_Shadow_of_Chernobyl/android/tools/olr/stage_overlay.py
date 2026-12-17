#!/usr/bin/env python3
"""Собирает оверлей порта для Oblivion Lost Remake: общий слой android/gamedata + правки OLR (android/gamedata_olr).

  stage_overlay.py <куда> [--check <gamedata мода>]

Что делает: configs/ -> config/ (как называется папка в игре), тексты ui_st_*.xml -- в cp1251 для rus/ukr и cp1252 для остальных
(как в патчах ТЧ), исходники инструментов (ui_overlay/) не кладёт. Файлы, которые уже есть в моде, общим слоем не затираются
(у OLR свой rspec_default.ltx), а слоем gamedata_olr -- заменяются (он для того и сделан: scripts/smart_terrain, news_main,
ui_iconstotal.dds).
"""
import os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
AND = os.path.abspath(os.path.join(HERE, "..", ".."))
out = sys.argv[1]
mod = sys.argv[sys.argv.index("--check") + 1] if "--check" in sys.argv else None

def enc_for(rel):
    p = rel.split("/")
    if len(p) >= 4 and p[0] == "config" and p[1] == "text" and p[3].lower().startswith("ui_st_") and p[3].endswith(".xml"):
        return "cp1251" if p[2] in ("rus", "ukr") else "cp1252"
    return None

def put(base, rel, protect):
    src = os.path.join(base, rel)
    r = rel.replace("\\", "/")
    if r.startswith("configs/"):
        r = "config/" + r[len("configs/"):]
    if r.startswith("ui_overlay/"):
        return 0
    if protect and mod and os.path.exists(os.path.join(mod, r)):
        print("  оставлен файл мода:", r)
        return 0
    dst = os.path.join(out, r)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    enc = enc_for(r)
    raw = open(src, "rb").read()
    if enc:
        try:
            raw = raw.decode("utf-8").encode(enc, errors="replace")
        except UnicodeDecodeError:
            pass
    open(dst, "wb").write(raw)
    return 1

shutil.rmtree(out, ignore_errors=True)
n = 0
# GLSL-шейдеры OpenXRay (рендеры GL/Vulkan порта) лежат в res/gamedata/shaders/gl*: в архивах мода их нет, а раньше они жили в
# россыпи файлов на устройстве. Слой gamedata_olr (свой gl_r1) кладётся ниже и перекрывает эти.
RES = os.path.abspath(os.path.join(AND, "..", "res", "gamedata"))
for sub in ("shaders/gl", "shaders/gl_r1"):
    for root, _, files in os.walk(os.path.join(RES, sub)):
        for f in files:
            n += put(RES, os.path.relpath(os.path.join(root, f), RES), True)
for ov, protect in (("gamedata", True), ("gamedata_olr", False)):
    base = os.path.join(AND, ov)
    for root, _, files in os.walk(base):
        for f in files:
            n += put(base, os.path.relpath(os.path.join(root, f), base), protect)
# «Повелитель Зоны» встроен в порт ТЧ (gamedata_soc), OLR -- мод на ТЧ, поэтому берём те же файлы мода. Исправленные ТЧ-скрипты
# (task_manager, trade_manager, sr_psy_antenna) и правки худа ТЧ сюда не идут: у OLR свои.
ZM = ("scripts/zm_", "config/mod_system_zone_master.ltx", "config/misc/zm_decor_items.ltx", "config/ui/zm_dialog.xml",
      "config/ui/zm_corpses_menu.xml", "sounds/god_jokes/", "sounds/remkit/", "textures/ui/zm_corpses_menu.dds")
base = os.path.join(AND, "gamedata_soc")
for root, _, files in os.walk(base):
    for f in files:
        rel = os.path.relpath(os.path.join(root, f), base).replace("\\", "/")
        if rel.startswith(ZM):
            n += put(base, rel, True)

# Вкладка «Игра» опций: узел OLR собирается из узла ТЧ нового общего слоя (см. build_olr_opts.py).
import subprocess
for v in ("", "_16"):
    dst = os.path.join(out, "config", "ui", "ui_mm_opt_touch%s.xml" % v)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    subprocess.check_call([sys.executable, os.path.join(HERE, "build_olr_opts.py"),
                           os.path.join(AND, "gamedata", "configs", "ui", "ui_mm_opt_touch%s.xml" % v), dst])
    n += 1
print("файлов в оверлее:", n, "->", out)