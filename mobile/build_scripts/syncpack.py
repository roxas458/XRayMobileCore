#!/usr/bin/env python3
# syncpack.py <repo android dir> <staging gamedata> <overlay1> [<overlay2> ...] [--apply]
# Сравнивает оверлеи репозитория (android/gamedata, android/gamedata_soc ...) с подготовленной папкой патча.
# configs/ в репозитории = config/ в игре. Тексты ui_st_*.xml: rus/ukr -> cp1251, остальные -> cp1252 (как у прежних патчей).
import os, sys, filecmp
args = [a for a in sys.argv[1:] if not a.startswith("--")]
apply = "--apply" in sys.argv
SOC = "--soc" in sys.argv
repo, stage = args[0], args[1]
overlays = args[2:]
changed, added, same = [], [], 0

def enc_for(rel):
    parts = rel.split("/")
    if len(parts) >= 4 and parts[0] in ("config", "configs") and parts[1] == "text" and parts[3].lower().startswith("ui_st_") and parts[3].endswith(".xml"):
        return "cp1251" if parts[2] in ("rus", "ukr") else "cp1252"
    return None

for ov in overlays:
    base = os.path.join(repo, ov)
    for root, dirs, files in os.walk(base):
        for f in files:
            src = os.path.join(root, f)
            rel = os.path.relpath(src, base).replace("\\", "/")
            if SOC and rel.startswith("configs/"):
                rel = "config/" + rel[len("configs/"):]
            if rel.startswith("ui_overlay/"):
                continue  # исходники для инструментов, не данные игры
            dst = os.path.join(stage, rel)
            enc = enc_for(rel)
            if enc:
                raw = open(src, "rb").read()
                try:
                    data = raw.decode("utf-8").encode(enc, errors="replace")
                except UnicodeDecodeError:
                    data = raw
            else:
                data = open(src, "rb").read()
            if os.path.exists(dst):
                if open(dst, "rb").read() == data:
                    same += 1
                    continue
                changed.append(rel)
            else:
                # новые файлы -- только скрипты и текстуры; конфиги, которых не было в прежних патчах, не добавляем
                if not (rel.startswith("scripts/") or rel.startswith("shaders/") or rel.startswith("configs/ui/textures_descr/") or rel.startswith("textures/") or rel.startswith("config/ui/ui_team_panels") or rel.startswith("config/ui/ui_mobile_remote") or rel.startswith("configs/ui/ui_mobile_remote") or rel == "config/ui/ui_custom_msgs.xml" or rel.startswith("config/mod_system_") or rel.startswith("configs/mod_system_") or rel.startswith("configs/ui/zm_") or rel.startswith("config/ui/zm_") or rel.startswith("configs/misc/zm_") or rel.startswith("config/misc/zm_") or rel.startswith("sounds/god_jokes/") or rel.startswith("sounds/remkit/") or rel.startswith("meshes/physics/vehicles/") or rel.startswith("configs/models/vehicles/") or rel.startswith("config/models/vehicles/") or rel.startswith("sounds/car/") or rel == "configs/scripts/pripyat/pri_a28_center_radio.ltx" or rel.startswith("configs/gameplay/") or "/ui_mod_install" in rel or rel.startswith("config/ui/stalkers_ranking")):
                    continue
                added.append(rel)
            if apply:
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                open(dst, "wb").write(data)
print("same", same, "changed", len(changed), "added", len(added), "(applied)" if apply else "(dry run)")
for r in changed: print("  ~", r)
for r in added: print("  +", r)
