# Сборка APK и IPA мобильного порта S.T.A.L.K.E.R.

Состояние: снимок от 2026-12-09, вместе с правками, которые на тот момент не были закоммичены.

## 1. Что в архиве

Android-архив (`stalker_mobile_sources_2026-12-09.zip`):

| Папка | Игра | Ветка git, из которой снято |
|---|---|---|
| `SoC_Shadow_of_Chernobyl/` | Тень Чернобыля (1.0006) | `soc-support` |
| `CS_Clear_Sky/` | Чистое Небо (1.5.10) | `cs-patch1` |
| `CoP_Call_of_Pripyat/` | Зов Припяти (1.6.02) | `android-cop` |
| `build_scripts/` | рабочие скрипты автора (справочные, см. раздел 7) | |

iOS-архив (`stalker_mobile_ios_sources_2026-12-09.zip`): те же три игры, но с кодом iOS-порта
(ветки `ios-soc`, `ios-cs`, `ios-cop2`) и папкой `ios_scripts/`.

Каждая игра - полное дерево движка (форк OpenXRay xray-16). Они почти одинаковы и отличаются
игровыми слоями и модулями. Собирать каждую нужно отдельно, в своей папке.

Подмодули (`Externals/*`) лежат обычными файлами, уже с нашими правками. В LuaJIT и luabind правки
свои, поэтому заново клонировать подмодули с GitHub не нужно: это сотрёт правки.

**Не входит:** ресурсы игры (архивы `.db`), ключи подписи, `local.properties`, готовые APK/IPA, логи,
история git, iOS SDK. Всё это в разделах ниже.

## 2. Общие требования

- **Хост: Linux или WSL2 (Ubuntu).** С чистого Windows порт не собирается (кросс-сборка LuaJIT и
  скрипты рассчитаны на POSIX). Распаковывайте и собирайте внутри файловой системы Linux,
  не в `/mnt/c`: так быстрее и без проблем с регистром букв в именах файлов.
- Свободно: по 10-15 ГБ на каждую игру под сборку, плюс место под данные игры.
- Интернет при первой настройке: CMake сам скачивает SDL2 2.32.10, OpenAL 1.24.3, lzo, libogg,
  libvorbis, libtheora (см. `cmake/XRay.Android.cmake`). Дальше они кэшируются.
- Инструменты: `ninja`, `python3`, `git`, `iconv`, `unzip`, JDK 17.

### Лицензионные данные игры

Для запуска нужны ваши копии игр (retail): архивы `gamedata.db*` у ТЧ,
`levels/`, `resources/`, `localization/`, `mp/`, `patches/` у ЧН и ЗП. Мы их не передаём.
Каталог данных ниже называется `<DATA>`. Это то, что на устройстве лежит в папке файлов приложения:

```
<DATA>/fsgame.ltx
<DATA>/gamedata/                   <- правки порта поверх архивов (см. 4.3)
<DATA>/gamedata.db0 ... (ТЧ)   или   levels/ resources/ localization/<язык>/ mp/ patches/ (ЧН, ЗП)
```

## 3. Подготовка Android-инструментов (один раз)

```bash
mkdir -p ~/toolchains && cd ~/toolchains
# Android NDK r27d  (https://developer.android.com/ndk/downloads) -> ~/toolchains/android-ndk-r27d
# CMake 3.31.8      (https://cmake.org/download/)                 -> ~/toolchains/cmake-3.31.8
# Android SDK: platform android-35, build-tools 35.0.0 (и 34.0.0), platform-tools -> ~/android-sdk
```

CMake 4.x не подходит: `lzo` требует старую политику. `configure.sh` сам берёт
`~/toolchains/cmake-3.31.8`, если он есть. Версии Gradle (8.11.1), плагина Android (8.7.3) и Kotlin (1.9.25)
подтягиваются автоматически через Gradle wrapper (`android/gradlew` положен в архив).

В каждой игре нужно создать `android/local.properties` с путём к SDK:

```
sdk.dir=/home/<вы>/android-sdk
```

Ключ отладки `~/.android/debug.keystore` создаётся Android Studio или первым запуском Gradle.

## 4. Сборка APK

Все команды - из корня папки нужной игры. Модуль Gradle: у ТЧ `app-soc`, у ЧН и ЗП `app`.
(Есть ещё `app-olr`: это отдельная игра на движке ТЧ, в этой инструкции не нужна.)

### 4.1. Движок

```bash
export ANDROID_NDK_HOME=$HOME/toolchains/android-ndk-r27d
# отдельный кэш зависимостей на каждую игру, если собираете несколько деревьев одновременно:
export XRAY_ANDROID_DEPS_DIR=$HOME/.cache/openxray-android-deps-cop

bash android/configure.sh          # один раз на дерево
ninja -C build-android             # ошибки: grep " error:"
```

`configure.sh` закрепляет нужные параметры: `BUILD_SHARED_LIBS=OFF` (иначе `libmain.so` - пустышка и
APK получится без движка), ABI `arm64-v8a`, API 29, эмулированный TLS (иначе не стартует на Android 9/10),
LuaJIT включён. Не меняйте их.

### 4.2. APK с движком, без игровых данных (быстрый цикл отладки)

```bash
bash android/prepare.sh            # ВСЕГДА перед gradle: иначе в APK старый код
# ТЧ:  bash android/prepare.sh app-soc
cd android && ./gradlew assembleDebug -q
# ТЧ:  ./gradlew :app-soc:assembleDebug -q
```

Результат: `android/app/build/outputs/apk/debug/app-debug.apk` (ТЧ: `android/app-soc/build/outputs/apk/debug/app-soc-debug.apk`).
Такой APK запускает движок, но данных игры внутри нет: их кладут на устройство вручную в
`/sdcard/Android/data/<пакет>/files/` (скрипт `android/tools/push-gamedata.sh`, если он есть в дереве) или
собирают «полный APK» (4.4). Пакеты: `app.stalker.shadowofchernobyl`, `app.stalker.clearsky`, `app.stalker.callofpripyat`.

### 4.3. Слой правок порта (важно)

Скрипты, разметка касаний, тексты и значки порта лежат в репозитории не в `gamedata` игры, а в «оверлеях»:

| Игра | Оверлеи в `android/` |
|---|---|
| ТЧ | `gamedata`, `gamedata_soc` (папка `configs/` в игре называется `config/`) |
| ЧН | `gamedata`, `gamedata_cs` |
| ЗП | `gamedata` |

Их нужно наложить на `<DATA>/gamedata`. Вручную это делать нельзя из-за кодировок: тексты `ui_st_*.xml` у rus/ukr
должны быть cp1251, у остальных языков cp1252. Для этого есть `build_scripts/syncpack.py`:

```bash
# смотреть, что изменится (без --apply ничего не пишет):
python3 build_scripts/syncpack.py android <DATA>/gamedata gamedata gamedata_cs
# применить (для ТЧ добавьте --soc и оверлеи "gamedata gamedata_soc"):
python3 build_scripts/syncpack.py android <DATA>/gamedata gamedata gamedata_cs --apply
```

Без этого шага APK с движком запустится, но порт-скриптов и сенсорного управления в игре не будет.

### 4.4. Полный APK с данными внутри

```bash
python3 android/tools/pack_full_apk.py <base.apk> <DATA> out.raw.apk "<идентификатор сборки>"
$ANDROID_SDK/build-tools/35.0.0/apksigner sign --ks ~/.android/debug.keystore \
    --ks-pass pass:android --key-pass pass:android \
    --v1-signing-enabled false --alignment-preserved true --out final.apk out.raw.apk
$ANDROID_SDK/build-tools/35.0.0/zipalign -c -P 16 4 final.apk
```

`<base.apk>` - debug-APK из 4.2. `pack_full_apk.py` лежит в `SoC_Shadow_of_Chernobyl/android/tools/`
и копия в `build_scripts/`. Запускать с `--alignment-preserved true` обязательно, иначе APK не установится.
`<идентификатор сборки>` - любая строка: приложение перераспаковывает данные, только если она изменилась.
Поэтому для нового патча с тем же идентификатором данные на устройстве не обновятся.

Подпись здесь ключом отладки. Мобильный overlay, шейдеры и fallback-графика управления добавляются в `PortData` отдельно от оригинальных архивов. Мобильный overlay, шейдеры и fallback-графика управления добавляются в `PortData` отдельно от оригинальных архивов. Для публикации используйте собственный ключ. Ключ автора в архив не входит
и не нужен.

## 5. Сборка IPA (iOS)

Берите ветки из iOS-архива: код iOS-порта лежит там, в Android-архиве его нет.
В каждой игре есть `ios/configure.sh` и `ios/package_ipa.py`.

### 5.1. Что нужно скачать самому (вне репозитория)

| Что | Куда | Откуда |
|---|---|---|
| LLVM/clang 21 для Linux | `~/ios/llvm` (или `IOS_LLVM`) | релизы llvm-project на GitHub |
| iOS SDK | `~/ios/sdk-out/darwin.xtoolsdk` (или `IOS_XTOOLSDK`) | `xtool sdk build Xcode.xip ~/ios/sdk-out` |
| MoltenVK для iOS | `~/ios/deps/MoltenVK` (или `IOS_MOLTENVK`) | `MoltenVK-ios.tar` из релизов KhronosGroup/MoltenVK |
| Android NDK r27d | `ANDROID_NDK_HOME` | нужен только из-за исходников glslang |
| CMake 3.31.8, ninja | как в разделе 3 | |

`Xcode.xip` скачивается с сайта Apple для разработчиков под вашим Apple ID. Мы его не передаём и не
можем передать. `xtool` - проект xtool-org на GitHub: он собирает из Xcode.xip SDK для Linux и ставит приложения без Mac.

### 5.2. Движок

```bash
cd <папка игры из iOS-архива>
bash ios/configure.sh
ninja -C build-ios xr_3da
# бинарник: bin/arm64/Release/StalkerMobile
```

Для iOS 15 используйте `BUILD_DIR=build-ios15 IOS_MIN_VERSION=15.0 bash ios/configure.sh`
(см. `ios_scripts/build15.sh`).

### 5.3. IPA с данными

```bash
python3 ios/package_ipa.py <soc|cs|cop> bin/arm64/Release/StalkerMobile <DATA> out.ipa --version 2026.12.09
```

`<DATA>` — корневая папка оригинальной игры, как описано в разделе 5.4. Упаковщик предварительно проверяет обязательные архивы выбранной версии и требует отдельный локализационный `.db` только для CoP и CS. Получается **неподписанный** IPA: его подписывают
при установке под своим Apple ID (`xtool install`, Sideloadly, AltStore). Xcode и Mac не нужны. Для установки
понадобятся ваш Apple ID и устройство, а подписи автора в архиве нет. Как поставить данные отдельно от IPA:
`ios/tools/push_data.sh`.

## 6. Ловушки

- Все скрипты автора ссылаются на пути вида `~/xray-cop`, `~/toolchains`, `/mnt/e/phone_transfer`. Это
  примеры: правьте пути под себя, не запускайте их как есть.
- Патч-APK без наложенных оверлеев (4.3) - «ничего не изменилось». Сначала `syncpack.py`.
- Debug-APK без `prepare.sh` содержит старые `.so`.
- Движок гоняется только с `BUILD_SHARED_LIBS=OFF`; не включайте общие библиотеки.
- Две игры нельзя собирать с одним `XRAY_ANDROID_DEPS_DIR`, если сборки идут одновременно.
- Правки для Android спрятаны за `XR_PLATFORM_ANDROID`/`USE_VK`; Linux- и Windows-сборки не должны ломаться.
- В дереве ЗП лежат файлы `src/xrGame/xrmpe_*` и `src/xrNetServer/empty/xrmpe_desc.h`. На них ссылается остальной
  код, поэтому не удаляйте их. Лаунчер xrMPE в сборки не входит и входить не должен.
- `PROGRESS*.md` и `CLAUDE.md` в каждой игре - журнал решений и правила проекта (на русском/английском). Прочитайте их первыми.

## 7. build_scripts/ и ios_scripts/

Это скрипты, которыми собирал автор. Они справочные: жёстко привязаны к его папкам.

- `mkpatch.sh` - патч-APK (`soc|cop|cs <номер>`): накладывает оверлеи, пакует, подписывает, проверяет.
- `pbuild.sh`, `p1_build.sh`, `cop_only.sh`, `soc_only.sh`, `cs_only.sh`, `build_upd.sh` - ninja, затем gradle, затем патч для нескольких игр подряд.
- `cs_pack.sh` - упаковка патча ЧН.
- `syncpack.py` - наложение оверлеев с перекодировкой (раздел 4.3). Можно использовать как есть.
- `pack_full_apk.py` - упаковщик полного APK.
- `ios_scripts/` - `b1.sh`, `build3.sh`, `pack_all.sh`, `final.sh`, `dec07_a.sh`: сборка и упаковка IPA.
