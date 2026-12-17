package app.stalker.oblivionlost

import android.content.Context
import android.net.Uri
import android.os.StatFs
import android.provider.OpenableColumns
import net.sf.sevenzipjbinding.ExtractAskMode
import net.sf.sevenzipjbinding.ExtractOperationResult
import net.sf.sevenzipjbinding.IArchiveExtractCallback
import net.sf.sevenzipjbinding.IInStream
import net.sf.sevenzipjbinding.ISequentialOutStream
import net.sf.sevenzipjbinding.PropID
import net.sf.sevenzipjbinding.SevenZip
import net.sf.sevenzipjbinding.SevenZipException
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.nio.ByteBuffer
import java.nio.channels.FileChannel
import java.util.Locale
import java.util.zip.ZipInputStream

/**
 * Выбор файлов игры кнопкой «Файлы»: игрок указывает то, что скачал (в «Download» папку выбрать нельзя, а файлы можно).
 * Понимает три вида: сами архивы gamedata.db0 ... db9, XAPK/ZIP со сборкой (архивы читаются потоком прямо из него,
 * без временной копии) и 7z мода (оригинальная раздача Oblivion Lost Remake). Нужные архивы кладутся в папку ресурсов.
 */
object GamePicker {
    class Progress(val doneBytes: Long, val totalBytes: Long, val name: String)

    class NoSpaceException(val needBytes: Long, val freeBytes: Long) : IOException("no space")

    private val dbName = Regex("""^gamedata\.db[0-9a-d]$""")
    private const val SPARE_BYTES = 256L shl 20

    private class Info(val name: String, val size: Long)

    private fun info(context: Context, uri: Uri): Info {
        var name = uri.lastPathSegment?.substringAfterLast('/') ?: "file"
        var size = 0L
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                if (!c.isNull(0)) name = c.getString(0)
                if (!c.isNull(1)) size = c.getLong(1)
            }
        }
        return Info(name, size)
    }

    private class Writer(val root: File, val total: Long, val onProgress: (Progress) -> Unit) {
        var done = 0L
        var last = 0L
        var current = ""
        val saved = HashSet<String>()

        fun open(name: String, size: Long): OutputStream? {
            val target = File(root, name)
            if (size > 0 && target.isFile && target.length() == size) { // уже лежит
                done += size
                saved.add(name)
                return null
            }
            target.delete()
            val part = File(root, "$name.part")
            current = name
            return object : java.io.FilterOutputStream(part.outputStream().buffered(1 shl 20)) {
                override fun write(b: ByteArray, off: Int, len: Int) {
                    out.write(b, off, len)
                    add(len)
                }
                override fun write(b: Int) { out.write(b); add(1) }
                override fun close() {
                    super.close()
                    if (size > 0 && part.length() != size) { part.delete(); throw IOException("size mismatch for $name") }
                    if (!part.renameTo(target)) throw IOException("cannot rename ${part.name}")
                    saved.add(name)
                }
            }
        }

        fun add(n: Int) {
            done += n
            val now = System.nanoTime()
            if (now - last > 100_000_000L) {
                last = now
                onProgress(Progress(done, total, current))
            }
        }
    }

    private fun copy(input: InputStream, out: OutputStream, buf: ByteArray) {
        while (true) {
            val n = input.read(buf)
            if (n < 0) break
            out.write(buf, 0, n)
        }
    }

    /** Читает выбранные файлы и кладёт найденные архивы в root. Возвращает имена положенных (и уже лежавших) архивов. */
    @Throws(IOException::class)
    fun import(context: Context, uris: List<Uri>, root: File, onProgress: (Progress) -> Unit): Set<String> {
        root.mkdirs()
        val infos = uris.map { it to info(context, it) }
        val total = infos.sumOf { it.second.size }
        val free = StatFs(root.absolutePath).availableBytes
        // Архивы занимают не больше, чем выбранные файлы (у XAPK/7z -- меньше, но точно заранее не известно).
        if (free < total + SPARE_BYTES) throw NoSpaceException(total + SPARE_BYTES, free)
        val w = Writer(root, total, onProgress)
        val buf = ByteArray(1 shl 20)
        for ((uri, inf) in infos) {
            val lower = inf.name.lowercase(Locale.ROOT)
            val head = ByteArray(4)
            val n = context.contentResolver.openInputStream(uri)?.use { it.read(head) } ?: throw IOException("cannot open ${inf.name}")
            when {
                dbName.matches(lower) -> {
                    val out = w.open(lower, inf.size)
                    if (out != null) out.use { o -> context.contentResolver.openInputStream(uri)!!.use { copy(it, o, buf) } }
                }
                n >= 2 && head[0] == 'P'.code.toByte() && head[1] == 'K'.code.toByte() -> {
                    context.contentResolver.openInputStream(uri)!!.buffered(1 shl 20).use { raw ->
                        val zip = ZipInputStream(raw)
                        while (true) {
                            val e = zip.nextEntry ?: break
                            val base = e.name.substringAfterLast('/').lowercase(Locale.ROOT)
                            if (e.isDirectory || !dbName.matches(base)) continue
                            val out = w.open(base, e.size)
                            if (out != null) out.use { o -> copy(zip, o, buf) }
                        }
                    }
                }
                n >= 3 && head[0] == '7'.code.toByte() && head[1] == 'z'.code.toByte() && head[2] == 0xBC.toByte() -> import7z(context, uri, w)
                else -> {} // чужой файл: пропускаем, потом лаунчер скажет, чего не хватает
            }
        }
        return w.saved
    }

    private class FdStream(val ch: FileChannel) : IInStream {
        override fun seek(offset: Long, origin: Int): Long {
            val pos = when (origin) {
                0 -> offset
                1 -> ch.position() + offset
                else -> ch.size() + offset
            }
            ch.position(pos)
            return pos
        }
        override fun read(data: ByteArray): Int {
            val n = ch.read(ByteBuffer.wrap(data))
            return if (n < 0) 0 else n
        }
        override fun close() {}
    }

    private fun import7z(context: Context, uri: Uri, w: Writer) {
        try {
            System.loadLibrary("7-Zip-JBinding")
            SevenZip.initLoadedLibraries()
        } catch (e: Throwable) {
            throw IOException("7z: ${e.message ?: e.javaClass.simpleName}")
        }
        val pfd = context.contentResolver.openFileDescriptor(uri, "r") ?: throw IOException("cannot open 7z")
        pfd.use {
            java.io.FileInputStream(it.fileDescriptor).use { fis ->
                val arc = SevenZip.openInArchive(null, FdStream(fis.channel))
                try {
                    val byIndex = HashMap<Int, Pair<String, Long>>()
                    for (i in 0 until arc.numberOfItems) {
                        if (arc.getProperty(i, PropID.IS_FOLDER) == true) continue
                        val path = (arc.getProperty(i, PropID.PATH) as? String) ?: continue
                        val base = path.replace('\\', '/').substringAfterLast('/').lowercase(Locale.ROOT)
                        if (dbName.matches(base)) byIndex[i] = base to ((arc.getProperty(i, PropID.SIZE) as? Number)?.toLong() ?: 0L)
                    }
                    if (byIndex.isEmpty()) return
                    arc.extract(byIndex.keys.sorted().toIntArray(), false, object : IArchiveExtractCallback {
                        private var cur: OutputStream? = null
                        override fun setTotal(total: Long) {}
                        override fun setCompleted(complete: Long) {}
                        override fun getStream(index: Int, mode: ExtractAskMode): ISequentialOutStream? {
                            if (mode != ExtractAskMode.EXTRACT) return null
                            val (name, size) = byIndex[index] ?: return null
                            cur = w.open(name, size)
                            val o = cur ?: return ISequentialOutStream { d -> d.size }
                            return ISequentialOutStream { d -> o.write(d); d.size }
                        }
                        override fun prepareOperation(mode: ExtractAskMode) {}
                        override fun setOperationResult(result: ExtractOperationResult) {
                            try { cur?.close() } catch (e: IOException) { throw SevenZipException(e.message) }
                            cur = null
                            if (result != ExtractOperationResult.OK) throw SevenZipException("extract: $result")
                        }
                    })
                } finally {
                    arc.close()
                }
            }
        }
    }
}
