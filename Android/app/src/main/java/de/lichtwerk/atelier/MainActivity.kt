package de.lichtwerk.atelier

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.text.TextUtils
import android.view.Gravity
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.WindowInsets
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.PopupMenu
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.EditText
import android.widget.TextView
import org.json.JSONArray
import org.json.JSONObject
import kotlin.math.abs
import kotlin.math.roundToInt
import android.view.View as V

private const val BG = 0xFF101114.toInt()
private const val PANEL = 0xFF1B1C20.toInt()
private const val BORDER = 0xFF2A2B31.toInt()
private const val INK = 0xFFF6F5F1.toInt()
private const val SUB = 0xFFB7B7BD.toInt()
private const val KEY = 0xFFF2B27B.toInt()

class MainActivity : Activity(), Listener {
    private lateinit var cat: Catalog
    private lateinit var engine: Engine
    private var edit = Edit()
    private var uri: Uri? = null
    private var video = true
    private var durationUs = 0L; private var fps = 30f; private var posUs = 0L
    private var playing = false; private var muted = false
    private var compare = 0; private var split = .5f; private var grey = false; private var oneToOne = false
    private var zoom = 1f
    private var panX = .5f; private var panY = .5f; private var peek = false
    private var tab = -1
    private var frameAspect = 1f
    private var focus = false
    private var loaded = false
    private var wide = false
    private var beforeFocus = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER
    private var twoRows = false
    private var tileW = 0
    private var columns = 3
    private var toolSpace = 260
    private var touchingStrip = false
    private val snapStrip = Runnable {
        if (!touchingStrip && tileW>0) {
            val x=(lookStrip.scrollX.toFloat()/tileW).roundToInt()*tileW
            if (abs(x-lookStrip.scrollX)>1) lookStrip.smoothScrollTo(x,0)
        }
    }
    private var tileH = 74
    private var padHeight = 96
    private var sliderHeight = 46
    private var showPad = true
    private var customPad: Boolean? = null
    private var lastLayout = ""
    private lateinit var root: LinearLayout
    private lateinit var resetButton: TextView
    private lateinit var padButton: TextView
    private lateinit var exportButton: TextView
    private lateinit var panelHead: LinearLayout
    private lateinit var fileMenu: LinearLayout
    private val undo = ArrayDeque<Edit>()
    private val redo = ArrayDeque<Edit>()
    private lateinit var undoButton: TextView
    private lateinit var redoButton: TextView
    private lateinit var toolbar: LinearLayout
    private lateinit var closeFocus: TextView
    private lateinit var profile: TextView
    private lateinit var panel: LinearLayout
    private lateinit var lookStrip: HorizontalScrollView
    private lateinit var looks: LinearLayout
    private lateinit var scroller: ScrollView
    private lateinit var tools: LinearLayout
    private lateinit var stage: LinearLayout
    private lateinit var editor: LinearLayout
    private var dragging = false
    private var exportStart = 0L
    private var seekWasPlaying = false
    private var showRemaining = false
    private fun frameStamp(us: Long) = stamp(us) + ".%02d".format(us/10000%100)
    private val hideMessage = Runnable { status(null) }
    private var thumbs: List<Bitmap> = emptyList()

    private lateinit var title: TextView
    private lateinit var status: TextView
    private var info = ""
    private lateinit var playButton: TextView
    private lateinit var muteButton: TextView
    private lateinit var timeline: EditTrack
    private lateinit var filmstrip: Filmstrip
    private lateinit var time: TextView
    private lateinit var transport: LinearLayout
    private lateinit var compareRow: LinearLayout
    private lateinit var lookRow: LinearLayout
    private lateinit var tabRow: LinearLayout
    private lateinit var sliders: LinearLayout
    private lateinit var strength: LinearLayout
    private lateinit var lookName: TextView
    private lateinit var categories: LinearLayout
    private var group = ""
    private var visibleLooks = emptyList<Int>()
    private lateinit var browse: LinearLayout
    private lateinit var backLooks: TextView
    private lateinit var nextLooks: TextView
    private var collapsed = false
    private var preview = Egl.Range.SDR
    private lateinit var overlay: FrameLayout
    private lateinit var overlayBar: ProgressBar
    private lateinit var overlayText: TextView
    private lateinit var empty: TextView

    private val prefs by lazy { getSharedPreferences("atelier", MODE_PRIVATE) }
    private fun dp(x: Float) = (x * resources.displayMetrics.density).roundToInt()
    private fun dp(x: Int) = dp(x.toFloat())

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        cat = Catalog(this)
        edit.choose(0, cat)
        @Suppress("DEPRECATION")
        val hdrTypes = if (android.os.Build.VERSION.SDK_INT >= 34) display?.mode?.supportedHdrTypes
            else display?.hdrCapabilities?.supportedHdrTypes
        engine = Engine(this, cat, this, hdrTypes ?: intArrayOf())
        setContentView(layout())
        sizeEditor()
        val last = prefs.getString("last", null)
        when {
            intent?.action == Intent.ACTION_VIEW && intent.data != null -> open(intent.data!!)
            intent?.action == Intent.ACTION_SEND -> (intent.getParcelableExtra(Intent.EXTRA_STREAM, Uri::class.java))?.let { open(it) }
            last != null -> try { open(Uri.parse(last)) } catch (_: Exception) {}
        }
    }
    override fun onPause() { super.onPause(); engine.pause(); save() }
    override fun onDestroy() { filmstrip.close(); engine.release(); super.onDestroy() }

    // ---------- layout
    private fun text(s: String, size: Float, color: Int = INK, bold: Boolean = false) = TextView(this).apply {
        text = s; textSize = size; setTextColor(color); if (bold) typeface = Typeface.DEFAULT_BOLD
        isSingleLine = true; setHorizontallyScrolling(false); ellipsize = TextUtils.TruncateAt.END
    }
    private fun round(color: Int, radius: Float, stroke: Int = 0) = GradientDrawable().apply {
        setColor(color); cornerRadius = dp(radius).toFloat(); if (stroke != 0) setStroke(dp(1), stroke)
    }
    private fun button(s: String, filled: Boolean = false, on: () -> Unit) = text(s, 14f, if (filled) BG else INK, filled).apply {
        gravity = Gravity.CENTER; setPadding(dp(14), 0, dp(14), 0)
        background = round(if (filled) KEY else PANEL, 9f)
        setOnClickListener { on() }
    }
    private fun row(vararg views: V) = LinearLayout(this).apply {
        orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
        views.forEach { addView(it) }
    }
    private fun lp(w: Int, h: Int, weight: Float = 0f, l: Int = 0, t: Int = 0, r: Int = 0, b: Int = 0) =
        LinearLayout.LayoutParams(w, h, weight).apply { setMargins(dp(l), dp(t), dp(r), dp(b)) }

    private fun symbol(id: String, description: String, iconSize: Int = 20, click: () -> Unit) =
        text("", 12f).apply {
            gravity = Gravity.CENTER
            contentDescription = description; tooltipText = description
            setIcon(id, iconSize)
            setOnClickListener { click() }
        }
    private fun TextView.setIcon(id: String, iconSize: Int = 20) {
        background = android.graphics.drawable.RippleDrawable(
            android.content.res.ColorStateList.valueOf(0x33FFFFFF), null, round(INK, 12f))
        val icon = AtelierIcon(id, INK, dp(iconSize))
        // A single centred glyph leaves a full touch target around the icon.
        setCompoundDrawablesWithIntrinsicBounds(icon, null, null, null)
        fun pad() { setPadding(((width - dp(iconSize))/2).coerceAtLeast(0),0,0,0) }
        if (width > 0) pad()
        if (tag == null) {
            tag = true
            addOnLayoutChangeListener { _, left, _, right, _, oldLeft, _, oldRight, _ ->
                if (right-left != oldRight-oldLeft) pad()
            }
        }
    }
    private fun column() = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }

    private fun layout(): V {
        root = column().apply { setBackgroundColor(BG) }
        root.setOnApplyWindowInsetsListener { v, insets ->
            val mask = if (focus) 0 else if (isWideScreen()) WindowInsets.Type.displayCutout()
                else WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout()
            val bars = insets.getInsets(mask)
            v.setPadding(bars.left,bars.top,bars.right,bars.bottom)
            insets
        }
        editor = column()
        stage = column()
        root.addView(editor, lp(-1, -1))
        editor.addView(stage, lp(-1, 0, 1f))
        title = text("Lichtwerk Atelier",14f,INK,true)
        profile = text("Zuletzt geöffnet  ▾",11f,SUB)
        fileMenu = column().apply {
            gravity = Gravity.CENTER_VERTICAL
            addView(title); addView(profile)
            setOnClickListener { mediaMenu(it) }
        }
        exportButton = button("Export",true) { exportNow() }.apply {
            textSize = 13f; setPadding(dp(11),0,dp(11),0)
            compoundDrawablePadding = dp(6)
            setCompoundDrawablesWithIntrinsicBounds(AtelierIcon("export",BG,dp(16)),null,null,null)
        }
        toolbar = row(
            symbol("folder","Foto oder Video öffnen",23) { pick() }.also { it.layoutParams=lp(dp(47),-1) },
            fileMenu.also { it.layoutParams = lp(0,-1,1f,2,0,4) },
            exportButton.also { it.layoutParams=lp(-2,dp(35),0f,0,0,10) })
        stage.addView(toolbar, lp(-1,dp(49)))
        // preview
        val preview = FrameLayout(this)
        val surfaceView = SurfaceView(this)
        surfaceView.holder.addCallback(object : SurfaceHolder.Callback {
            override fun surfaceCreated(h: SurfaceHolder) {}
            override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, hh: Int) = engine.surface(h.surface, w, hh).let { }
            override fun surfaceDestroyed(h: SurfaceHolder) = engine.surface(null, 0, 0).let { }
        })
        preview.addView(surfaceView, FrameLayout.LayoutParams(-1, -1))
        empty = text("Lichtwerk Atelier\n\nVideo oder Foto öffnen", 18f, INK).apply {
            gravity = Gravity.CENTER; isSingleLine = false; setOnClickListener { pick() }
        }
        preview.addView(empty, FrameLayout.LayoutParams(-1, -1))
        status = text("", 13f, INK).apply {
            isSingleLine = false; maxLines = 8
            gravity = Gravity.CENTER; background = round(0xEE131417.toInt(), 8f); setPadding(dp(12), dp(6), dp(12), dp(6)); visibility = V.GONE
        }
        preview.addView(status, FrameLayout.LayoutParams(-2, -2, Gravity.TOP or Gravity.CENTER_HORIZONTAL).apply { topMargin = dp(10) })
        closeFocus = symbol("close","Vollbild verlassen",24) { toggleFocus() }.apply {
            background = round(0xC3131417.toInt(),22f); visibility = V.GONE
        }
        preview.addView(closeFocus, FrameLayout.LayoutParams(dp(42), dp(42), Gravity.TOP or Gravity.END).apply {
            topMargin = dp(8); marginEnd = dp(12)
        })
        installGestures(surfaceView)
        stage.addView(preview, lp(-1, 0, 1f))

        compareRow = row()

        // transport (videos) / photo info
        playButton = symbol("play","Abspielen",21) { if (playing) engine.pause() else engine.play() }
        timeline = EditTrack(this,true).apply {
            contentDescription = "Videoposition"
            begin = { dragging = true; seekWasPlaying = playing; engine.pause() }
            change = {
                posUs = timeAt(durationUs,it,max)
                engine.seek(posUs)
                time.text = frameStamp(posUs)
            }
            finish = {
                dragging = false
                if (seekWasPlaying) engine.play() else engine.thumbs()
                time.tag=null; time.text = stamp(posUs)
            }
        }
        filmstrip = Filmstrip(timeline)
        time = text("0:00",11f,INK).apply {
            typeface = Typeface.MONOSPACE; gravity = Gravity.CENTER
            setOnClickListener { if (!dragging) {
                showRemaining = !showRemaining
                position(posUs,playing)
            } }
        }
        muteButton = symbol("sound","Ton ausschalten") {
            muted = !muted; engine.mute(muted)
            muteButton.setIcon(if (muted) "mute" else "sound")
            muteButton.contentDescription = if (muted) "Ton einschalten" else "Ton ausschalten"
            muteButton.tooltipText = muteButton.contentDescription
        }
        transport = row(
            playButton.also { it.layoutParams=lp(dp(42),-1) },
            timeline.also { it.layoutParams=lp(0,-1,1f) },
            time.also { it.layoutParams=lp(dp(64),-1) },
            muteButton.also { it.layoutParams=lp(dp(42),-1) })
        stage.addView(transport, lp(-1,dp(48),0f,4,0,4))
        stage.addView(compareRow,lp(-1,dp(40),0f,8,0,8,5))

        // panel
        panel = column().apply { setBackgroundColor(PANEL) }
        lookName = text("",17f,INK,true).apply {
            gravity=Gravity.CENTER_VERTICAL
            setOnClickListener { anchor ->
                if (tab>=0) { tab=-1; refreshTabs() }
                else PopupMenu(this@MainActivity,anchor).apply {
                    cat.looks.forEachIndexed { i,l -> menu.add(0,i,i,l.name).apply { isCheckable=true; isChecked=i==edit.look } }
                    setOnMenuItemClickListener { choice ->
                        if (choice.itemId !in visibleLooks) { group=""; refreshLooks() }
                        cards[choice.itemId]?.performClick()
                        revealLook()
                        true
                    }
                    show()
                }
            }
        }
        categories=row()
        backLooks=symbol("back","Vorherige Looks",16) { pageLooks(-1) }
        nextLooks=symbol("next","Weitere Looks",16) { pageLooks(1) }
        browse=row(backLooks.also { it.layoutParams=lp(dp(35),-1) },
            categories.also { it.layoutParams=lp(0,-1,1f,6,0,6) },
            nextLooks.also { it.layoutParams=lp(dp(35),-1) })
        undoButton = symbol("undo","Rückgängig") { stepHistory(undo,redo) }
        redoButton = symbol("redo","Wiederholen") { stepHistory(redo,undo) }
        resetButton = symbol("reset","Look zurücksetzen",18) { remember(); resetLook() }
        padButton = text("Feld",12f,KEY,true).apply {
            gravity = Gravity.CENTER
            setOnClickListener { showPad=!showPad; customPad=showPad; refreshTabs() }
        }
        panelHead = row(lookName.also { it.layoutParams = lp(0,-1,1f,12) },
            padButton.also { it.layoutParams = lp(dp(58),-1) },
            undoButton.also { it.layoutParams = lp(dp(38),-1) },
            redoButton.also { it.layoutParams = lp(dp(38),-1) },
            resetButton.also { it.layoutParams = lp(dp(38),-1,0f,0,0,4) })
        panel.addView(panelHead, lp(-1,dp(42)))
        updateHistory()
        lookRow = row()
        lookStrip = HorizontalScrollView(this).apply {
            addView(lookRow)
            overScrollMode = V.OVER_SCROLL_IF_CONTENT_SCROLLS
            clipToPadding = true
            setPadding(dp(9),0,dp(9),0)
            isHorizontalScrollBarEnabled=false
            setOnTouchListener { _, e ->
                when(e.actionMasked) {
                    MotionEvent.ACTION_DOWN -> { touchingStrip=true; removeCallbacks(snapStrip) }
                    MotionEvent.ACTION_UP,MotionEvent.ACTION_CANCEL -> { touchingStrip=false; postDelayed(snapStrip,115) }
                }
                false
            }
            setOnScrollChangeListener { _,_,_,_,_ ->
                removeCallbacks(snapStrip)
                if(!touchingStrip) postDelayed(snapStrip,115)
                updateBrowse()
            }
        }
        looks = column()
        looks.addView(browse,lp(-1,dp(32),0f,0,0,0,2))
        looks.addView(lookStrip,lp(-1,0,1f))
        strength = column()
        looks.addView(strength,lp(-1,-2,0f,13,2,13,4))
        panel.addView(looks,lp(-1,0,1f))
        tools = column().apply { setPadding(dp(13),0,dp(13),0) }
        sliders = column()
        tools.addView(sliders)
        scroller = ScrollView(this).apply { addView(tools); isVerticalScrollBarEnabled = false }
        panel.addView(scroller,lp(-1,0,1f))
        tabRow = row().apply { setBackgroundColor(0xFF141519.toInt()) }
        panel.addView(tabRow,lp(-1,dp(54)))
        editor.addView(panel,lp(-1,dp(320)))
        editor.addOnLayoutChangeListener { _, l,t,r,b,ol,ot,oright,ob ->
            if(r-l!=oright-ol || b-t!=ob-ot) editor.post { sizeEditor() }
        }
        // export overlay
        val frame = FrameLayout(this)
        frame.addView(root)
        overlay = FrameLayout(this).apply { setBackgroundColor(0xA0000000.toInt()); visibility = V.GONE; isClickable = true }
        val card = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; background = round(PANEL, 18f); setPadding(dp(20), dp(18), dp(20), dp(18)) }
        overlayText = text("", 14f, INK).apply { isSingleLine = false }
        overlayBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal).apply {
            max = 1000; progressTintList = android.content.res.ColorStateList.valueOf(KEY)
        }
        card.addView(text("Export", 18f, INK, true))
        card.addView(overlayText, lp(-1, -2, 0f, 0, 8, 0, 8))
        card.addView(overlayBar, lp(-1, dp(10)))
        card.addView(button("Abbrechen") { engine.cancel.set(true); overlayText.text = "Wird abgebrochen …" }, lp(-1, dp(40), 0f, 0, 14, 0, 0))
        overlay.addView(card, FrameLayout.LayoutParams(dp(300), -2, Gravity.CENTER))
        frame.addView(overlay, FrameLayout.LayoutParams(-1, -1))
        return frame
    }

    private val leaveFullScreen = android.window.OnBackInvokedCallback { if (focus) toggleFocus() }
    private fun toggleFocus() {
        focus = !focus
        if (focus) {
            beforeFocus = requestedOrientation
            onBackInvokedDispatcher.registerOnBackInvokedCallback(android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, leaveFullScreen)
            if (frameAspect>1.25f) requestedOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        } else {
            onBackInvokedDispatcher.unregisterOnBackInvokedCallback(leaveFullScreen)
            requestedOrientation = beforeFocus
        }
        applyBars()
        sizeEditor()
    }
    private fun isWideScreen() = resources.configuration.orientation == android.content.res.Configuration.ORIENTATION_LANDSCAPE
    private fun applyBars() {
        window.insetsController?.apply {
            systemBarsBehavior = android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            if (focus || isWideScreen()) hide(WindowInsets.Type.systemBars())
            else show(WindowInsets.Type.systemBars())
        }
        root.requestApplyInsets()
    }
    override fun onConfigurationChanged(config: android.content.res.Configuration) {
        super.onConfigurationChanged(config)
        lastLayout = ""
        applyBars()
        editor.post { sizeEditor() }
    }
    override fun onResume() { super.onResume(); applyBars() }
    private fun sizeEditor() {
        val width = editor.width; val height = editor.height
        wide = width > height && width >= dp(520)
        if (wide) collapsed = false
        val state = listOf(width,height,frameAspect,focus,loaded,video,collapsed).joinToString()
        if (lastLayout == state) return
        lastLayout = state
        val showTools = loaded && !focus
        editor.orientation = if (wide) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
        stage.layoutParams = if (wide) lp(0,-1,1f) else lp(-1,0,1f)
        toolbar.visibility = if (focus) V.GONE else V.VISIBLE
        closeFocus.visibility = if (focus) V.VISIBLE else V.GONE
        panel.visibility = if (showTools) V.VISIBLE else V.GONE
        transport.visibility = if (video && loaded) V.VISIBLE else V.GONE
        compareRow.visibility = if (showTools) V.VISIBLE else V.GONE
        exportButton.visibility = if (loaded) V.VISIBLE else V.GONE
        if (!showTools || width == 0 || height == 0) return

        // Derive the space from the actual image ratio, including when Android changes the insets.
        val head = if (wide) 44 else 49
        val foot = if (video) 48 else 0
        val rail = if (wide) 51 else 56
        toolbar.layoutParams = lp(-1,dp(head))
        val desired = (width/frameAspect).roundToInt()
        val free = height - dp(head+foot+45)
        val panelHeight = if (wide) height else (free-desired).coerceIn(
            minOf(dp(276),(height*.42f).toInt()),minOf(dp(360),(height*.53f).toInt()))
        val panelWidth = if (!wide) width else {
            val available = height-dp(head+foot+45)
            val flexible = width-(available*frameAspect).roundToInt()
            flexible.coerceIn(minOf(dp(248),(width*.39f).toInt()),minOf(dp(325),(width*.42f).toInt()))
        }
        panel.layoutParams = lp(panelWidth,if (collapsed && !wide) dp(rail) else panelHeight)
        panelHead.visibility = if (collapsed) V.GONE else V.VISIBLE
        tabRow.layoutParams = lp(-1,dp(rail))
        val innerH = (panelHeight/resources.displayMetrics.density).toInt() - rail - 42
        val innerW = (panelWidth/resources.displayMetrics.density).toInt()
        val desc = innerH >= 176
        browse.visibility = if (desc) V.VISIBLE else V.GONE
        val thumbArea = innerH - (if(desc) 34 else 0) - 58 - 2
        twoRows = wide && thumbArea >= 150
        val rows = if (twoRows) 2 else 1
        columns = ((innerW-18)/91f).roundToInt().coerceIn(2,7)
        tileW = (panelWidth - dp(18)) / columns
        tileH = (thumbArea/rows-26).coerceIn(40,142)
        toolSpace=innerH
        lookName.textSize = if(wide) 15f else 17f
        backLooks.visibility=if (innerW>=330) V.VISIBLE else V.GONE
        nextLooks.visibility=backLooks.visibility
        if (!desc) group=""
        refreshCompare(); refreshLooks(); refreshTabs()
    }
    private fun pageLooks(direction: Int) {
        lookStrip.removeCallbacks(snapStrip)
        val current=(lookStrip.scrollX.toFloat()/tileW).roundToInt()
        val dest=(current + columns*direction).coerceIn(0,(lookRow.childCount-columns).coerceAtLeast(0))
        lookStrip.smoothScrollTo(dest*tileW,0)
    }
    private fun updateBrowse() {
        if (tileW<=0) return
        val left=(lookStrip.scrollX.toFloat()/tileW).roundToInt()
        val right=(left+columns).coerceAtMost(lookRow.childCount)
        backLooks.isEnabled=left>0
        nextLooks.isEnabled=right<lookRow.childCount
        backLooks.alpha=if(backLooks.isEnabled)1f else .24f
        nextLooks.alpha=if(nextLooks.isEnabled)1f else .24f
    }
    private fun alignSelection() {
        if(tileW<=0) return
        val index=visibleLooks.indexOf(edit.look).coerceAtLeast(0)/(if(twoRows) 2 else 1)
        val first=(lookStrip.scrollX.toFloat()/tileW).roundToInt()
        val left=if(index in first until first+columns) first else index-columns/2
        lookStrip.scrollTo(left.coerceIn(0,(lookRow.childCount-columns).coerceAtLeast(0))*tileW,0)
        updateBrowse()
    }
    private fun revealLook() { lookStrip.post { alignSelection() } }
    private fun updateHistory() {
        undoButton.isEnabled = undo.isNotEmpty(); redoButton.isEnabled = redo.isNotEmpty()
        undoButton.alpha = if (undo.isEmpty()) .27f else 1f
        redoButton.alpha = if (redo.isEmpty()) .27f else 1f
    }
    private fun remember() {
        if (undo.size >= 64) undo.removeFirst()
        undo.addLast(edit.copy()); redo.clear(); updateHistory()
    }
    private fun stepHistory(from: ArrayDeque<Edit>, to: ArrayDeque<Edit>) {
        if (from.isEmpty()) return
        to.addLast(edit.copy()); val mode = edit.mode; edit = from.removeLast()
        val scroll=scroller.scrollY
        if (edit.look !in visibleLooks) group=""
        updateHistory(); refreshLooks(); refreshTabs(); updateProfile(); push(); save()
        scroller.scrollTo(0,scroll)
        if (mode != edit.mode) engine.thumbs()
    }
    override fun previewRange(range: Egl.Range) {
        preview = range
        if (loaded) updateProfile()
    }
    private fun updateProfile() {
        val badge = if (preview == Egl.Range.SDR) "" else "HDR  ·  "
        profile.text = badge + if (video && info.isNotBlank()) "$dimensions  ·  $info ▾"
            else if (video) "${dimensions}  ·  %.2f fps  ·  %s ▾".format(fps, listOf("O-Log2", "O-Log", "Rec.709")[edit.mode])
            else listOf(dimensions,info).filter { it.isNotBlank() }.joinToString("  ·  ")+" ▾"
    }
    private var dimensions = ""
    private fun mediaMenu(anchor: V) {
        PopupMenu(this,anchor).apply {
            menu.add(0,1,1,"Foto oder Video öffnen …")
            if(recentList().isNotEmpty()) menu.add(0,2,2,"Zuletzt geöffnet …")
            if (loaded && video && info.isBlank()) menu.add(0,3,3,"Farbprofil ändern …")
            menu.add(0,4,4,if(wide) "Ins Hochformat drehen" else "Ins Querformat drehen")
            if (requestedOrientation != android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER)
                menu.add(0,5,5,"Automatisch drehen")
            setOnMenuItemClickListener {
                when(it.itemId) {
                    1 -> pick()
                    2 -> recent(anchor)
                    3 -> chooseProfile(anchor)
                    4 -> requestedOrientation = if (wide) android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT
                        else android.content.pm.ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                    5 -> requestedOrientation = android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER
                }
                true
            }
            show()
        }
    }
    private fun chooseProfile(anchor: V) {
        PopupMenu(this, anchor).apply {
            listOf("O-Log2", "O-Log", "Rec.709").forEachIndexed { i, label ->
                menu.add(0, i, i, if (edit.mode == i) "✓  $label" else label)
            }
            setOnMenuItemClickListener {
                remember(); edit.mode = it.itemId; updateProfile(); push(); save(); engine.thumbs(); true
            }
            show()
        }
    }
    // ---------- view state
    private fun resetZoom() {
        oneToOne=false; zoom=1f; panX=.5f; panY=.5f
    }
    private fun installGestures(surface: SurfaceView) {
        var multi=false
        var lastX=0f; var lastY=0f
        var downX=0f; var downY=0f
        val slop=android.view.ViewConfiguration.get(this).scaledTouchSlop
        val showOriginal=Runnable {
            if (loaded && !multi && compare==0) {
                peek=true; surface.performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK); push()
            }
        }
        fun cancelPeek() {
            surface.removeCallbacks(showOriginal)
            if (peek) { peek=false; push() }
        }
        fun zoomAt(next:Float,x:Float,y:Float) {
            panX=anchor(surface.width.toFloat(),minOf(surface.width.toFloat(),surface.height*frameAspect),x,panX,zoom,next)
            panY=anchor(surface.height.toFloat(),minOf(surface.height.toFloat(),surface.width/frameAspect),y,panY,zoom,next)
            zoom=next
            push(true)
        }
        val scale=android.view.ScaleGestureDetector(this,object:android.view.ScaleGestureDetector.SimpleOnScaleGestureListener(){
            override fun onScaleBegin(detector: android.view.ScaleGestureDetector):Boolean {
                if (compare==1) return false
                if (oneToOne) {
                    val fit=minOf(surface.width.toFloat()/frameWidth,surface.height.toFloat()/frameHeight)
                    zoom=(1f/fit).coerceIn(1f,6f); oneToOne=false; refreshCompare(); push()
                }
                return true
            }
            override fun onScale(detector: android.view.ScaleGestureDetector):Boolean {
                zoomAt((zoom*detector.scaleFactor).coerceIn(1f,6f),detector.focusX,detector.focusY)
                return true
            }
        }).apply { isQuickScaleEnabled=false }
        val taps=android.view.GestureDetector(this,object:android.view.GestureDetector.SimpleOnGestureListener(){
            override fun onDown(e:MotionEvent)=true
            override fun onDoubleTap(e:MotionEvent): Boolean {
                cancelPeek(); multi=true
                if (compare==1) { split=.5f; push() }
                else if (zoom>1 || oneToOne) { resetZoom(); refreshCompare(); push() }
                else zoomAt(2f,e.x,e.y)
                return true
            }
        }).apply { setIsLongpressEnabled(false) }
        surface.setOnTouchListener { v,e ->
            if (!loaded) return@setOnTouchListener false
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    multi=false; lastX=e.x; lastY=e.y; downX=e.x; downY=e.y
                    if (compare==0) v.postDelayed(showOriginal,180)
                }
                MotionEvent.ACTION_POINTER_DOWN -> { multi=true; cancelPeek() }
                MotionEvent.ACTION_MOVE -> if (!multi) {
                    if (abs(e.x-downX)>slop || abs(e.y-downY)>slop) v.removeCallbacks(showOriginal)
                    val w=minOf(v.width.toFloat(),v.height*frameAspect)
                    val h=minOf(v.height.toFloat(),v.width/frameAspect)
                    if (compare==1) {
                        split=((e.x-(v.width-w)/2)/w).coerceIn(0f,1f); push()
                    } else if (oneToOne || zoom>1f) {
                        val dx=if (oneToOne) frameWidth-v.width.toFloat() else w*zoom-v.width
                        val dy=if (oneToOne) frameHeight-v.height.toFloat() else h*zoom-v.height
                        if (dx>0) panX=(panX-(e.x-lastX)/dx).coerceIn(0f,1f)
                        if (dy>0) panY=(panY-(e.y-lastY)/dy).coerceIn(0f,1f)
                        push(!oneToOne)
                    }
                    lastX=e.x; lastY=e.y
                }
                MotionEvent.ACTION_UP,MotionEvent.ACTION_CANCEL -> cancelPeek()
            }
            taps.onTouchEvent(e); scale.onTouchEvent(e)
            true
        }
    }
    private fun push(transformOnly:Boolean=false) {
        val e = edit.copy()
        engine.set(View(e, if (peek) 2 else compare, split, grey, oneToOne && video, panX, panY,zoom),transformOnly)
    }
    private fun refreshCompare() {
        compareRow.removeAllViews()
        fun compareChip(label:String, on:Boolean, weight: Float, change: () -> Unit) {
            compareRow.addView(chip(label,on) { change(); refreshCompare(); push() }, lp(0,dp(34),weight,2,0,2))
        }
        compareChip("Original",compare==2,1.08f) { compare=if(compare==2) 0 else 2 }
        compareChip("Vergleich",compare==1,1.22f) {
            compare=if(compare==1) 0 else 1
            if(compare==1) { resetZoom(); split=.5f }
        }
        compareChip("Grau",grey,.8f) { grey=!grey }
        if(video) compareChip("1:1",oneToOne,.65f) {
            zoom=1f; oneToOne=!oneToOne
            if(oneToOne && compare==1) compare=0
            panX=.5f;panY=.5f
        }
        compareRow.addView(symbol("expand","Vollbild",20) { toggleFocus() },lp(dp(41),-1))
    }
    private fun chip(s: String, on: Boolean, click: () -> Unit) = text(s, 13f, if (on) INK else SUB, on).apply {
        gravity = Gravity.CENTER; background = round(if (on) 0xFF39312C.toInt() else PANEL, 9f, if (on) KEY else 0)
        isSelected = on
        setOnClickListener { performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK); click() }
    }
    private val tiles = mutableMapOf<Int,ImageView>()
    private val cards = mutableMapOf<Int,LinearLayout>()
    private fun selectCard(index: Int, active: Boolean) {
        val item=cards[index] ?: return
        item.isSelected=active
        item.getChildAt(0).background=round(if(active) KEY else BORDER,10f)
        (item.getChildAt(1) as TextView).apply {
            setTextColor(if(active) KEY else INK)
            typeface=if(active) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
        }
    }
    private fun refreshLooks() {
        tiles.clear(); cards.clear()
        lookRow.removeAllViews()
        val l = cat.looks[edit.look]
        lookName.text = l.name+"  ▾"; lookName.tooltipText=l.desc
        categories.removeAllViews()
        listOf("" to "Alle","Stimmung" to "Stimmungen","Film" to "Filmprofile").forEach { (key,label) ->
            val selected = group==key
            val category=text(label,12f,if(selected) KEY else SUB,selected).apply {
                gravity=Gravity.CENTER; isSelected=selected
                if (selected) background=round(0xff3d3028.toInt(),9f)
                setOnClickListener {
                    if (group!=key) {
                        group=key; lookStrip.scrollTo(0,0)
                        refreshLooks()
                    }
                }
            }
            categories.addView(category,lp(0,-1,if (key.isEmpty()) .52f else 1f,1,1,1,1))
        }
        visibleLooks=cat.looks.indices.filter { group.isEmpty() || cat.looks[it].group==group }
        var stack = column()
        visibleLooks.forEachIndexed { pos,i ->
            val look=cat.looks[i]
            if (!twoRows || pos%2==0) {
                stack=column()
                lookRow.addView(stack,lp(tileW,-2))
            }
            val chosen = i == edit.look
            val item = column().apply {
                setPadding(dp(3),dp(2),dp(3),dp(2))
                isSelected=chosen
                contentDescription=look.name; tooltipText=look.desc
            }
            val image = FrameLayout(this).apply {
                background = round(if(chosen) KEY else BORDER,10f)
                setPadding(dp(2),dp(2),dp(2),dp(2))
                addView(ImageView(this@MainActivity).apply {
                    background=round(BORDER,8f); clipToOutline=true
                    scaleType=ImageView.ScaleType.CENTER_CROP
                    tiles[i]=this
                    thumbs.getOrNull(i)?.let { setImageBitmap(it) }
                },FrameLayout.LayoutParams(-1,-1))
            }
            item.addView(image,lp(-1,dp(tileH)))
            item.addView(text(look.name,11f,if(chosen)KEY else INK,chosen).apply {
                gravity=Gravity.CENTER
            },lp(-1,dp(22)))
            cards[i]=item
            item.setOnClickListener {
                if (edit.look==i) return@setOnClickListener
                remember()
                selectCard(edit.look,false)
                it.performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK)
                edit.choose(i,cat)
                if (compare==2) { compare=0; refreshCompare() }
                selectCard(i,true)
                lookName.text=look.name+"  ▾"; lookName.tooltipText=look.desc
                push(); save()
            }
            stack.addView(item,lp(-1,-2))
        }
        revealLook()
    }
    private val tabs get() = if (video) listOf("Looks", "Licht", "Farbe", "Schein", "Textur") else listOf("Looks", "Bild", "Licht", "Farbe", "Schein", "Textur")
    private fun dialsFor(t: Int): List<Int> = when (t) {
        0 -> listOf(D.RawTemp, D.RawTint, D.RawExposure, D.RawTone)
        1 -> listOf(D.Exposure, D.Contrast, D.Shadows, D.Highlights, D.Shoulder, D.Depth)
        2 -> listOf(D.Warmth, D.TintAxis, D.Density, D.Skin)
        3 -> listOf(D.Glow, D.HaloHue, D.HaloRadius, D.HaloCut, D.Scatter, D.ScatterRadius)
        else -> listOf(D.Dust, D.GrainScale, D.GrainColor, D.Crisp, D.Edges)
    }
    private fun refreshTabs() {
        if (video && tab == 0) tab = 1
        tabRow.removeAllViews()
        tabs.forEachIndexed { i,s ->
            val t = if (i==0) -1 else if (video) i else i-1
            val active = tab==t
            val tint = if(active) KEY else SUB
            val item = column().apply {
                gravity = Gravity.CENTER
                isSelected=active; contentDescription=s
                background = if (active) round(0xFF332B25.toInt(),10f) else null
                addView(ImageView(this@MainActivity).apply {
                    setImageDrawable(AtelierIcon(s,tint,dp(20)))
                },lp(dp(20),dp(20)))
                addView(text(s,if (wide) 10f else 11f,tint,active).apply { gravity=Gravity.CENTER },lp(-1,-2,0f,0,2))
                setOnClickListener {
                    performHapticFeedback(android.view.HapticFeedbackConstants.CLOCK_TICK)
                    val fold = t == -1 && tab == -1 && !collapsed && !wide
                    if (t==tab && t!=-1 && !collapsed) return@setOnClickListener
                    tab = t
                    if (fold != collapsed) {
                        collapsed = fold
                        sizeEditor()
                    } else refreshTabs()
                }
            }
            tabRow.addView(item,lp(0,-1,1f,1,3,1,3))
        }
        strength.removeAllViews(); strength.addView(slider(D.Strength))
        sliders.removeAllViews()
        looks.visibility = if (tab < 0 && !collapsed) V.VISIBLE else V.GONE
        scroller.visibility = if (tab < 0) V.GONE else V.VISIBLE
        padButton.visibility = if (tab >= 0) V.VISIBLE else V.GONE
        lookName.text = if (tab<0) cat.looks[edit.look].name+"  ▾" else tabs[if(video)tab else tab+1]
        if (tab >= 0) {
            val n=dialsFor(tab).size
            showPad=customPad ?: false
            sliderHeight=((toolSpace-(if(showPad) 91 else 0))/n).coerceIn(56,68)
            padHeight=(toolSpace - sliderHeight*n - 8).coerceIn(83,156)
            padButton.text = if(showPad) "Regler" else "XY-Feld"
            val pair = when(tab) {
                0 -> D.RawTemp to D.RawTint
                1 -> D.Shadows to D.Highlights
                2 -> D.Warmth to D.TintAxis
                3 -> D.HaloHue to D.Glow
                else -> D.GrainScale to D.Dust
            }
            val bars = dialsFor(tab).associateWith { slider(it) }
            val defaults=Edit().also { it.choose(edit.look,cat) }.v
            val pad = GradePad(this, tab, edit, defaults, pair.first, pair.second, {
                if(compare==2) { compare=0; refreshCompare() }
                remember()
            }, {
                for (d in listOf(pair.first, pair.second)) {
                    val box = bars.getValue(d) as LinearLayout
                    val c = controls[d]
                    (box.getChildAt(1) as EditTrack).progress = ((edit.v[d] - c.low) * 1000 / (c.high - c.low)).roundToInt()
                    val label=valueText(d,edit.v[d])
                    box.getChildAt(1).stateDescription=label
                    ((box.getChildAt(0) as LinearLayout).getChildAt(1) as TextView).apply {
                        text=label; setTextColor(if (edit.v[d]!=defaults[d]) KEY else SUB)
                    }
                }
                push()
            }, { save() })
            if (showPad) sliders.addView(pad,lp(-1,dp(padHeight),0f,0,4,0,3))
            bars.values.forEach { sliders.addView(it) }
        }
        scroller.scrollTo(0, 0)
        if(tab<0) revealLook()
    }
    private fun slider(d: Int): V {
        val c = controls[d]
        val box = column().apply { layoutParams=lp(-1,dp(if (d==D.Strength) 52 else sliderHeight)) }
        val value = text(valueText(d, edit.v[d]), 13f, if (d == D.Strength) KEY else INK)
        value.contentDescription = "Wert für ${c.name}"
        val name = text(c.name, 13f, INK)
        box.addView(row(name.also { it.layoutParams = lp(0,-1,1f); it.gravity=Gravity.CENTER_VERTICAL },value.also { it.layoutParams=lp(-2,-1) }),lp(-1,dp(24)))
        val home = Edit().also { it.choose(edit.look,cat) }.v[d]
        val span = c.high-c.low
        fun progressOf(x: Float) = ((x-c.low)*1000/span).roundToInt()
        val bar = EditTrack(this).apply {
            this.home = progressOf(home)
            progress = progressOf(edit.v[d])
            contentDescription = c.name
            stateDescription = valueText(d,edit.v[d])
        }
        var modified = false
        fun setValue(raw: Float) {
            val x = (if (span<=6) (raw*100).roundToInt()/100f else raw.roundToInt().toFloat()).coerceIn(c.low,c.high)
            if (x==edit.v[d]) return
            if (!modified) {
                if (compare==2) { compare=0; refreshCompare() }
                remember(); modified=true
            }
            edit.v[d]=x
            value.text=valueText(d,x)
            value.setTextColor(if (x!=home || d==D.Strength) KEY else SUB)
            bar.stateDescription=value.text
            if (showPad && tab>=0) sliders.getChildAt(0)?.invalidate()
            push()
        }
        bar.change = { setValue(if(it==bar.home) home else c.low+span*it/1000f) }
        bar.finish = {
            bar.progress=progressOf(edit.v[d])
            if (modified) { modified=false; save() }
        }
        fun applyNumber(x:Float) { setValue(x); bar.finish() }
        value.setTextColor(if (edit.v[d]!=home || d==D.Strength) KEY else SUB)
        value.setPadding(dp(12),0,dp(4),0)
        value.gravity=Gravity.CENTER_VERTICAL
        value.setOnClickListener {
            val input = EditText(this).apply {
                inputType=android.text.InputType.TYPE_CLASS_NUMBER or android.text.InputType.TYPE_NUMBER_FLAG_SIGNED or
                    android.text.InputType.TYPE_NUMBER_FLAG_DECIMAL
                setText(edit.v[d].toString().removeSuffix(".0")); selectAll()
            }
            val dialog=AlertDialog.Builder(this).setTitle(c.name).setView(input)
                .setNegativeButton("Abbrechen",null).setNeutralButton("Zurücksetzen") { _,_ -> applyNumber(home) }
                .setPositiveButton("Übernehmen",null).show()
            fun submit() {
                val n=input.text.toString().replace(',','.').toFloatOrNull()
                if(n!=null && n in c.low..c.high) { applyNumber(n); dialog.dismiss() }
                else input.error="Wert zwischen ${c.low} und ${c.high}"
            }
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener { submit() }
            input.setOnEditorActionListener { _,_,_ -> submit(); true }
            input.requestFocus()
            dialog.window?.setSoftInputMode(android.view.WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE)
        }
        name.setOnLongClickListener { status(c.hint); status.postDelayed(hideMessage,2500); true }
        var lastTap = 0L
        name.setOnClickListener {
            val now = android.os.SystemClock.uptimeMillis()
            if (now-lastTap < 350) { applyNumber(home); lastTap=0L }
            else lastTap=now
        }
        box.addView(bar, lp(-1,0,1f))
        return box
    }
    private fun resetLook() {
        val keep = edit.v.copyOfRange(D.GPU, D.COUNT)
        val mode = edit.mode
        edit = Edit(edit.look, mode).also { it.choose(edit.look, cat); keep.copyInto(it.v, D.GPU) }
        refreshTabs(); push(); save()
    }
    private fun status(s: String?) {
        status.removeCallbacks(hideMessage)
        status.text = s ?: ""; status.visibility = if (s.isNullOrEmpty()) V.GONE else V.VISIBLE
    }
    private fun stamp(us: Long): String { val s = (us / 1_000_000).toInt(); return "%d:%02d".format(s / 60, s % 60) }

    // ---------- files
    private fun pick() {
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE); type = "*/*"
            putExtra(Intent.EXTRA_MIME_TYPES, arrayOf("video/*", "image/*"))
        }, 1)
    }
    @Deprecated("startActivityForResult")
    override fun onActivityResult(req: Int, res: Int, data: Intent?) {
        super.onActivityResult(req, res, data)
        val u = data?.data ?: return
        try { contentResolver.takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION) } catch (_: Exception) {}
        open(u)
    }
    private fun open(u: Uri) {
        save()
        filmstrip.clear()
        uri = u
        if (focus) toggleFocus()
        posUs = 0; loaded = false; focus = false; compare = 0; resetZoom(); peek=false; grey = false
        undo.clear(); redo.clear(); updateHistory(); tab = -1; collapsed = false; group=""
        sizeEditor()
        val saved = runCatching { prefs.getString("edit:$u", null)?.let { Edit.fromJson(JSONObject(it)) } }.getOrNull()
            ?.takeIf { it.first.look in cat.looks.indices && it.first.mode in 0..2 && it.first.v.all(Float::isFinite) }
        edit = saved?.first ?: Edit().also { it.choose(0, cat) }
        thumbs = emptyList()
        empty.visibility = V.GONE
        status("Wird geöffnet …")
        push()
        engine.open(u, saved?.first, saved?.second ?: 0.0)
        prefs.edit().putString("last", u.toString())
            .putString("recent", JSONArray((listOf(u.toString()) + recentList().filter { it != u.toString() }).take(20)).toString()).apply()
    }
    private fun recentList(): List<String> = try {
        JSONArray(prefs.getString("recent", "[]")).let { a -> (0 until a.length()).map { a.getString(it) } }
    } catch (_: Exception) { emptyList() }
    private fun recent(anchor: V) {
        val list = recentList(); if (list.isEmpty()) return
        val m = PopupMenu(this, anchor)
        list.forEachIndexed { i, s -> m.menu.add(0, i, i, try { displayName(this, Uri.parse(s)) } catch (_: Exception) { s }) }
        m.setOnMenuItemClickListener { open(Uri.parse(list[it.itemId])); true }
        m.show()
    }
    private fun save() {
        if (!loaded) return
        val u = uri ?: return
        prefs.edit().putString("edit:$u", edit.toJson(posUs / 1e6).toString()).apply()
    }
    private var frameRotation = 0
    private var frameWidth = 0
    private var frameHeight = 0
    private var selectedOutput = Output.SDR
    private fun exportNow() {
        if (!loaded || overlay.visibility == V.VISIBLE) return
        if (playing) engine.pause()
        val formats = mutableListOf<Output>()
        if (video) {
            val w = if (frameRotation % 180 == 0) frameWidth else frameHeight
            val h = if (frameRotation % 180 == 0) frameHeight else frameWidth
            if (Output.CAMERA.encoder(true, w, h) != null) formats.add(Output.CAMERA)
            else if (Output.CAMERA_HLG.encoder(true, w, h) != null) formats.add(Output.CAMERA_HLG)
            if (Output.HLG.encoder(true, frameWidth, frameHeight) != null) {
                formats.add(Output.MOBILE)
                formats.add(Output.HLG)
            }
            if (frameWidth % 4 == 0 && Output.CHAT.encoder(false, frameWidth, frameHeight) != null) formats.add(Output.CHAT)
            if (Output.DOLBY.encoder(true, frameWidth, frameHeight) != null) formats.add(Output.DOLBY)
        } else if (android.os.Build.VERSION.SDK_INT >= 34) formats.add(Output.PHOTO)
        if (formats.isEmpty()) {
            AlertDialog.Builder(this).setTitle("SDR exportieren?")
                .setMessage(if (video) "Für diese Auflösung ist kein passender 10-Bit-Encoder verfügbar." else "Ultra HDR benötigt Android 14 oder neuer.")
                .setPositiveButton("SDR speichern") { _, _ -> startExport(Output.SDR) }
                .setNegativeButton("Abbrechen", null).show()
            return
        }
        formats.add(Output.SDR)
        val labels = formats.map { if (it == Output.SDR) (if (video) "SDR · Rec.709" else "SDR · JPEG") else it.label }
        AlertDialog.Builder(this).setTitle(if (video) "Video exportieren" else "Foto exportieren")
            .setItems(labels.toTypedArray()) { _, index -> startExport(formats[index]) }
            .setNegativeButton("Abbrechen", null).show()
    }

    private fun startExport(output: Output) {
        selectedOutput = output
        if (!loaded || overlay.visibility == V.VISIBLE) return
        if (playing) engine.pause()
        save()
        overlay.visibility = V.VISIBLE; overlayBar.progress = 0; overlayText.text = "Wird vorbereitet …"
        exportStart = android.os.SystemClock.elapsedRealtime()
        window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        push()
        engine.export(output)
    }

    // ---------- engine callbacks (main thread)
    override fun opened(name: String, video: Boolean, w: Int, h: Int, durationUs: Long, fps: Float, info: String, mode: Int, rotation: Int) {
        frameRotation = rotation
        frameWidth = w; frameHeight = h
        this.video = video; this.durationUs = durationUs; this.fps = fps
        edit.mode = mode; loaded = true
        if (video) uri?.let { filmstrip.load(it,durationUs) }
        time.tag=null
        position(posUs, false)
        frameAspect = w.toFloat() / h; dimensions = "$w × $h"
        title.text = name
        this.info=info
        updateProfile()
        if (!video) oneToOne = false
        sizeEditor()
        status(null)
        push()
    }
    override fun position(us: Long, playing: Boolean) {
        if (dragging) return
        if (this.playing != playing) {
            playButton.setIcon(if(playing) "pause" else "play",21)
            playButton.contentDescription=if(playing) "Pause" else "Abspielen"
            playButton.tooltipText=playButton.contentDescription
        }
        posUs=us; this.playing=playing
        stage.keepScreenOn=playing
        if (durationUs > 0) timeline.progress = (us * timeline.max / durationUs).toInt()
        val seconds=(if(showRemaining) durationUs-us else us).coerceAtLeast(0)/1_000_000
        val label=if (showRemaining) -seconds-1 else seconds
        if (time.tag!=label) {
            time.tag=label
            time.text=(if(showRemaining) "−" else "")+stamp(seconds*1_000_000)
            time.contentDescription="Position ${stamp(us)} von ${stamp(durationUs)}"
        }
    }
    override fun thumbs(images: List<Bitmap>) {
        images.forEachIndexed { index, image ->
            if (thumbs.getOrNull(index)!==image) tiles[index]?.setImageBitmap(image)
        }
        thumbs=images
    }
    override fun stats(text: String) { /* Diagnostics stay in logcat. */ }
    override fun progress(fraction: Float, label: String) {
        if (engine.cancel.get()) return
        val value = fraction.coerceIn(0f, 1f)
        val elapsed = android.os.SystemClock.elapsedRealtime() - exportStart
        val eta = if (video && elapsed > 1800 && value > .02f) "  ·  noch ca. ${stamp((elapsed * (1.0 / value - 1) * 1000).toLong())}" else ""
        overlayBar.progress = (value * 1000).toInt()
        overlayText.text = label + "\n%.0f %%".format(value * 100) + eta
    }
    private fun shareZip(target: Uri) {
        engine.cancel.set(false)
        overlay.visibility = V.VISIBLE; overlayBar.progress = 0; overlayText.text = "ZIP wird erstellt …"
        window.addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        kotlin.concurrent.thread(name = "Lichtwerk ZIP") {
            val result = runCatching {
                Store.archive(applicationContext, target, engine.cancel) { pct ->
                    runOnUiThread { overlayBar.progress = pct * 10 }
                }
            }
            runOnUiThread {
                if (isFinishing || isDestroyed) return@runOnUiThread
                window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                overlay.visibility = V.GONE
                status.removeCallbacks(hideMessage)
                result.onSuccess {
                    status("ZIP in Downloads/Lichtwerk gespeichert")
                    shareOriginal(it)
                }.onFailure {
                    status(if (engine.cancel.get()) "ZIP abgebrochen" else "ZIP fehlgeschlagen · ${it.message}")
                }
                status.postDelayed(hideMessage, 6000)
            }
        }
    }

    private fun shareOriginal(target: Uri) {
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = contentResolver.getType(target)
            putExtra(Intent.EXTRA_STREAM, target)
            clipData = android.content.ClipData.newRawUri("Lichtwerk", target)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        try { startActivity(Intent.createChooser(intent, "Datei teilen")) }
        catch (_: android.content.ActivityNotFoundException) { status("Keine App zum Teilen gefunden") }
    }

    override fun finished(message: String, ok: Boolean, target: Uri?) {
        window.clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        overlay.visibility = V.GONE; status(message); status.postDelayed(hideMessage, 6000)
        if (isFinishing || isDestroyed) return
        if (ok && target != null && selectedOutput != Output.SDR) {
            if (selectedOutput == Output.CHAT) {
                AlertDialog.Builder(this).setTitle("SDR-Kopie gespeichert")
                    .setMessage("H.264 für den Chat. Für HDR das HDR-Original als Dokument senden.")
                    .setPositiveButton("Teilen") { _, _ -> shareOriginal(target) }
                    .setNegativeButton("Fertig", null).show()
                return
            }
            AlertDialog.Builder(this).setTitle("${selectedOutput.label} gespeichert")
                .setMessage("$message\n\nAls Original senden oder eine ZIP in Downloads/Lichtwerk speichern und teilen. Die ZIP schützt HDR vor Messenger-Komprimierung. Zum Ansehen zuerst entpacken.")
                .setNeutralButton("Als ZIP teilen") { _, _ -> shareZip(target) }
                .setPositiveButton("Original teilen") { _, _ -> shareOriginal(target) }
                .setNegativeButton("Fertig", null).show()
        } else if (!ok && selectedOutput != Output.SDR && !engine.cancel.get()) {
            AlertDialog.Builder(this).setTitle("Export fehlgeschlagen").setMessage(message)
                .setPositiveButton("Format wählen") { _, _ -> exportNow() }.setNegativeButton("Schließen", null).show()
        }
    }
    override fun failed(message: String) { if (!loaded) empty.visibility = V.VISIBLE; status(message) }
}
