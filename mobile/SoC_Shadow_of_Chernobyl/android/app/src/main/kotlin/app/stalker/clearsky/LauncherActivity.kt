package app.stalker.clearsky

import android.app.Activity
import android.app.AlertDialog
import android.content.ActivityNotFoundException
import android.content.Context
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.PorterDuff
import android.graphics.PorterDuffColorFilter
import android.graphics.Rect
import android.graphics.RectF
import android.os.Bundle
import android.view.Gravity
import android.view.View
import android.view.WindowManager
import android.widget.LinearLayout
import android.widget.ScrollView
import java.io.File
import java.nio.charset.Charset
import java.util.Locale

/**
 * Точка входа. Если в APK вшиты данные игры (assets/pack, см. PackInstaller) и они ещё не распакованы,
 * показывает ход распаковки при первом запуске (и после обновления), затем запускает игру.
 * В сборке без данных сразу запускает игру.
 *
 * Вид экрана -- как у загрузки Зова Припяти: шрифт Letterica игры (растровый, assets/loading/font.*) и полоса с
 * чёрточками, которая заполняется голубым (assets/loading/bar_*.png).
 */
class LauncherActivity : Activity() {
    private lateinit var status: FontText
    private lateinit var bar: LoadingBar
    private lateinit var detail: FontText
    @Volatile
    private var worker: Thread? = null

    private fun ru(): Boolean = Locale.getDefault().language.let { it == "ru" || it == "uk" || it == "be" }

    private fun resourceRoot(): File = getExternalFilesDir(null) ?: filesDir

    // Ждём доступа к файлам (StartupAccess): пока его нет, дальше экрана не идём.
    private var waitingAccess = false
    private var leftForAccess = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        LauncherLog.open(this)
        if (!StartupAccess.granted(this)) {
            LauncherLog.write("доступа к файлам нет -- спрашиваем")
            waitingAccess = true
            StartupAccess.ask(this)
            return
        }
        start()
    }

    override fun onPause() {
        super.onPause()
        if (waitingAccess) leftForAccess = true
    }

    override fun onResume() {
        super.onResume()
        if (!waitingAccess || !leftForAccess) return
        leftForAccess = false
        accessAnswered(StartupAccess.granted(this))
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == StartupAccess.REQUEST && waitingAccess) {
            leftForAccess = false
            accessAnswered(StartupAccess.granted(this))
        }
    }

    private fun accessAnswered(ok: Boolean) {
        if (ok) {
            LauncherLog.write("доступ к файлам выдан")
            waitingAccess = false
            StartupAccess.grantedNow(this)
            start()
        } else {
            LauncherLog.write("доступ к файлам не выдан")
            StartupAccess.denied(this)
            StartupAccess.ask(this)
        }
    }

    private fun start() {
        val installer = PackInstaller(this, resourceRoot())
        LauncherLog.write("распаковка нужна: ${installer.needed()}")
        if (!installer.needed()) {
            checkGameFiles()
            return
        }

        buildScreen()
        // Экран бывает и не при первом запуске (после обновления, после переноса данных), поэтому без «только при первом».
        status.text = if (ru()) "Подготовка данных игры\nЭто может занять несколько минут"
        else "Preparing game data\nThis may take a few minutes"

        if (installing) {
            status.text = if (ru()) "Распаковка уже идёт" else "Unpacking is already running"
            return
        }
        installing = true
        LauncherLog.write("распаковка: ${installer.bytesToWrite() shr 20} МБ в ${resourceRoot()}")
        worker = Thread({
            try {
                var lastName = ""
                installer.install { p ->
                    if (p.name != lastName) {
                        lastName = p.name
                        LauncherLog.write("  ${p.name} (${p.doneBytes shr 20} / ${p.totalBytes shr 20} МБ)")
                    }
                    runOnUiThread {
                        bar.progress = if (p.totalBytes > 0) p.doneBytes.toFloat() / p.totalBytes else 1f
                        detail.text = "${p.doneBytes shr 20} / ${p.totalBytes shr 20} MB\n${p.name}"
                    }
                }
                LauncherLog.write("распаковка закончена")
                runOnUiThread { checkGameFiles() }
            } catch (e: PackInstaller.NoSpaceException) {
                LauncherLog.write("нет места: нужно ${e.needBytes shr 20} МБ, свободно ${e.freeBytes shr 20} МБ")
                val need = (e.needBytes + (1L shl 30) - 1) shr 30
                runOnUiThread {
                    status.text = if (ru()) "Не хватает места: нужно ещё около $need ГБ свободной памяти.\nОсвободите место и запустите игру снова."
                    else "Not enough storage: about $need GB of free space is needed.\nFree some space and start the game again."
                    bar.progress = 0f
                }
            } catch (e: Exception) {
                LauncherLog.write("ошибка распаковки: ${android.util.Log.getStackTraceString(e)}")
                runOnUiThread {
                    status.text = (if (ru()) "Не удалось подготовить данные: " else "Could not prepare game data: ") +
                        (e.message ?: e.javaClass.simpleName) +
                        (if (ru()) "\nЗапустите игру снова -- распаковка продолжится." else "\nStart the game again to resume.")
                }
            }
            installing = false
        }, "pack-install").also { it.start() }
    }

    private var screenBuilt = false
    private lateinit var buttons: LinearLayout
    private lateinit var foundButton: android.widget.Button
    @Volatile
    private var foundSource: GameFiles.Source? = null
    private var autoSearched = false

    /** Экран лаунчера: заголовок, полоса, подробности и (скрытые) кнопки «Обзор» / «Выход». */
    private fun buildScreen() {
        if (screenBuilt) return
        screenBuilt = true
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val density = resources.displayMetrics.density
        val pad = (32 * density).toInt()
        val font = BitmapFont(this)
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(Color.BLACK)
            setPadding(pad, pad, pad, pad)
        }
        // Цвета как были: заголовок кремовый, подробности серые. Размеры шрифта игры -- в долях плотности экрана.
        status = FontText(this, font, Color.rgb(240, 217, 182), 1.1f * density)
        bar = LoadingBar(this)
        detail = FontText(this, font, Color.rgb(128, 128, 128), 0.75f * density)
        layout.addView(status, LinearLayout.LayoutParams(-1, -2))
        val barWidth = maxOf((resources.displayMetrics.widthPixels * 0.4f).toInt(), (280 * density).toInt())
        layout.addView(bar, LinearLayout.LayoutParams(barWidth, -2).apply {
            topMargin = (24 * density).toInt()
        })
        layout.addView(detail, LinearLayout.LayoutParams(-1, -2).apply { topMargin = (12 * density).toInt() })
        buttons = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
            visibility = View.GONE
        }
        fun button(label: String, onClick: () -> Unit) = android.widget.Button(this).apply {
            text = label
            isAllCaps = false
            textSize = 18f
            setTextColor(Color.rgb(240, 217, 182))
            background = android.graphics.drawable.GradientDrawable().apply {
                setColor(Color.rgb(40, 38, 34))
                setStroke((2 * density).toInt(), Color.rgb(120, 110, 90))
                cornerRadius = 4 * density
            }
            setPadding((28 * density).toInt(), (10 * density).toInt(), (28 * density).toInt(), (10 * density).toInt())
            setOnClickListener { onClick() }
        }
        val margin = (12 * density).toInt()
        foundButton = button("") { foundSource?.let { src -> copyFrom { src } } }
        foundButton.visibility = View.GONE
        buttons.addView(foundButton, LinearLayout.LayoutParams(-2, -2).apply { setMargins(margin, 0, margin, 0) })
        buttons.addView(button(if (ru()) "Обзор" else "Browse") { browseForGame() },
            LinearLayout.LayoutParams(-2, -2).apply { setMargins(margin, 0, margin, 0) })
        buttons.addView(button(if (ru()) "Выход" else "Exit") { finishAndRemoveTask() },
            LinearLayout.LayoutParams(-2, -2).apply { setMargins(margin, 0, margin, 0) })
        layout.addView(buttons, LinearLayout.LayoutParams(-2, -2).apply { topMargin = (28 * density).toInt() })
        // Низкий экран в альбомной ориентации: подробности и кнопки не помещались, и «Обзор» оказывалась за краем.
        val scroll = ScrollView(this).apply {
            setBackgroundColor(Color.BLACK)
            isFillViewport = true
            addView(layout, android.widget.FrameLayout.LayoutParams(-1, -2))
        }
        setContentView(scroll)
    }

    /**
     * Есть ли лицензионные архивы игры нужной версии. Патч без вшитых архивов раньше запускал движок, и тот падал;
     * теперь игрок видит, какие файлы нужны, и может выбрать папку с игрой («Обзор») или выйти.
     */
    private fun checkGameFiles() {
        val files = GameFiles(this, resourceRoot())
        val state = files.state()
        LauncherLog.write("архивы игры: $state")
        if (state == GameFiles.State.OK) {
            launchGame()
            return
        }
        askForGame(files, state, picked = false)
    }

    private fun askForGame(files: GameFiles, state: GameFiles.State, picked: Boolean) {
        buildScreen()
        val ru = ru()
        val title = files.title(ru)
        status.text = when {
            state == GameFiles.State.OLD_VERSION && ru ->
                "Найдены файлы игры $title версии ниже ${files.version}.\nНужна версия ${files.version} -- обновите игру " +
                    "и выберите папку с новой версией."
            state == GameFiles.State.OLD_VERSION ->
                "The $title files found are older than version ${files.version}.\nVersion ${files.version} is required -- " +
                    "update the game and choose the folder with the new version."
            picked && ru -> "В выбранной папке нет файлов игры $title.\nВыберите папку, где установлена игра версии ${files.version}."
            picked -> "The chosen folder has no $title files.\nChoose the folder where version ${files.version} is installed."
            ru -> "Игре требуются лицензионные файлы игры $title версии ${files.version}.\n" +
                "Нажмите «Обзор» и выберите папку с установленной игрой."
            else -> "The game needs the licensed files of $title, version ${files.version}.\n" +
                "Press «Browse» and choose the folder where the game is installed."
        }
        val missing = if (picked) lastMissing else files.missingInResources()
        detail.text = files.folderHint(ru) + when {
            state == GameFiles.State.OLD_VERSION -> (if (ru) "\nНе хватает: " else "\nMissing: ") + files.patchHint()
            missing.isNotEmpty() && missing.size <= 8 -> (if (ru) "\nНе хватает: " else "\nMissing: ") + missing.joinToString(", ")
            missing.isNotEmpty() -> (if (ru) "\nНе хватает файлов: " else "\nMissing files: ") + missing.size
            else -> ""
        }
        bar.visibility = View.GONE
        buttons.visibility = View.VISIBLE
        if (!picked && !autoSearched) searchInstalled(files)
    }

    // Файлов, которых не хватает в последней осмотренной папке (для сообщения «выбрана не та папка»).
    @Volatile
    private var lastMissing: List<String> = emptyList()

    /**
     * Автопоиск установленной игры в памяти телефона и на карте: у части телефонов системный выбор папки не открывается
     * или игроки не знают, где лежит игра, а доступ ко всем файлам лаунчер уже имеет.
     */
    private fun searchInstalled(files: GameFiles) {
        autoSearched = true
        Thread({
            val found = try {
                files.findInstalled()
            } catch (e: Exception) {
                LauncherLog.write("автопоиск: ошибка $e")
                null
            }
            LauncherLog.write("автопоиск: ${found?.let { "${it.reader.label}: ${it.state}, архивов ${it.files.size}" } ?: "ничего"}")
            if (found == null) return@Thread
            if (found.state != GameFiles.State.OK) {
                lastMissing = found.missing
                return@Thread
            }
            foundSource = found
            runOnUiThread {
                foundButton.text = if (ru()) "Копировать из найденной" else "Copy found game"
                foundButton.visibility = View.VISIBLE
                detail.text = (if (ru()) "Найдена игра: " else "Game found: ") + found.label + "\n" + detail.text
            }
        }, "game-files-search").start()
    }

    private fun browseForGame() {
        LauncherLog.write("нажата «Обзор»")
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PREFIX_URI_PERMISSION)
        }
        // На части телефонов (урезанные прошивки, ТВ-приставки) системного выбора папки нет: раньше нажатие молча
        // ничего не делало. Тогда -- свой выбор папки по обычным файлам. Заранее resolveActivity не спрашиваем: с Android 11
        // он возвращает null и там, где выбор есть (приложение не видит чужие окна без <queries>).
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(intent, REQUEST_TREE)
        } catch (e: ActivityNotFoundException) {
            LauncherLog.write("выбор папки не открылся: $e -- свой")
            browseInApp(android.os.Environment.getExternalStorageDirectory())
        } catch (e: Exception) {
            LauncherLog.write("выбор папки: $e")
            browseInApp(android.os.Environment.getExternalStorageDirectory())
        }
    }

    /** Свой выбор папки (запасной): список подпапок с переходом вглубь и «Выбрать эту папку». */
    private fun browseInApp(dir: File) {
        val folders = GameFiles.listSafe(dir.absolutePath).filter { it.dir && !it.name.startsWith(".") }
            .sortedBy { it.name.lowercase(Locale.ROOT) }.map { File(it.key) }
        val parent = dir.parentFile?.takeIf { it.canRead() }
        val names = ArrayList<String>()
        val targets = ArrayList<File?>()
        if (parent != null) { names.add(".."); targets.add(parent) }
        for (f in folders) { names.add(f.name); targets.add(f) }
        val ruText = ru()
        AlertDialog.Builder(this)
            .setTitle(dir.absolutePath)
            .setItems(names.toTypedArray()) { _, which -> browseInApp(targets[which]!!) }
            .setPositiveButton(if (ruText) "Выбрать эту папку" else "Choose this folder") { _, _ ->
                LauncherLog.write("выбрана папка: ${dir.absolutePath}")
                copyFrom { files -> files.scanFolder(dir) }
            }
            .setNegativeButton(if (ruText) "Отмена" else "Cancel", null)
            .show()
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode != REQUEST_TREE) return
        val tree = data?.data
        if (resultCode != RESULT_OK || tree == null) {
            // Раньше при отмене и при пустом ответе экран не менялся -- казалось, что кнопка ничего не делает.
            LauncherLog.write("папка не выбрана (код $resultCode)")
            detail.text = (if (ru()) "Папка не выбрана. Нажмите «Обзор» и выберите папку с игрой.\n"
            else "No folder was chosen. Press «Browse» and choose the game folder.\n") + detail.text
            return
        }
        LauncherLog.write("выбрана папка: $tree")
        copyFrom { files -> files.scanTree(this, tree) }
    }

    private fun copyFrom(find: (GameFiles) -> GameFiles.Source) {
        val files = GameFiles(this, resourceRoot())
        buttons.visibility = View.GONE
        bar.visibility = View.VISIBLE
        bar.progress = 0f
        status.text = if (ru()) "Поиск файлов игры..." else "Looking for the game files..."
        detail.text = ""
        installing = true
        worker = Thread({
            try {
                val source = find(files)
                LauncherLog.write("в папке: ${source.state}, архивов ${source.files.size}, ${source.totalBytes shr 20} МБ")
                if (source.state != GameFiles.State.OK) {
                    lastMissing = source.missing
                    LauncherLog.write("не хватает: ${source.missing.joinToString(", ")}")
                    installing = false
                    runOnUiThread { askForGame(files, source.state, picked = true) }
                    return@Thread
                }
                runOnUiThread {
                    status.text = if (ru()) "Копирование файлов игры\nЭто может занять несколько минут"
                    else "Copying the game files\nThis may take a few minutes"
                }
                var lastName = ""
                files.copy(source) { p ->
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
                LauncherLog.write("копирование закончено")
                runOnUiThread { checkGameFiles() }
            } catch (e: GameFiles.NoSpaceException) {
                installing = false
                LauncherLog.write("нет места: нужно ${e.needBytes shr 20} МБ, свободно ${e.freeBytes shr 20} МБ")
                val need = (e.needBytes + (1L shl 30) - 1) shr 30
                runOnUiThread {
                    askForGame(files, GameFiles.State.MISSING, picked = false)
                    status.text = if (ru()) "Не хватает места: нужно около $need ГБ свободной памяти.\nОсвободите место и нажмите «Обзор» снова."
                    else "Not enough storage: about $need GB of free space is needed.\nFree some space and press «Browse» again."
                }
            } catch (e: Exception) {
                installing = false
                LauncherLog.write("ошибка копирования: ${android.util.Log.getStackTraceString(e)}")
                runOnUiThread {
                    askForGame(files, GameFiles.State.MISSING, picked = false)
                    status.text = (if (ru()) "Не удалось скопировать файлы: " else "Could not copy the files: ") +
                        (e.message ?: e.javaClass.simpleName)
                }
            }
        }, "game-files-copy").also { it.start() }
    }

    // Пока идёт распаковка, «Назад» не закрывает окно (второй запуск писал бы в те же файлы).
    @Deprecated("Deprecated in Java")
    override fun onBackPressed() {
        if (!installing) super.onBackPressed()
    }

    companion object {
        @Volatile
        private var installing = false
        private const val REQUEST_TREE = 4107
    }

    private fun launchGame() {
        LauncherLog.write("запуск игры")
        startActivity(Intent(this, MainActivity::class.java))
        finish()
    }
}

/** Растровый шрифт игры: атлас белых букв с прозрачностью (assets/loading/font.png) и координаты букв (font.ini, cp1251). */
private class BitmapFont(context: Context) {
    val atlas: Bitmap
    val height: Int
    private val glyphs = arrayOfNulls<IntArray>(256)
    private val cp1251: Charset = Charset.forName("windows-1251")
    private var correction = -1f

    init {
        atlas = context.assets.open("loading/font.png").use { BitmapFactory.decodeStream(it) }
        var h = 24
        context.assets.open("loading/font.ini").bufferedReader(Charsets.ISO_8859_1).forEachLine { line ->
            val eq = line.indexOf('=')
            if (eq < 0) return@forEachLine
            val key = line.substring(0, eq).trim()
            val value = line.substring(eq + 1).trim()
            when {
                key == "value" -> correction = value.toFloatOrNull() ?: correction
                key == "height" -> h = value.toIntOrNull() ?: h
                key.length == 3 && key.all { it.isDigit() } -> {
                    val p = value.split(',').mapNotNull { it.trim().toIntOrNull() }
                    if (p.size >= 4) glyphs[key.toInt()] = intArrayOf(p[0], p[1], p[2], p[3])
                }
            }
        }
        height = h
    }

    private fun code(ch: Char): Int = String(charArrayOf(ch)).toByteArray(cp1251)[0].toInt() and 0xFF

    /** Ширина кисти буквы с поправкой; 0 -- буквы в шрифте нет. */
    fun advance(ch: Char): Float {
        val g = glyphs[code(ch)] ?: return 0f
        return if (g[2] > g[0]) g[2] - g[0] + correction else 0f
    }

    fun width(text: String, scale: Float): Float = text.sumOf { advance(it).toDouble() }.toFloat() * scale

    fun draw(canvas: Canvas, text: String, x0: Float, y: Float, scale: Float, paint: Paint) {
        var x = x0
        val src = Rect()
        val dst = RectF()
        for (ch in text) {
            val g = glyphs[code(ch)] ?: continue
            if (g[2] <= g[0]) continue
            src.set(g[0], g[1], g[2], g[3])
            dst.set(x, y, x + (g[2] - g[0]) * scale, y + (g[3] - g[1]) * scale)
            canvas.drawBitmap(atlas, src, dst, paint)
            x += (g[2] - g[0] + correction) * scale
        }
    }
}

/** Текст шрифтом игры: по центру, с переносом по словам; не вошедшее в строку начало длинного слова срезается. */
private class FontText(context: Context, private val font: BitmapFont, color: Int, private val scale: Float) :
    View(context) {
    private val paint = Paint(Paint.FILTER_BITMAP_FLAG).apply {
        colorFilter = PorterDuffColorFilter(color, PorterDuff.Mode.SRC_IN)
    }
    private var lines: List<String> = emptyList()
    private var wrappedFor = -1

    var text: String = ""
        set(value) {
            field = value
            wrappedFor = -1
            requestLayout()
            invalidate()
        }

    private fun lineHeight(): Float = font.height * scale * 1.15f

    private fun wrap(width: Float): List<String> {
        val out = ArrayList<String>()
        for (paragraph in text.split('\n')) {
            var line = ""
            for (word in paragraph.split(' ')) {
                val candidate = if (line.isEmpty()) word else "$line $word"
                if (line.isNotEmpty() && font.width(candidate, scale) > width) {
                    out.add(line)
                    line = word
                } else {
                    line = candidate
                }
            }
            while (line.length > 1 && font.width(line, scale) > width) line = line.substring(1) // путь файла: оставляем конец
            out.add(line)
        }
        return out
    }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val width = MeasureSpec.getSize(widthMeasureSpec)
        lines = wrap(width.toFloat())
        wrappedFor = width
        setMeasuredDimension(width, (lines.size * lineHeight()).toInt() + 1)
    }

    override fun onDraw(canvas: Canvas) {
        if (wrappedFor != width) {
            lines = wrap(width.toFloat())
            wrappedFor = width
        }
        var y = 0f
        for (line in lines) {
            font.draw(canvas, line, (width - font.width(line, scale)) / 2f, y, scale, paint)
            y += lineHeight()
        }
    }
}

/** Полоса загрузки Зова Припяти: тёмная, с чёрточками; пройденная часть -- голубые чёрточки. */
private class LoadingBar(context: Context) : View(context) {
    private val track: Bitmap = context.assets.open("loading/bar_track.png").use { BitmapFactory.decodeStream(it) }
    private val fill: Bitmap = context.assets.open("loading/bar_fill.png").use { BitmapFactory.decodeStream(it) }
    private val paint = Paint() // без сглаживания: чёрточки остаются чёткими

    var progress: Float = 0f
        set(value) {
            field = value.coerceIn(0f, 1f)
            invalidate()
        }

    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
        val width = MeasureSpec.getSize(widthMeasureSpec)
        setMeasuredDimension(width, maxOf(width * track.height / track.width, 6))
    }

    override fun onDraw(canvas: Canvas) {
        canvas.drawBitmap(track, null, Rect(0, 0, width, height), paint)
        val done = (fill.width * progress).toInt()
        if (done > 0) {
            canvas.drawBitmap(fill, Rect(0, 0, done, fill.height), Rect(0, 0, (width * progress).toInt(), height), paint)
        }
    }
}
