package app.stalker.callofpripyat

import android.content.Context
import java.io.File
import java.io.IOException

/** Preserve user descriptors; install only when absent. */
internal object StartupFilesystem {
    fun prepare(context: Context, root: File): String? = try {
        if (!root.isDirectory && !root.mkdirs()) throw IOException("Cannot create $root")
        val descriptor = File(root, "fsgame.ltx")
        if (!descriptor.exists()) {
            val temporary = File.createTempFile("fsgame-", ".tmp", root)
            try {
                context.assets.open("startup/fsgame.ltx").use { input ->
                    temporary.outputStream().use { output -> input.copyTo(output) }
                }
                if (!descriptor.exists() && !temporary.renameTo(descriptor))
                    throw IOException("Cannot install $descriptor")
            } finally { temporary.delete() }
        }
        if (!descriptor.isFile || !descriptor.canRead() || descriptor.length() !in 1L..1048576L)
            throw IOException("Invalid or unreadable descriptor: $descriptor")
        val aliases = mutableSetOf<String>()
        descriptor.bufferedReader(Charsets.ISO_8859_1).useLines { lines ->
            lines.forEach { raw ->
                val line = raw.trim()
                if (line.startsWith("$") && line.contains('=')) {
                    val alias = line.substringBefore('=').trim().lowercase(java.util.Locale.ROOT)
                    if (!aliases.add(alias)) throw IOException("Duplicate alias: $alias")
                }
            }
        }
        val required = listOf("\$app_data_root\$", "\$game_data\$", "\$game_config\$", "\$game_sounds\$", "\$arch_dir_resources\$", "\$arch_dir_levels\$", "\$arch_dir_patches\$")
        val missing = required.filterNot { it in aliases }
        if (missing.isNotEmpty()) throw IOException("Missing aliases: " + missing.joinToString())
        val files = GameFiles(context, root)
        val unreadable = files.missingInResources()
        if (unreadable.isNotEmpty()) throw IOException("Missing archives: " + unreadable.joinToString())
        null
    } catch (e: Exception) {
        e.message ?: e.javaClass.simpleName
    }
}
