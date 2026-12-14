package de.lichtwerk.atelier

import android.app.Instrumentation
import android.graphics.Bitmap
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import org.json.JSONObject

/** Debug builds only. Run against the last opened file, without altering the edit. */
class DeviceCheck : Instrumentation(), Listener {
    private lateinit var engine: Engine
    private lateinit var args: Bundle
    private lateinit var edit: Edit
    private var started = false
    private var running = false
    override fun onCreate(arguments: Bundle) { super.onCreate(arguments); args = arguments; start() }
    override fun onStart() {
        val ctx = targetContext
        val catalog = Catalog(ctx)
        val prefs = ctx.getSharedPreferences("atelier", 0)
        val file = args.getString("fixture")
        val uri = if (file != null) Uri.fromFile(java.io.File(ctx.filesDir, java.io.File(file).name)) else Uri.parse(prefs.getString("last", null))
        edit = prefs.getString("edit:$uri", null)?.let { Edit.fromJson(JSONObject(it)).first } ?: Edit().apply { choose(1, catalog); mode = 0 }
        args.getString("look")?.let { edit = Edit(mode = edit.mode).apply { choose(it.toInt(), catalog) } }
        if (args.containsKey("plain")) edit = edit.neutral()
        engine = Engine(ctx, catalog, this)
        engine.set(View(edit))
        engine.open(uri, edit, 0.0)
    }
    override fun opened(name: String, video: Boolean, w: Int, h: Int, durationUs: Long, fps: Float, info: String, mode: Int, rotation: Int) {
        Log.i(TAG, "Check $w × $h $fps fps, mode=$mode look=${edit.look} ${edit.v.toList()}")
        if (args.containsKey("play")) { engine.mute(true); engine.play() }
        else engine.export(args.getString("output")?.let { Output.valueOf(it) } ?: Output.SDR)
        started = true
    }
    override fun position(us: Long, playing: Boolean) {
        if (started && running && !playing) finished("Ende", true)
        running = playing
    }
    override fun thumbs(images: List<Bitmap>) { Log.i(TAG, "Vorschauen ${images.size}") }
    override fun stats(text: String) {}
    override fun progress(fraction: Float, label: String) {
        val pct = args.getString("stop")?.toInt() ?: 101
        if (fraction * 100 >= pct) engine.cancel.set(true)
    }
    override fun finished(message: String, ok: Boolean, target: Uri?) {
        engine.release()
        Log.i(TAG, "Check Ende $message")
        Handler(Looper.getMainLooper()).postDelayed({ finish(if (ok) -1 else 0, Bundle().apply { putString("result", message) }) }, 500)
    }
    override fun failed(message: String) = finished(message, false)
}
