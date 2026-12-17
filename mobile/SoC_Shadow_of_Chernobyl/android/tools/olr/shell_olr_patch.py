#!/usr/bin/env python3
"""Правки оболочки OLR поверх копии из app-soc (sync_from_soc.sh вызывает этот скрипт после копирования).

Что добавляется (в ТЧ и других частях этого нет, данные там вшиты в APK):
  1. Автопоиск архивов мода на устройстве (Android/obb/<пакет>, Download, корень): XAPK-установщики часто кладут данные
     не в папку игры. Найденное переносится в папку ресурсов без участия игрока.
  2. Кнопка «Выбрать файлы»: игрок указывает скачанное -- gamedata.db0..db9, XAPK/ZIP или 7z мода (GamePicker.kt).
Скрипт повторяемый: уже внесённые правки пропускает.
    python3 shell_olr_patch.py <каталог kotlin оболочки OLR>
"""
import os
import shutil
import sys

KD = sys.argv[1]
HERE = os.path.dirname(os.path.abspath(__file__))


def edit(name, steps):
    p = os.path.join(KD, name)
    s = open(p, encoding="utf-8").read()
    for marker, old, new in steps:
        if marker in s:
            continue
        if old not in s:
            print(f"ВНИМАНИЕ {name}: не найден фрагмент для «{marker}»")
            continue
        s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8", newline="\n").write(s)


GF_ADD = r'''
    /**
     * Архивы мода, уже лежащие на устройстве вне папки ресурсов: установщик XAPK кладёт данные в Android/obb/<пакет>,
     * Download и т.п., а не туда, где их ищет игра. Ищет gamedata.db0..dba прямым доступом к файлам (для Download и
     * корня нужно разрешение «Все файлы»; свою папку в Android/obb система открывает без него).
     */
    fun findLocal(context: Context): Map<String, File> {
        val found = HashMap<String, File>()
        if (game != Game.SOC) return found
        val sd = Environment.getExternalStorageDirectory()
        val rootPath = try { root.canonicalPath } catch (_: Exception) { root.path }
        val pkg = context.packageName
        val re = Regex("""^gamedata\.db[0-9a-d]$""")
        fun walk(d: File, depth: Int, maxDepth: Int) {
            if (depth > maxDepth) return
            val list = try { d.listFiles() } catch (_: Exception) { null } ?: return
            for (f in list) {
                if (f.isDirectory) {
                    val canon = try { f.canonicalPath } catch (_: Exception) { f.path }
                    if (canon == rootPath) continue
                    if (d == sd && f.name == "Android") continue
                    walk(f, depth + 1, maxDepth)
                } else {
                    val n = f.name.lowercase(Locale.ROOT)
                    if (re.matches(n) && f.length() > 0 && !found.containsKey(n)) found[n] = f
                }
            }
        }
        walk(File(sd, "Android/obb/$pkg"), 0, 5)
        walk(File(sd, "Android/data/$pkg"), 0, 6)
        walk(File(sd, "Download"), 0, 4)
        walk(File(sd, "Downloads"), 0, 4)
        walk(sd, 0, 2)
        return found
    }

    /** Базовых архивов, которых нет ни в папке ресурсов, ни среди найденных. */
    fun localMissing(found: Map<String, File>): List<String> =
        base.filter { name -> !File(root, name).let { it.isFile && it.length() > 0 } && !found.containsKey(name) }

    /** Переносит найденные архивы в папку ресурсов: переименованием, а если нельзя -- копированием (свои папки установщика после этого освобождаются). */
    @Throws(IOException::class)
    fun adoptLocal(found: Map<String, File>, onProgress: (Progress) -> Unit) {
        root.mkdirs()
        val todo = found.filter { (name, src) -> File(root, name).let { !(it.isFile && it.length() == src.length()) } }
        val total = todo.values.sumOf { it.length() }
        var done = 0L
        var lastReport = 0L
        val buffer = ByteArray(1 shl 20)
        for ((name, src) in todo.entries.sortedBy { it.key }) {
            val target = File(root, name)
            target.delete()
            if (src.renameTo(target)) {
                done += target.length()
                onProgress(Progress(done, total, name))
                continue
            }
            val free = StatFs(root.absolutePath).availableBytes
            if (free < src.length() + SPARE_BYTES) throw NoSpaceException(src.length() + SPARE_BYTES, free)
            val part = File(root, "$name.part")
            src.inputStream().use { inp ->
                part.outputStream().buffered(1 shl 20).use { out ->
                    while (true) {
                        val n = inp.read(buffer)
                        if (n < 0) break
                        out.write(buffer, 0, n)
                        done += n
                        val now = System.nanoTime()
                        if (now - lastReport > 100_000_000L) { lastReport = now; onProgress(Progress(done, total, name)) }
                    }
                }
            }
            if (part.length() != src.length()) { part.delete(); throw IOException("size mismatch for $name") }
            if (!part.renameTo(target)) throw IOException("cannot rename ${part.name}")
            if (src.path.contains("/Android/obb/") || src.path.contains("/Android/data/")) src.delete()
            onProgress(Progress(done, total, name))
        }
    }
'''

edit("GameFiles.kt", [
    ("import android.os.Environment", "import android.os.StatFs\n", "import android.os.Environment\nimport android.os.StatFs\n"),
    ("fun findLocal", "    /** Копирует архивы найденной установки", GF_ADD + "\n    /** Копирует архивы найденной установки"),
    ("Нужны архивы мода",
     'Game.SOC -> if (ru) "В ней лежат архивы мода gamedata.db0 ... gamedata.db9 (установленный Oblivion Lost Remake 3.1.6)." else "It contains the mod archives gamedata.db0 ... gamedata.db9 (an installed Oblivion Lost Remake 3.1.6)."',
     'Game.SOC -> if (ru) "Нужны архивы мода gamedata.db0 ... gamedata.db9 (Oblivion Lost Remake 3.1.6): сами файлы, XAPK или 7z мода." else "The mod archives gamedata.db0 ... gamedata.db9 (Oblivion Lost Remake 3.1.6) are needed: the files themselves, the XAPK or the mod 7z."'),
])

LA_ADOPT = r'''
    private var localTried = false

    /** Данные мода уже на устройстве (XAPK положил их в Android/obb, Download и т.п.): найти и перенести без выбора файлов. */
    private fun adoptLocalFiles(files: GameFiles, state: GameFiles.State) {
        buildScreen()
        buttons.visibility = View.GONE
        bar.visibility = View.VISIBLE
        bar.progress = 0f
        status.text = if (ru()) "Поиск файлов игры..." else "Looking for the game files..."
        detail.text = ""
        installing = true
        Thread({
            try {
                val found = files.findLocal(this)
                val miss = files.localMissing(found)
                LauncherLog.write("поиск на устройстве: найдено ${found.size} (${found.keys.sorted().joinToString(", ")}); не хватает: ${miss.joinToString(", ")}")
                if (miss.isNotEmpty()) {
                    installing = false
                    runOnUiThread { askForGame(files, state, picked = false) }
                    return@Thread
                }
                runOnUiThread {
                    status.text = if (ru()) "Подготовка файлов игры\nЭто может занять несколько минут"
                    else "Preparing the game files\nThis may take a few minutes"
                }
                var lastName = ""
                files.adoptLocal(found) { p ->
                    if (p.name != lastName) {
                        lastName = p.name
                        LauncherLog.write("  ${p.name} (${p.doneBytes shr 20} / ${p.totalBytes shr 20} МБ)")
                    }
                    runOnUiThread {
                        bar.progress = if (p.totalBytes > 0) p.doneBytes.toFloat() / p.totalBytes else 1f
                        detail.text = "${p.doneBytes shr 20} / ${p.totalBytes shr 20} MB\n${p.name}"
                    }
                }
                installing = false
                LauncherLog.write("перенос закончен")
                runOnUiThread { checkGameFiles() }
            } catch (e: Exception) {
                installing = false
                LauncherLog.write("ошибка переноса: ${android.util.Log.getStackTraceString(e)}")
                runOnUiThread {
                    askForGame(files, state, picked = false)
                    status.text = (if (ru()) "Не удалось подготовить файлы: " else "Could not prepare the files: ") +
                        (e.message ?: e.javaClass.simpleName)
                }
            }
        }, "game-files-adopt").also { it.start() }
    }

    private fun browseForFiles() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
            putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true)
        }
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(intent, REQUEST_FILES)
        } catch (e: Exception) {
            LauncherLog.write("выбор файлов недоступен: $e")
            detail.text = if (ru()) "Выбор файлов недоступен на этом устройстве." else "File picker is not available on this device."
        }
    }

    /** Файлы, выбранные кнопкой «Выбрать файлы»: архивы .db, XAPK/ZIP, 7z мода. */
    private fun importFiles(uris: List<android.net.Uri>) {
        val files = GameFiles(this, resourceRoot())
        buttons.visibility = View.GONE
        bar.visibility = View.VISIBLE
        bar.progress = 0f
        status.text = if (ru()) "Чтение выбранных файлов\nЭто может занять несколько минут" else "Reading the chosen files\nThis may take a few minutes"
        detail.text = ""
        installing = true
        Thread({
            try {
                var lastName = ""
                val got = GamePicker.import(this, uris, resourceRoot()) { p ->
                    if (p.name != lastName) {
                        lastName = p.name
                        LauncherLog.write("  ${p.name} (${p.doneBytes shr 20} / ${p.totalBytes shr 20} МБ)")
                    }
                    runOnUiThread {
                        bar.progress = if (p.totalBytes > 0) minOf(1f, p.doneBytes.toFloat() / p.totalBytes) else 1f
                        detail.text = "${p.doneBytes shr 20} / ${p.totalBytes shr 20} MB\n${p.name}"
                    }
                }
                installing = false
                LauncherLog.write("из выбранных файлов: ${got.sorted().joinToString(", ")}")
                runOnUiThread {
                    if (files.state() == GameFiles.State.OK) checkGameFiles()
                    else {
                        val miss = files.localMissing(emptyMap())
                        askForGame(files, GameFiles.State.MISSING, picked = true, missing = miss)
                    }
                }
            } catch (e: GamePicker.NoSpaceException) {
                installing = false
                LauncherLog.write("нет места: нужно ${e.needBytes shr 20} МБ, свободно ${e.freeBytes shr 20} МБ")
                val need = (e.needBytes + (1L shl 30) - 1) shr 30
                runOnUiThread {
                    askForGame(files, GameFiles.State.MISSING, picked = false)
                    status.text = if (ru()) "Не хватает места: нужно около $need ГБ свободной памяти.\nОсвободите место и попробуйте снова."
                    else "Not enough storage: about $need GB of free space is needed.\nFree some space and try again."
                }
            } catch (e: Exception) {
                installing = false
                LauncherLog.write("ошибка выбранных файлов: ${android.util.Log.getStackTraceString(e)}")
                runOnUiThread {
                    askForGame(files, GameFiles.State.MISSING, picked = false)
                    status.text = (if (ru()) "Не удалось прочитать файлы: " else "Could not read the files: ") +
                        (e.message ?: e.javaClass.simpleName)
                }
            }
        }, "game-files-import").also { it.start() }
    }
'''

edit("LauncherActivity.kt", [
    ("localTried = true",
     "        askForGame(files, state, picked = false)\n    }\n\n    private fun askForGame(",
     "        if (files.game == GameFiles.Game.SOC && !localTried) {\n            localTried = true\n            adoptLocalFiles(files, state)\n            return\n        }\n"
     "        askForGame(files, state, picked = false)\n    }\n" + LA_ADOPT + "\n    private fun askForGame("),
    ("browseForFiles() }",
     '        buttons.addView(button(if (ru()) "Обзор" else "Browse") { browseForGame() },',
     '        buttons.addView(button(if (ru()) "Выбрать файлы" else "Choose files") { browseForFiles() },\n'
     '            LinearLayout.LayoutParams(-2, -2).apply { setMargins(margin, 0, margin, 0) })\n'
     '        buttons.addView(button(if (ru()) "Выбрать папку" else "Choose folder") { browseForGame() },'),
    ("Нажмите «Выбрать файлы»",
     'ru -> "Игре требуются лицензионные файлы игры $title версии ${files.version}.\\n" +\n                "Нажмите «Обзор» и выберите папку с установленной игрой."\n'
     '            else -> "The game needs the licensed files of $title, version ${files.version}.\\n" +\n                "Press «Browse» and choose the folder where the game is installed."',
     'ru -> "Игре требуются файлы игры $title версии ${files.version}.\\n" +\n'
     '                "Нажмите «Выбрать файлы» и укажите скачанное (XAPK, архив мода или gamedata.db0 ... db9) либо «Выбрать папку»."\n'
     '            else -> "The game needs the files of $title, version ${files.version}.\\n" +\n'
     '                "Press «Choose files» and pick what you downloaded (XAPK, the mod archive or gamedata.db0 ... db9), or «Choose folder»."'),
    ("requestCode == REQUEST_FILES",
     "        if (requestCode != REQUEST_TREE) return\n",
     "        if (requestCode == REQUEST_FILES) {\n"
     "            if (resultCode != RESULT_OK || data == null) return\n"
     "            val list = ArrayList<android.net.Uri>()\n"
     "            data.data?.let { list.add(it) }\n"
     "            data.clipData?.let { c -> for (i in 0 until c.itemCount) c.getItemAt(i).uri?.let { list.add(it) } }\n"
     '            LauncherLog.write("выбраны файлы: ${list.size}")\n'
     "            if (list.isNotEmpty()) importFiles(list.distinct())\n"
     "            return\n"
     "        }\n"
     "        if (requestCode != REQUEST_TREE) return\n"),
    ("REQUEST_FILES = 4108", "        private const val REQUEST_TREE = 4107", "        private const val REQUEST_TREE = 4107\n        private const val REQUEST_FILES = 4108"),
])

# GamePicker.kt лежит рядом со скриптом: копия попадает в оболочку (sync_from_soc его не удаляет).
src = os.path.join(HERE, "GamePicker.kt")
if os.path.exists(src):
    shutil.copyfile(src, os.path.join(KD, "GamePicker.kt"))
print("оболочка OLR: правки внесены")
