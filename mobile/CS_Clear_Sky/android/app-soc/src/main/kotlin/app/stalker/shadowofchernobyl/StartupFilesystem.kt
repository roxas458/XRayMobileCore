package app.stalker.shadowofchernobyl

import android.content.Context
import android.content.res.AssetManager
import java.io.File
import java.io.IOException

/** Prepare the engine's startup files without replacing user-owned data. */
internal object StartupFilesystem {
    private const val SHADER_ASSET_ROOT = "startup/shaders"
    // Bump this when the renderer sources or Android shader overlay changes.
    private const val SHADER_ASSET_VERSION = "1.0006.android.1"
    private val requiredShaders = listOf(
        "gl/accum_base.ps",
        "gl_r1/accum_base.ps",
    )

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

        installRendererShaders(context, root)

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

    /**
     * Install only renderer-owned files. Do not clean gamedata/: it may contain
     * user mods and data copied independently from the APK.
     */
    private fun installRendererShaders(context: Context, root: File) {
        val shaderRoot = File(root, "gamedata/shaders")
        val marker = File(root, ".renderer_shaders_version")
        val installedVersion = if (marker.isFile) runCatching { marker.readText().trim() }.getOrNull() else null
        val complete = requiredShaders.all { relative ->
            File(shaderRoot, relative).let { it.isFile && it.length() > 0L }
        }
        if (installedVersion == SHADER_ASSET_VERSION && complete)
            return

        val copied = copyAssetTree(context, SHADER_ASSET_ROOT, shaderRoot)
        if (copied == 0)
            throw IOException("No renderer shader assets found in APK: $SHADER_ASSET_ROOT")

        val missing = requiredShaders.filterNot { relative ->
            File(shaderRoot, relative).let { it.isFile && it.length() > 0L }
        }
        if (missing.isNotEmpty())
            throw IOException("Renderer shader assets are incomplete: " + missing.joinToString())

        val temporary = File.createTempFile("shader-version-", ".tmp", root)
        try {
            temporary.writeText(SHADER_ASSET_VERSION, Charsets.UTF_8)
            if (marker.exists() && !marker.delete())
                throw IOException("Cannot replace renderer shader version marker")
            if (!temporary.renameTo(marker))
                throw IOException("Cannot install renderer shader version marker")
        } finally {
            temporary.delete()
        }
    }

    /** Recursively copy APK assets using a temporary file and atomic rename. */
    private fun copyAssetTree(context: Context, assetPath: String, target: File): Int {
        val children = context.assets.list(assetPath) ?: emptyArray()
        if (children.isNotEmpty()) {
            var copied = 0
            for (child in children)
                copied += copyAssetTree(context, "$assetPath/$child", File(target, child))
            return copied
        }

        val parent = target.parentFile ?: throw IOException("Invalid shader destination: $target")
        if (!parent.isDirectory && !parent.mkdirs())
            throw IOException("Cannot create shader directory: $parent")

        val temporary = File.createTempFile("shader-", ".part", parent)
        try {
            context.assets.open(assetPath, AssetManager.ACCESS_STREAMING).use { input ->
                temporary.outputStream().buffered().use { output -> input.copyTo(output) }
            }
            if (target.exists() && !target.delete())
                throw IOException("Cannot replace renderer shader: $target")
            if (!temporary.renameTo(target))
                throw IOException("Cannot install renderer shader: $target")
        } finally {
            temporary.delete()
        }
        return 1
    }
}
