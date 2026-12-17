package app.stalker.shadowofchernobyl

import android.app.Activity
import android.content.ContentProvider
import android.content.ContentValues
import android.content.Intent
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.util.Log
import java.io.File
import java.io.FileInputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/**
 * «Отправить логи» (вкладка «Игра», 24.10): журналы игры -- последний openxray_*.log, launcher.log и
 * xr_events.log из папки «STALKER <игра>/logs» -- одним zip-архивом в Telegram разработчика (t.me/nxvvision).
 *
 * Прямо в чат отправить нельзя: Telegram принимает файлы только через «Поделиться», чат игрок выбирает сам. Если
 * Telegram установлен, окно «Поделиться» открывается сразу в нём; иначе -- системный выбор приложения.
 */
object LogShare {
    private const val TAG = "LogShare"
    private val TELEGRAMS = listOf("org.telegram.messenger", "org.telegram.messenger.web", "com.radolyn.ayugram",
        "com.exteragram.messenger", "org.thunderdog.challegram", "org.telegram.plus", "uz.unnarsx.cherrygram",
        "org.forkgram.messenger", "nekox.messenger", "tw.nekomimi.nekogram", "org.telegram.messenger.beta")

    fun send(activity: Activity) {
        try {
            val logs = File(StartupAccess.publicRoot(), "logs")
            val all = logs.listFiles()?.filter { it.isFile } ?: emptyList()
            val picked = ArrayList<File>()
            all.filter { it.name.startsWith("openxray") && it.name.endsWith(".log") }.maxByOrNull { it.lastModified() }
                ?.let { picked.add(it) }
            all.firstOrNull { it.name == "launcher.log" }?.let { picked.add(it) }
            all.firstOrNull { it.name == "xr_events.log" }?.let { picked.add(it) }
            if (picked.isEmpty()) {
                Log.w(TAG, "no logs in $logs")
                return
            }
            val stamp = SimpleDateFormat("yyyy-MM-dd_HH-mm", Locale.ROOT).format(Date())
            val dir = File(activity.cacheDir, "logs_share").apply { mkdirs() }
            dir.listFiles()?.forEach { it.delete() }
            val zip = File(dir, "logs_${activity.packageName.substringAfterLast('.')}_$stamp.zip")
            ZipOutputStream(zip.outputStream().buffered(1 shl 16)).use { out ->
                for (f in picked) {
                    out.putNextEntry(ZipEntry(f.name))
                    FileInputStream(f).use { it.copyTo(out, 1 shl 16) }
                    out.closeEntry()
                }
            }
            val uri = Uri.parse("content://${activity.packageName}.logs/${zip.name}")
            val ru = Locale.getDefault().language.let { it == "ru" || it == "uk" || it == "be" }
            val intent = Intent(Intent.ACTION_SEND).apply {
                type = "application/zip"
                putExtra(Intent.EXTRA_STREAM, uri)
                putExtra(Intent.EXTRA_TEXT, (if (ru) "Логи для @nxvvision: " else "Logs for @nxvvision: ") +
                    activity.applicationInfo.loadLabel(activity.packageManager))
                addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
            }
            val telegram = TELEGRAMS.firstOrNull {
                try {
                    activity.packageManager.getPackageInfo(it, 0)
                    true
                } catch (e: Exception) {
                    false
                }
            }
            activity.runOnUiThread {
                try {
                    if (telegram != null)
                        activity.startActivity(Intent(intent).setPackage(telegram))
                    else
                        activity.startActivity(Intent.createChooser(intent, "t.me/nxvvision"))
                } catch (e: Exception) {
                    Log.w(TAG, "share failed: $e")
                    activity.startActivity(Intent.createChooser(intent, "t.me/nxvvision"))
                }
            }
        } catch (e: Exception) {
            Log.w(TAG, "sendLogs failed: $e")
        }
    }
}

/** Отдаёт архив журналов из кэша приложения тому, кому его передали (только чтение, только по выданному праву). */
class LogsProvider : ContentProvider() {
    private fun file(uri: Uri): File? {
        val ctx = context ?: return null
        val name = uri.lastPathSegment ?: return null
        if (name.contains('/') || name.contains("..")) return null
        return File(File(ctx.cacheDir, "logs_share"), name).takeIf { it.isFile }
    }

    override fun onCreate() = true
    override fun getType(uri: Uri) = "application/zip"
    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor? =
        file(uri)?.let { ParcelFileDescriptor.open(it, ParcelFileDescriptor.MODE_READ_ONLY) }

    override fun query(uri: Uri, projection: Array<out String>?, selection: String?, selectionArgs: Array<out String>?,
        sortOrder: String?): Cursor? {
        val f = file(uri) ?: return null
        val c = MatrixCursor(arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE))
        c.addRow(arrayOf<Any>(f.name, f.length()))
        return c
    }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = null
    override fun delete(uri: Uri, selection: String?, selectionArgs: Array<out String>?) = 0
    override fun update(uri: Uri, values: ContentValues?, selection: String?, selectionArgs: Array<out String>?) = 0
}
