#!/bin/bash
# Пересобирает оболочку Oblivion Lost Remake (android/app-olr) из оболочки ТЧ (android/app-soc).
#
# OLR -- мод на основе ТЧ, движок у них один (libmain.so). Оболочка отличается только пакетом, названием,
# списком проверяемых файлов игры, именем общей папки и ключом игры на сайте (счётчик «olr» отдельный).
# Поэтому оболочку OLR не правят руками: правят app-soc, а этот скрипт переносит всё в app-olr.
# Иконки (res/mipmap-*) и build.gradle.kts у OLR свои -- скрипт их не трогает, кроме строк версии/зависимостей.
#
#   bash android/tools/olr/sync_from_soc.sh
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
AND="$(cd "$HERE/../.." && pwd)"
SRC="$AND/app-soc"; DST="$AND/app-olr"
KS="$SRC/src/main/kotlin/app/stalker/shadowofchernobyl"
KD="$DST/src/main/kotlin/app/stalker/oblivionlost"

mkdir -p "$KD"
# Kotlin: всё, что есть в app-soc (файлы OLR, которых там нет, не трогаем).
for f in "$KS"/*.kt; do
  sed -e 's/shadowofchernobyl/oblivionlost/g' "$f" > "$KD/$(basename "$f")"
done

# Ключ игры на сайте.
sed -i 's/private const val GAME = "soc"/private const val GAME = "olr"/' "$KD/SiteLink.kt"

# Общая папка игрока.
sed -i 's/STALKER Shadow of Chernobyl/STALKER Oblivion Lost Remake/g' "$KD"/*.kt

# Название в отчёте о вылете.
sed -i 's/S.T.A.L.K.E.R. Shadow of Chernobyl/S.T.A.L.K.E.R. Oblivion Lost Remake/' "$KD/CrashReport.kt"

# GameFiles: пакет OLR -- это тоже «ТЧ» по типу архивов, но проверяем файлы мода, а не патчи GSC.
sed -i 's/context.packageName.endsWith("oblivionlost") -> Game.SOC/context.packageName.endsWith("oblivionlost") -> Game.SOC/' "$KD/GameFiles.kt"
sed -i -e 's/"S.T.A.L.K.E.R.: Тень Чернобыля" else "S.T.A.L.K.E.R.: Shadow of Chernobyl"/"S.T.A.L.K.E.R.: Oblivion Lost Remake" else "S.T.A.L.K.E.R.: Oblivion Lost Remake"/' \
       -e 's/"В ней лежат файлы gamedata.db0 ... gamedata.dbd." else "It contains the files gamedata.db0 ... gamedata.dbd."/"В ней лежат архивы мода gamedata.db0 ... gamedata.db9 (установленный Oblivion Lost Remake 3.1.6)." else "It contains the mod archives gamedata.db0 ... gamedata.db9 (an installed Oblivion Lost Remake 3.1.6)."/' "$KD/GameFiles.kt"
python3 - "$KD/GameFiles.kt" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p, encoding='utf-8').read()
a = 'Game.SOC -> (0..9).map { "gamedata.db$it" } + listOf("gamedata.dba", "gamedata.dbb")'
# Версия 3.1.6 мода -- десять своих архивов gamedata.db0..db9 (около 10 ГБ против 35 ГБ россыпи файлов): движок читает
# их сам, а слой порта лежит в папке gamedata рядом и перекрывает архивы. Оригинальные архивы ТЧ не нужны.
b = 'Game.SOC -> (0..9).map { "gamedata.db$it" }'
assert a in s, "GameFiles: не нашёл список базовых файлов ТЧ"
s = s.replace(a, b)
a2 = 'Game.SOC -> listOf("gamedata.dbc", "gamedata.dbd")'
assert a2 in s, "GameFiles: не нашёл список архивов последнего патча ТЧ"
s = s.replace(a2, 'Game.SOC -> emptyList()')
open(p, 'w', encoding='utf-8').write(s)
PY

# Правки оболочки только для OLR (автопоиск данных, выбор файлов/XAPK/7z).
python3 "$HERE/shell_olr_patch.py" "$KD"

# Манифест: те же правки, что в app-soc, но с названием и пакетом OLR.
sed -e 's/shadowofchernobyl/oblivionlost/g' -e 's/S.T.A.L.K.E.R. Shadow of Chernobyl/S.T.A.L.K.E.R. Oblivion Lost Remake/g' \
    "$SRC/src/main/AndroidManifest.xml" > "$DST/src/main/AndroidManifest.xml"

# Ресурсы без иконок приложения: xml, значок отчёта, шрифт и полоска загрузки.
mkdir -p "$DST/src/main/res/xml" "$DST/src/main/res/drawable-nodpi"
cp -f "$SRC"/src/main/res/xml/* "$DST/src/main/res/xml/"
cp -f "$SRC"/src/main/res/drawable-nodpi/* "$DST/src/main/res/drawable-nodpi/"
mkdir -p "$DST/src/main/assets"
cp -rf "$SRC/src/main/assets/loading" "$DST/src/main/assets/"

# 7-Zip-JBinding для установщика модов.
mkdir -p "$DST/libs" "$DST/libs-native/arm64-v8a"
cp -f "$SRC"/libs/*.jar "$DST/libs/" 2>/dev/null || true
cp -f "$SRC"/libs-native/arm64-v8a/*.so "$DST/libs-native/arm64-v8a/"

echo "app-olr обновлён из app-soc: $(ls "$KD" | wc -l) файлов Kotlin"