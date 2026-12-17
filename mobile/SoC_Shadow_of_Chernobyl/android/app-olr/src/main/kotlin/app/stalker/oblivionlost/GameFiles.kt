package app.stalker.oblivionlost

import android.content.Context
import android.net.Uri
import android.os.Environment
import android.os.StatFs
import android.provider.DocumentsContract
import java.io.File
import java.io.IOException
import java.util.Locale

/**
 * Лицензионные архивы игры (.db) в папке ресурсов приложения.
 *
 * Патч (APK без вшитых архивов) приносит только gamedata порта: без архивов игры движок падал при загрузке.
 * Теперь лаунчер сначала проверяет архивы и нужную версию (ТЧ 1.0006, ЧН 1.5.10, ЗП 1.6.02), а если их нет --
 * просит игрока выбрать папку с установленной игрой и копирует архивы оттуда.
 *
 * Раскладка папки ресурсов -- как в полном APK: архивы ТЧ лежат в корне, у ЧН и ЗП -- в resources/, levels/,
 * patches/, mp/, localization/ (язык -- подпапкой: localization/rus/xrussian.db; так движок находит языки).
 * Установка с ПК раскладывает языки плоско (Localization/xrussian.db) -- при копировании они переносятся в подпапки.
 */
class GameFiles(context: Context, private val root: File) {
    enum class Game { SOC, CS, COP }

    enum class State { OK, MISSING, OLD_VERSION }

    class Progress(val doneBytes: Long, val totalBytes: Long, val name: String)

    class NoSpaceException(val needBytes: Long, val freeBytes: Long) : IOException("no space")

    val game: Game = when {
        context.packageName.endsWith("oblivionlost") -> Game.SOC
        context.packageName.endsWith("callofpripyat") -> Game.COP
        else -> Game.CS
    }

    val version: String = when (game) {
        Game.SOC -> "1.0006"
        Game.CS -> "1.5.10"
        Game.COP -> "1.6.02"
    }

    /** Без чего игра не запустится (базовые архивы любой версии). */
    private val base: List<String> = when (game) {
        Game.SOC -> (0..9).map { "gamedata.db$it" }
        Game.CS -> listOf("resources/configs.db") + (0..2).map { "resources/resources.db$it" } +
            (0..2).map { "levels/levels.db$it" }
        Game.COP -> listOf("resources/configs.db") + (0..4).map { "resources/resources.db$it" } +
            (0..1).map { "levels/levels.db$it" }
    }

    /** Архивы последнего патча: по ним видно, что версия -- нужная, а не ниже. */
    private val patch: List<String> = when (game) {
        Game.SOC -> emptyList()
        Game.CS -> listOf("patches/xpatch_10.db")
        Game.COP -> listOf("patches/xpatch_02.db")
    }

    private fun present(list: List<String>, have: (String) -> Boolean) = list.all(have)

    private fun stateOf(have: (String) -> Boolean): State = when {
        !present(base, have) -> State.MISSING
        !present(patch, have) -> State.OLD_VERSION
        else -> State.OK
    }

    /** Что лежит в папке ресурсов приложения. */
    fun state(): State = stateOf { File(root, it).let { f -> f.isFile && f.length() > 0 } }

    /** Файл выбранной папки: документ и размер. */
    class Doc(val id: String, val size: Long)

    /** Найденная в выбранной папке установка: путь назначения (как в папке ресурсов) -> документ. */
    inner class Source(val tree: Uri, val files: Map<String, Doc>) {
        val state: State = stateOf { files.containsKey(it) }
        val totalBytes: Long get() = files.values.sumOf { it.size }
    }

    private fun children(context: Context, tree: Uri, parentId: String): List<Triple<String, String, Pair<Boolean, Long>>> {
        val out = ArrayList<Triple<String, String, Pair<Boolean, Long>>>()
        val uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId)
        val cols = arrayOf(
            DocumentsContract.Document.COLUMN_DOCUMENT_ID,
            DocumentsContract.Document.COLUMN_DISPLAY_NAME,
            DocumentsContract.Document.COLUMN_MIME_TYPE,
            DocumentsContract.Document.COLUMN_SIZE,
        )
        context.contentResolver.query(uri, cols, null, null, null)?.use { c ->
            while (c.moveToNext()) {
                val id = c.getString(0) ?: continue
                val name = c.getString(1) ?: continue
                val dir = c.getString(2) == DocumentsContract.Document.MIME_TYPE_DIR
                val size = if (c.isNull(3)) 0L else c.getLong(3)
                out.add(Triple(id, name, dir to size))
            }
        }
        return out
    }

    private fun isArchive(name: String) = Regex("""^.+\.db[0-9a-z]?$""").matches(name)

    /** Папка языка для архива локализации ПК-установки: xrussian.db -> rus, xenglish.db -> eng. */
    private fun languageDir(name: String): String? {
        val m = Regex("""^x([a-z]+)\.db$""").find(name) ?: return null
        val lang = m.groupValues[1]
        return when (lang) {
            "russian" -> "rus"; "english" -> "eng"; "ukrainian" -> "ukr"; "german" -> "ger"
            "french" -> "fra"; "italian" -> "ita"; "spanish" -> "spa"; "polish" -> "pol"
            else -> lang.take(3)
        }
    }

    /** Архивы установки в папке документа (без поиска глубже). */
    private fun collect(context: Context, tree: Uri, dirId: String): Map<String, Doc> {
        val files = HashMap<String, Doc>()
        for ((id, rawName, info) in children(context, tree, dirId)) {
            val name = rawName.lowercase(Locale.ROOT)
            val (dir, size) = info
            if (!dir) {
                // Только архивы самой игры (db0..db9, dba..dbd): gamedata.dbe и дальше -- архивы модов (Золотой Шар и др.),
                // они ставятся через «Моды», а не копируются как файлы игры.
                if (game == Game.SOC && Regex("""^gamedata\.db[0-9a-d]$""").matches(name)) files[name] = Doc(id, size)
                continue
            }
            if (game == Game.SOC) continue
            when (name) {
                "resources", "levels", "mp" -> for ((cid, cname, cinfo) in children(context, tree, id)) {
                    val n = cname.lowercase(Locale.ROOT)
                    if (!cinfo.first && isArchive(n)) files["$name/$n"] = Doc(cid, cinfo.second)
                }
                "patches" -> for ((cid, cname, cinfo) in children(context, tree, id)) {
                    val n = cname.lowercase(Locale.ROOT)
                    // Только архивы патчей GSC: свои архивы сборки порт приносит сам.
                    if (!cinfo.first && Regex("""^xpatch_\d+\.db$""").matches(n)) files["patches/$n"] = Doc(cid, cinfo.second)
                }
                "localization" -> for ((cid, cname, cinfo) in children(context, tree, id)) {
                    val n = cname.lowercase(Locale.ROOT)
                    if (cinfo.first) {
                        // Уже разложено по языкам (папка ресурсов другого телефона).
                        for ((lid, lname, linfo) in children(context, tree, cid)) {
                            val ln = lname.lowercase(Locale.ROOT)
                            // Папка языка -- по имени архива (xenglish.db -> eng): у ПК-установок OpenXRay папки «en», «fr».
                            if (!linfo.first && isArchive(ln)) files["localization/${languageDir(ln) ?: n}/$ln"] = Doc(lid, linfo.second)
                        }
                    } else if (isArchive(n)) {
                        val lang = languageDir(n)
                        files[if (lang != null) "localization/$lang/$n" else "localization/$n"] = Doc(cid, cinfo.second)
                    }
                }
            }
        }
        return files
    }

    /**
     * Ищет установку в выбранной папке и в её подпапках (на два уровня: игрок мог выбрать папку «Игры»).
     * Возвращает лучшую находку: нужной версии, иначе более старую, иначе пустую.
     */
    fun scan(context: Context, tree: Uri): Source {
        val rootId = DocumentsContract.getTreeDocumentId(tree)
        var best = Source(tree, collect(context, tree, rootId))
        if (best.state == State.OK) return best
        val queue = ArrayDeque(listOf(rootId to 0))
        while (queue.isNotEmpty()) {
            val (id, depth) = queue.removeFirst()
            if (depth >= 2) continue
            for ((cid, _, info) in children(context, tree, id)) {
                if (!info.first) continue
                val found = Source(tree, collect(context, tree, cid))
                if (found.state.ordinal < best.state.ordinal || (found.state == best.state && found.files.size > best.files.size)) {
                    best = found
                    if (best.state == State.OK) return best
                }
                queue.addLast(cid to depth + 1)
            }
        }
        return best
    }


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
            val free = freeSpaceOf(root)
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

    /** Копирует архивы найденной установки в папку ресурсов; совпавшие по размеру пропускает. */
    @Throws(IOException::class)
    fun copy(context: Context, source: Source, onProgress: (Progress) -> Unit) {
        root.mkdirs()
        val todo = source.files.filter { (path, doc) ->
            val f = File(root, path)
            !(f.isFile && f.length() == doc.size)
        }
        val total = todo.values.sumOf { it.size }
        val free = freeSpaceOf(root)
        if (free < total + SPARE_BYTES) throw NoSpaceException(total + SPARE_BYTES, free)
        var done = 0L
        var lastReport = 0L
        val buffer = ByteArray(1 shl 20)
        for ((path, doc) in todo.entries.sortedBy { it.key }) {
            val target = File(root, path)
            target.parentFile?.mkdirs()
            val part = File(target.parentFile, target.name + ".part")
            val uri = DocumentsContract.buildDocumentUriUsingTree(source.tree, doc.id)
            val input = context.contentResolver.openInputStream(uri) ?: throw IOException("cannot open $path")
            input.use { inp ->
                part.outputStream().buffered(1 shl 20).use { out ->
                    while (true) {
                        val n = inp.read(buffer)
                        if (n < 0) break
                        out.write(buffer, 0, n)
                        done += n
                        val now = System.nanoTime()
                        if (now - lastReport > 100_000_000L) {
                            lastReport = now
                            onProgress(Progress(done, total, path))
                        }
                    }
                }
            }
            if (doc.size > 0 && part.length() != doc.size) {
                part.delete()
                throw IOException("size mismatch for $path: ${part.length()} != ${doc.size}")
            }
            target.delete()
            if (!part.renameTo(target)) throw IOException("cannot rename ${part.name}")
            onProgress(Progress(done, total, path))
        }
    }

    /** Название части для сообщений игроку. */
    fun title(ru: Boolean): String = when (game) {
        Game.SOC -> if (ru) "S.T.A.L.K.E.R.: Oblivion Lost Remake" else "S.T.A.L.K.E.R.: Oblivion Lost Remake"
        Game.CS -> if (ru) "S.T.A.L.K.E.R.: Чистое небо" else "S.T.A.L.K.E.R.: Clear Sky"
        Game.COP -> if (ru) "S.T.A.L.K.E.R.: Зов Припяти" else "S.T.A.L.K.E.R.: Call of Pripyat"
    }

    /** Подсказка, какую папку выбрать. */
    fun folderHint(ru: Boolean): String = when (game) {
        Game.SOC -> if (ru) "Нужны архивы мода gamedata.db0 ... gamedata.db9 (Oblivion Lost Remake 3.1.6): сами файлы, XAPK или 7z мода." else "The mod archives gamedata.db0 ... gamedata.db9 (Oblivion Lost Remake 3.1.6) are needed: the files themselves, the XAPK or the mod 7z."
        else -> if (ru) "В ней есть папки resources, levels и patches." else "It contains the folders resources, levels and patches."
    } + if (ru) "\nСаму папку «Download» Android выбрать не даёт -- положите игру в папку внутри неё."
    else "\nAndroid does not allow choosing «Download» itself -- put the game into a folder inside it."

    /** Чего не хватает в найденной папке: базовые архивы, затем архивы патча (для сообщения игроку). */
    fun missingIn(found: Collection<String>): List<String> =
        (base + patch).filter { it !in found }

    /** Чего не хватает до нужной версии (в папке ресурсов; если там всё есть -- весь список). */
    fun patchHint(): String = patch.filter { !File(root, it).isFile }.ifEmpty { patch }.joinToString(", ")

    companion object {
        private const val SPARE_BYTES = 256L shl 20
    }
}
