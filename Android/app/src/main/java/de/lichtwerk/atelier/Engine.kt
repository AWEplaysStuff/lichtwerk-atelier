package de.lichtwerk.atelier

import android.content.Context
import android.graphics.Bitmap
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import android.media.MediaMuxer
import android.net.Uri
import android.opengl.EGL14
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLES31 as G
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.view.Surface
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

// What the screen shows, set from the UI thread.
class View(
    val edit: Edit, val compare: Int = 0, val split: Float = .5f, val grey: Boolean = false,
    val oneToOne: Boolean = false, val panX: Float = .5f, val panY: Float = .5f, val zoom: Float = 1f,
)

interface Listener {
    fun previewRange(range: Egl.Range)
    fun opened(name: String, video: Boolean, w: Int, h: Int, durationUs: Long, fps: Float, info: String, mode: Int, rotation: Int = 0)
    fun position(us: Long, playing: Boolean)
    fun thumbs(images: List<Bitmap>)
    fun stats(text: String)
    fun progress(fraction: Float, label: String)
    fun finished(message: String, ok: Boolean, target: Uri? = null)
    fun failed(message: String)
}

// All GPU and codec work on one thread: preview, playback, thumbnails and export.
class Engine(private val ctx: Context, private val cat: Catalog, private val ui: Listener, private val hdrTypes: IntArray) {
    private val thread = HandlerThread("Lichtwerk GPU").also { it.start() }
    private val h = Handler(thread.looper)
    private val main = Handler(Looper.getMainLooper())
    private lateinit var egl: Egl
    private lateinit var shaders: Shaders
    private lateinit var dev: Develop
    private lateinit var thumbDev: Develop
    private var maxBlock = 128L shl 20  // bytes one shader buffer may hold
    private var blit = 0; private var viewTex = 0; private var viewW = 0; private var viewH = 0
    private var surface: EGLSurface? = null; private var sw = 0; private var sh = 0

    private var clip: Clip? = null; private var decoder: Decoder? = null
    private val src = Source()
    private var photo: Photo? = null; private var photoBuf = 0; private var photoUri: Uri? = null
    private var uri: Uri? = null
    private var decoderAligned = false
    private var hasFrame = false; private var frameUs = 0L
    @Volatile private var view = View(Edit())
    private var playing = false; private var sound: Sound? = null
    private var t0 = 0L; private var startUs = 0L
    private var rendered = 0; private var late = 0; private var worstMs = 0.0
    @Volatile private var muted = false
    val cancel = AtomicBoolean(false)
    private val drawPending = AtomicBoolean()
    private val seekPending = java.util.concurrent.atomic.AtomicLong(-1)
    @Volatile private var closed = false
    private var ready = false
    private fun guarded(block: () -> Unit) {
        if (closed) return
        try { block() } catch (e: Exception) {
            stopPlay()
            Log.e(TAG, "Vorschau", e)
            main.post { ui.failed(e.message ?: "Vorschau nicht verfügbar") }
        }
    }

    init { h.post { guarded { setup(); ready = true } } }

    private fun setup() {
        egl = Egl(hdrTypes)
        shaders = Shaders(ctx)
        dev = Develop(shaders, cat); thumbDev = Develop(shaders, cat)
        val vs = "#version 310 es\nout vec2 uv;uniform vec4 rect;void main(){vec2 p=vec2(gl_VertexID&1,gl_VertexID>>1);uv=vec2(p.x,1.-p.y);gl_Position=vec4(rect.xy+p*rect.zw,0,1);}"
        val fs = "#version 310 es\nprecision highp float;in vec2 uv;out highp vec4 o;uniform highp sampler2D t;void main(){o=texture(t,uv);}"
        blit = link(vs, fs)
        val m = LongArray(1); G.glGetInteger64v(G.GL_MAX_SHADER_STORAGE_BLOCK_SIZE, m, 0); maxBlock = m[0]
        Log.i(TAG, "GPU: ${G.glGetString(G.GL_RENDERER)}, SSBO max ${maxBlock shr 20} MB")
        // Compile on demand, so a photo or export kernel cannot delay video opening.
    }
    private fun link(vs: String, fs: String): Int {
        fun sh(type: Int, s: String) = G.glCreateShader(type).also { G.glShaderSource(it, s); G.glCompileShader(it) }
        val p = G.glCreateProgram()
        G.glAttachShader(p, sh(G.GL_VERTEX_SHADER, vs)); G.glAttachShader(p, sh(G.GL_FRAGMENT_SHADER, fs)); G.glLinkProgram(p)
        return p
    }

    // ---- UI thread API
    fun surface(s: Surface?, w: Int, hgt: Int) = h.post { guarded {
        surface?.let { egl.release(it) }; surface = null
        if (s != null && s.isValid && w > 0 && hgt > 0) {
            val window = egl.window(s)
            val range = egl.range
            main.post { ui.previewRange(range) }
            surface = window; sw = w; sh = hgt
            EGL14.eglSwapInterval(egl.display, 1)
            draw()
        }
    } }
    private val gradePending = AtomicBoolean()
    fun set(v: View, transformOnly: Boolean = false) {
        if (!transformOnly) gradePending.set(true)
        view = v
        if (drawPending.compareAndSet(false, true)) h.post {
            drawPending.set(false)
            guarded {
                val needsGrade=gradePending.getAndSet(false)
                if (!playing) {
                    if (needsGrade || viewTex==0 || !hasFrame) draw() else present(view,0)
                }
            }
        }
    }
    fun open(u: Uri, edit: Edit?, time: Double) = h.post { guarded { load(u, edit, time) } }
    fun seek(us: Long) {
        if (seekPending.getAndSet(us) < 0) h.post { guarded {
            stopPlay()
            seekTo(seekPending.getAndSet(-1))
        } }
    }
    fun play() = h.post { guarded { startPlay() } }
    fun pause() = h.post { guarded { stopPlay(); draw() } }
    fun mute(m: Boolean) { muted = m; sound?.mute(m) }
    @Volatile private var thumbJob = 0
    private var refreshAfterPlay = false
    fun thumbs() = h.post { guarded { makeThumbs() } }
    fun export(output: Output = Output.SDR) {
        cancel.set(false)
        h.post {
            try {
                check(hasFrame && ready) { "Keine Datei geöffnet" }
                if (photo != null) {
                    check(output == Output.SDR || output == Output.PHOTO)
                    exportPhoto(output == Output.PHOTO)
                } else {
                    check(output != Output.PHOTO)
                    exportVideo(output)
                }
            } catch (x: Exception) {
                Log.e(TAG, "Speichern", x)
                main.post { ui.finished(x.message ?: "Export nicht möglich", false) }
            }
        }
    }
    fun release() {
        closed = true; cancel.set(true)
        h.post {
            stopPlay(); decoder?.release(); clip?.release()
            if (::egl.isInitialized) { surface?.let { egl.release(it) }; egl.close() }
            thread.quitSafely()
        }
    }

    // ---- loading
    private fun load(u: Uri, edit: Edit?, time: Double) {
        thumbJob++; refreshAfterPlay=false
        stopPlay(); decoder?.release(); decoder = null; clip?.release(); clip = null
        photo = null; free(photoBuf); photoBuf = 0; hasFrame = false; uri = u
        val began = SystemClock.elapsedRealtime()
        try {
            check(ready) { "GPU nicht bereit" }
            val name = displayName(ctx, u)
            if (isPhoto(ctx, u)) {
                // Preview at the screen's long side; the export decodes the full size.
                val p = Photo.load(ctx, u, max(1440, max(sw, sh)), maxBlock / 8)
                photo = p; photoUri = u
                photoBuf = ssbo(p.pixels.capacity().toLong(), p.pixels, G.GL_STATIC_DRAW)
                src.photo = photoBuf
                hasFrame = true
                main.post { ui.opened(name, false, p.fullW, p.fullH, 0, 0f, p.info, 2) }
            } else {
                src.photo = 0
                val c = Clip(ctx, u); clip = c
                src.rot = c.rot; src.full = c.full; src.kr = c.kr; src.kb = c.kb; src.hdrTransfer = c.hdrTransfer
                val start = (time * 1e6).toLong()
                val mode = if (c.hdrTransfer != 0) 2 else edit?.mode ?: c.mode
                view.edit.mode = mode
                if (G.glGetString(G.GL_EXTENSIONS).contains("GL_EXT_YUV_target")) {
                    var stream: ExternalFrames? = null
                    try {
                        shaders.get("grade", EXTERNAL)
                        stream = ExternalFrames(c.w, c.h)
                        decoder = Decoder(c, stream)
                        seekTo(start)
                        check(hasFrame)
                        Log.i(TAG, "Direkter YUV-Decoder aktiv")
                    } catch (e: Exception) {
                        Log.w(TAG, "Wechsel auf Bildpuffer", e)
                        if (decoder != null) decoder?.release() else stream?.release()
                        decoder = null; hasFrame = false
                    }
                }
                if (decoder == null) {
                    decoder = Decoder(c)
                    seekTo(start)
                }
                check(hasFrame) { "Kein Videobild erhalten" }
                main.post { ui.opened(name, true, c.ow, c.oh, c.durationUs, c.fps, listOf("", "HLG", "PQ")[c.hdrTransfer], mode, c.rot) }
            }
            if (photo != null) draw()
            Log.i(TAG, "Erstes Bild nach ${SystemClock.elapsedRealtime() - began} ms")
            thumbs()
        } catch (e: Exception) {
            Log.e(TAG, "open", e); main.post { ui.failed("Nicht lesbar: ${e.message}") }
        }
    }
    private fun seekTo(us: Long) {
        val d = decoder ?: return
        val c = clip!!
        val target = us.coerceIn(0, max(0, c.durationUs - (1e6 / c.fps).toLong()))
        decoderAligned = false
        d.seek(target)
        val half = (5e5 / c.fps).toLong()
        val deadline = SystemClock.elapsedRealtime() + 8000
        while (!closed && !d.ended) {
            check(SystemClock.elapsedRealtime() < deadline) { "Decoder antwortet nicht" }
            val f = d.next(100_000) ?: continue
            if (seekPending.get() >= 0 && hasFrame) { d.done(f.first); return }
            if (f.second + half < target && !d.ended) { d.done(f.first); continue }
            upload(f); break
        }
        main.post { ui.position(frameUs, playing) }
        draw()
    }
    private fun upload(f: Pair<Int, Long>) {
        val d = decoder!!
        d.transfer(f.first, src)
        frameUs = f.second; hasFrame = true; decoderAligned = true
    }

    // ---- rendering
    private class Frame(val w: Int, val h: Int, val fw: Int, val fh: Int, val ox: Int, val oy: Int, val scale: Float)
    // Buffer size: the source fitted to the screen (never larger), or a 1:1 window of it.
    private fun frameFor(v: View): Frame {
        val ow = photo?.w ?: clip?.ow ?: 1; val oh = photo?.h ?: clip?.oh ?: 1
        if (v.oneToOne && photo == null) {
            val w = min(ow, sw) and 3.inv(); val hh = min(oh, sh) and 1.inv()
            val ox = ((ow - w) * v.panX).roundToInt(); val oy = ((oh - hh) * v.panY).roundToInt()
            return Frame(w, hh, ow, oh, ox, oy, 1f)
        }
        if (photo != null) return Frame(ow, oh, ow, oh, 0, 0, 1f)
        val f = min(1f, min(sw.toFloat() / ow, sh.toFloat() / oh))
        val w = max(4, (ow * f).roundToInt() and 3.inv()); val hh = max(2, (oh * f).roundToInt() and 1.inv())
        return Frame(w, hh, w, hh, 0, 0, ow.toFloat() / w)
    }
    private fun render(d: Develop, fr: Frame, e: Edit, time: Int) {
        d.shape(fr.w, fr.h)
        d.settings(e, fr.fw, fr.fh, fr.ox, fr.oy)
        d.source(src, time, fr.scale)
    }
    private fun draw(presentNs: Long = 0) {
        val s = surface ?: return
        if (!hasFrame) { G.glClearColor(.075f, .078f, .09f, 1f); G.glClear(G.GL_COLOR_BUFFER_BIT); egl.swap(s); return }
        val v = view
        val fr = frameFor(v)
        if (viewTex == 0 || viewW != fr.w || viewH != fr.h) {
            if (viewTex != 0) G.glDeleteTextures(1, intArrayOf(viewTex), 0)
            viewTex = Planes.texture(G.GL_RGBA16F, fr.w, fr.h); viewW = fr.w; viewH = fr.h
            G.glTexParameteri(G.GL_TEXTURE_2D, G.GL_TEXTURE_MIN_FILTER, G.GL_LINEAR)
            G.glTexParameteri(G.GL_TEXTURE_2D, G.GL_TEXTURE_MAG_FILTER, G.GL_LINEAR)
        }
        val time = clip?.let { (frameUs * it.fps / 1e6).roundToInt() } ?: 0
        val look = if (v.compare == 2) v.edit.neutral() else v.edit
        if (v.compare == 1) {
            render(dev, fr, v.edit.neutral(), time); dev.view(v.grey, 0, 0f, egl.range, photo != null); dev.develop(src); dev.show(viewTex)
        }
        render(dev, fr, look, time)
        val fromX = if (v.compare == 1) (v.split * fr.w).roundToInt() else 0
        val scr = min(sw.toFloat() / fr.w, sh.toFloat() / fr.h)
        dev.view(v.grey, fromX, if (v.compare == 1) max(1f, 3f / scr) else 0f, egl.range, photo != null)
        dev.develop(src); dev.show(viewTex)
        present(v, presentNs)
    }
    private fun present(v: View, presentNs: Long) {
        val s=surface ?: return
        val scr=min(sw.toFloat()/viewW,sh.toFloat()/viewH)*v.zoom
        // Fit the frame into the surface.
        G.glViewport(0, 0, sw, sh)
        G.glClearColor(.075f, .078f, .09f, 1f); G.glClear(G.GL_COLOR_BUFFER_BIT)
        val dw = viewW * scr / sw * 2; val dh = viewH * scr / sh * 2
        val left = -dw/2 + (.5f-v.panX)*max(0f,dw-2)
        val bottom = -dh/2 + (v.panY-.5f)*max(0f,dh-2)
        G.glUseProgram(blit)
        G.glUniform4f(G.glGetUniformLocation(blit, "rect"), left, bottom, dw, dh)
        G.glActiveTexture(G.GL_TEXTURE0); G.glBindTexture(G.GL_TEXTURE_2D, viewTex)
        G.glUniform1i(G.glGetUniformLocation(blit, "t"), 0)
        G.glDrawArrays(G.GL_TRIANGLE_STRIP, 0, 4)
        if (presentNs > 0) EGLExt.eglPresentationTimeANDROID(egl.display, s, presentNs)
        egl.swap(s)
    }

    // ---- playback: the decoder runs ahead, each frame is developed in full and shown at its time.
    private fun startPlay() {
        val c = clip ?: return
        val d = decoder ?: return
        if (playing) return
        var from = frameUs
        if (from >= c.durationUs - (2e6 / c.fps)) from = 0
        // The current frame is already on screen. Continue with the next sample
        // without flushing the codec or decoding the GOP again on every Play.
        val resume = decoderAligned && hasFrame && !d.ended && from == frameUs
        if (!resume) { decoderAligned = false; d.seek(from) }
        skipUntil = from - (5e5 / c.fps).toLong()
        playing = true; rendered = 0; late = 0; worstMs = 0.0
        startUs = -1
        if (resume) startClock(c, from)
        main.post { ui.position(from, true) }
        h.post(tick)
    }
    private fun startClock(c: Clip, from: Long) {
        startUs = from; t0 = System.nanoTime(); lastShown = 0
        sound = Sound(ctx, c.uri, from, muted).also { it.start() }
    }
    private fun stopPlay() {
        if (!playing) return
        playing = false; playSession++; h.removeCallbacks(tick)
        sound?.finish(); sound = null
        if (refreshAfterPlay && !closed) { refreshAfterPlay=false; thumbs() }
        val stats = "Wiedergabe: $rendered Bilder, $late verspätet verworfen, größter Abstand %.1f ms".format(worstMs)
        Log.i(TAG, stats); main.post { ui.stats(stats); ui.position(frameUs, false) }
    }
    @Volatile private var playSession = 0
    private var lastShown = 0L
    private var skipUntil = 0L  // frames between the key frame and the start
    private val tick = object : Runnable {
        override fun run() = guarded { advance() }
        private fun advance() {
            if (!playing) return
            val d = decoder!!; val c = clip!!
            val f = d.next(20_000)
            if (f == null) {
                if (d.ended) { stopPlay(); frameUs = 0; seekTo(0); return }
                h.post(this); return
            }
            if (f.second < skipUntil) { d.done(f.first); h.post(this); return }
            val now = System.nanoTime()
            if (startUs < 0) startClock(c, f.second)
            val due = t0 + (f.second - startUs) * 1000
            val frameNs = (1e9 / c.fps).toLong()
            if (now > due + frameNs * 2 && due - lastShown < 50_000_000L) { late++; d.done(f.first); h.post(this); return }
            // Stay at most two frames ahead of the display, as on the Mac.
            val wait = due - 2 * frameNs - System.nanoTime()
            if (wait > 0) SystemClock.sleep(wait / 1_000_000)
            upload(f)
            draw(due)
            rendered++
            if (lastShown > 0) worstMs = max(worstMs, (due - lastShown) / 1e6)
            lastShown = due
            val session=playSession
            val shown=frameUs
            main.postDelayed({
                if (session==playSession && !closed) ui.position(shown,true)
            },max(0L,(due-System.nanoTime())/1_000_000))
            h.post(this)
        }
    }

    // Look tiles only show the centre of wide frames. Render that area in detail,
    // keeping film radii and vignette in the coordinate system of the entire image.
    private fun makeThumbs() {
        if (!hasFrame) return
        if (playing) { refreshAfterPlay=true; return }
        val ticket=++thumbJob
        val current=uri
        val at=frameUs
        val v=view
        val image=if (photo!=null) photoUri?.let { Photo.load(ctx,it,360) } ?: return else null
        val input=if (image!=null) Source().also {
            it.photo=ssbo(image.pixels.capacity().toLong(),image.pixels,G.GL_STATIC_DRAW)
        } else src
        val scale=if (image!=null) 1f else max(1f,min(src.ow/300f,src.oh/240f))
        val fullW=image?.w ?: (src.ow/scale).roundToInt()
        val fullH=image?.h ?: (src.oh/scale).roundToInt()
        val w=image?.w ?: (min(400,fullW) and 3.inv())
        val height=image?.h ?: (min(320,fullH) and 1.inv())
        val out=ssbo(4L*w*height)
        val time=(at*(clip?.fps ?: 30f)/1e6).roundToInt()
        val images=ArrayList<Bitmap>()
        // Yield between tiles to let Play, seeking and edits run on this same GL context.
        fun tile() {
            var pending=false
            try {
                if (ticket!=thumbJob || current!=uri || frameUs!=at || playing) {
                    if (playing && ticket==thumbJob) refreshAfterPlay=true
                    return
                }
                val e=v.edit.copy(); e.choose(images.size,cat)
                thumbDev.shape(w,height)
                thumbDev.settings(e,fullW,fullH,(fullW-w)/2,(fullH-height)/2)
                thumbDev.source(input,time,scale)
                thumbDev.develop(input); thumbDev.frameOut(out)
                images.add(read(out,w,height))
                if (images.size%4==0 || images.size==cat.looks.size) {
                    val snapshot=images.toList()
                    main.post { if (!closed && ticket==thumbJob) ui.thumbs(snapshot) }
                }
                if (images.size<cat.looks.size) pending=h.post { guarded { tile() } }
            } finally {
                if (!pending) free(out,if (image!=null) input.photo else 0)
            }
        }
        tile()
    }
    private fun read(buf: Int, w: Int, h: Int): Bitmap {
        G.glBindBuffer(G.GL_SHADER_STORAGE_BUFFER, buf)
        G.glMemoryBarrier(G.GL_BUFFER_UPDATE_BARRIER_BIT)
        val m = G.glMapBufferRange(G.GL_SHADER_STORAGE_BUFFER, 0, 4 * w * h, G.GL_MAP_READ_BIT) as ByteBuffer
        val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
        b.copyPixelsFromBuffer(m.order(ByteOrder.nativeOrder()))
        G.glUnmapBuffer(G.GL_SHADER_STORAGE_BUFFER)
        return b
    }

    // ---- export: full resolution, Export.h's YUV packing on the GPU, hardware HEVC
    private fun exportVideo(output: Output) {
        val hdr = output.hdrMode != 0
        val u = uri ?: return
        stopPlay()
        val e = view.edit.copy()
        val name = displayName(ctx, u).substringBeforeLast('.') + " – " + cat.looks[e.look].name + (if (output.hdrMode == 3) " Kamera HDR.mp4" else if (output == Output.CHAT) " Chat.mp4" else if (output == Output.MOBILE) " HLG.mp4" else if (hdr) " HDR.mp4" else ".mp4")
        val started = System.nanoTime()
        var ok = false; var msg = ""
        val c = checkNotNull(clip)
        val dec = checkNotNull(decoder)
        var enc: MediaCodec? = null; var muxer: MediaMuxer? = null
        val es = Source().also { it.rot = c.rot; it.full = c.full; it.kr = c.kr; it.kb = c.kb; it.hdrTransfer = c.hdrTransfer }
        val ed = Develop(shaders, cat)
        val yuv = IntArray(3)
        val writer = java.util.concurrent.Executors.newSingleThreadExecutor { Thread(it, "Atelier HEVC") }
        var writing: java.util.concurrent.Future<*>? = null
        var reading = -1
        fun awaitCopy() {
            if (reading < 0) return
            try { writing?.get() }
            finally {
                G.glBindBuffer(G.GL_SHADER_STORAGE_BUFFER, yuv[reading])
                reading = -1
                check(G.glUnmapBuffer(G.GL_SHADER_STORAGE_BUFFER)) { "Ungültiger GPU-Puffer" }
            }
        }
        val out = Store.create(ctx, name, true)
        val ax = MediaExtractor()
        var pfd: android.os.ParcelFileDescriptor? = null
        try {
            val camera = output.hdrMode == 3
            val W = if (camera) c.w else c.ow
            val H = if (camera) c.h else c.oh
            if (8L * W * H > maxBlock) error("${W}×$H ist größer als ein GPU-Puffer (${maxBlock shr 20} MB)")
            var choice = if (output == Output.CHAT) null else output.encoder(true, W, H); var bits = 10
            if (choice == null && hdr) error("Kein passender 10-Bit-Encoder für ${output.label} bei ${W}×$H")
            if (choice == null) { choice = output.encoder(false, W, H); bits = 8 }
            if (choice == null) error("Kein passender Videoencoder gefunden")
            check(W % (if (bits == 10) 2 else 4) == 0 && H % 2 == 0) { "Dieses Bildformat lässt sich nicht verlustfrei ausrichten" }
            val f = MediaFormat.createVideoFormat(output.mime, W, H)
            f.setInteger(MediaFormat.KEY_COLOR_FORMAT, choice.second)
            f.setInteger(MediaFormat.KEY_BIT_RATE, max(c.bitrate, (W.toLong() * H * c.fps * .2).toInt().coerceAtMost(200_000_000)))
            f.setFloat(MediaFormat.KEY_FRAME_RATE, c.fps)
            f.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
            if (bits == 10) f.setInteger(MediaFormat.KEY_PROFILE, output.profile)
            f.setInteger(MediaFormat.KEY_COLOR_STANDARD, if (hdr) MediaFormat.COLOR_STANDARD_BT2020 else MediaFormat.COLOR_STANDARD_BT709)
            f.setInteger(MediaFormat.KEY_COLOR_TRANSFER, if (hdr) MediaFormat.COLOR_TRANSFER_HLG else MediaFormat.COLOR_TRANSFER_SDR_VIDEO)
            f.setInteger(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED)
            f.setInteger(MediaFormat.KEY_PRIORITY, 1)
            f.setFloat(MediaFormat.KEY_OPERATING_RATE, c.fps)
            enc = MediaCodec.createByCodecName(choice.first)
            enc.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE); enc.start()
            pfd = ctx.contentResolver.openFileDescriptor(out, "rw")!!
            muxer = MediaMuxer(pfd.fileDescriptor, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4)
            if (camera) muxer.setOrientationHint(c.rot)
            // The original sound, copied unchanged.
            ax.setDataSource(ctx, u, null)
            val at = (0 until ax.trackCount).firstOrNull { ax.getTrackFormat(it).getString(MediaFormat.KEY_MIME)!!.startsWith("audio/") }
            val audioTrack = at?.let { ax.selectTrack(it); muxer.addTrack(ax.getTrackFormat(it)) } ?: -1
            var videoTrack = -1; var started2 = false
            val bytes = if (bits == 10) W * H * 3 else W * H * 3 / 2
            for (i in yuv.indices) yuv[i] = ssbo(bytes.toLong(), null, G.GL_DYNAMIC_READ)
            decoderAligned = false
            dec.seek(0)
            val info = MediaCodec.BufferInfo()
            val total = max(1L, c.durationUs)
            var pending: Long = -1; var slot = 0; var frames = 0; var encoded = 0
            var lastFrame = SystemClock.elapsedRealtime()
            Log.i(TAG, "Exportstart ${choice.first} $bits Bit, ${W}×$H")
            fun drain(block: Boolean) {
                val giveUp = System.nanoTime() + 5_000_000_000L
                while (true) {
                    val o = enc.dequeueOutputBuffer(info, if (block) 10_000 else 0)
                    if (o == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                        videoTrack = muxer.addTrack(enc.outputFormat); muxer.start(); started2 = true
                        if (audioTrack >= 0) {  // all sound first: the muxer interleaves on its own
                            val buf = ByteBuffer.allocateDirect(1 shl 20); val ai = MediaCodec.BufferInfo()
                            while (!cancel.get()) {
                                val n = ax.readSampleData(buf, 0); if (n < 0) break
                                ai.set(0, n, ax.sampleTime, if (ax.sampleFlags and MediaExtractor.SAMPLE_FLAG_SYNC != 0) MediaCodec.BUFFER_FLAG_KEY_FRAME else 0)
                                muxer.writeSampleData(audioTrack, buf, ai); ax.advance()
                            }
                        }
                    } else if (o >= 0) {
                        if (info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0) info.size = 0
                        if (info.size > 0 && started2) { muxer.writeSampleData(videoTrack, enc.getOutputBuffer(o)!!, info); encoded++ }
                        val eos = info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                        enc.releaseOutputBuffer(o, false)
                        if (eos) return
                    } else if (!block) return
                    else check(System.nanoTime() < giveUp && !cancel.get()) { "Encoder antwortet nicht" }
                }
            }
            fun inputIndex(): Int {
                val deadline = SystemClock.elapsedRealtime() + 12000
                while (true) {
                    check(!cancel.get() && SystemClock.elapsedRealtime() < deadline) { "Encoder antwortet nicht" }
                    val index = enc.dequeueInputBuffer(2000)
                    if (index >= 0) return index
                    drain(false)
                }
            }
            // One slot is being read, one waits for the GPU, one receives the next frame.
            // Only the EGL thread maps/unmaps. The writer owns the mapping until its future returns.
            fun submit(s: Int, us: Long) {
                awaitCopy()
                G.glBindBuffer(G.GL_SHADER_STORAGE_BUFFER, yuv[s])
                val m = (G.glMapBufferRange(G.GL_SHADER_STORAGE_BUFFER, 0, bytes, G.GL_MAP_READ_BIT) as ByteBuffer).order(ByteOrder.nativeOrder())
                reading = s
                writing = writer.submit {
                    val i = inputIndex()
                    val img = checkNotNull(enc.getInputImage(i)) { "Encoder bietet keinen Bildpuffer" }
                    copyPlanes(m, img, W, H, bits)
                    enc.queueInputBuffer(i, 0, bytes, us, 0)
                    drain(false)
                }
            }
            ed.shape(c.ow, c.oh); ed.settings(e, c.ow, c.oh, 0, 0); ed.encoderLayout(bits, output)
            while (!cancel.get()) {
                check(SystemClock.elapsedRealtime() - lastFrame < 12000) { "Videodecoder antwortet nicht" }
                val fr = dec.next(50_000)
                if (fr == null) { if (dec.ended) break; continue }
                dec.transfer(fr.first, es)
                val time = (fr.second * c.fps / 1e6).roundToInt()
                ed.source(es, time, 1f)
                ed.develop(es); ed.finish(yuv[slot], bits, W, H)
                G.glMemoryBarrier(G.GL_BUFFER_UPDATE_BARRIER_BIT)
                G.glFlush()
                // Read the previous frame while the GPU works on this one.
                if (pending >= 0) submit((slot + 2) % 3, pending)
                pending = fr.second; slot = (slot + 1) % 3; frames++
                lastFrame = SystemClock.elapsedRealtime()
                if (frames % 300 == 0) Log.d(TAG, "Export $frames Bilder, nativer Heap ${android.os.Debug.getNativeHeapAllocatedSize() shr 20} MB")
                if (frames % 4 == 0) {
                    val fraction = fr.second.toFloat() / total
                    main.post { ui.progress(fraction, name) }
                }
            }
            if (cancel.get()) throw java.util.concurrent.CancellationException()
            if (pending >= 0) submit((slot + 2) % 3, pending)
            awaitCopy()
            val i = inputIndex()
            enc.queueInputBuffer(i, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
            drain(true)
            check(started2 && frames > 0 && encoded == frames) { "Unvollständiger Export ($encoded von $frames Bildern)" }
            muxer.stop()
            if (hdr) output.verifyVideo(pfd.fileDescriptor)
            ok = !cancel.get()
            val secs = (System.nanoTime() - started) / 1e9
            msg = if (ok) "Gespeichert in Filme/Lichtwerk  ·  $frames Bilder in %.1f s  ·  ${if (output != Output.SDR) output.label else "HEVC $bits Bit"}".format(secs) else "Abgebrochen"
            Log.i(TAG, "Export: $frames Bilder ${W}x$H in %.2f s, $bits Bit, ${choice.first}".format(secs))
        } catch (x: Exception) {
            if (!cancel.get()) Log.e(TAG, "export", x)
            msg = "Export fehlgeschlagen: ${x.message}"
        } finally {
            runCatching { awaitCopy() }
            writer.shutdown()
            ax.release()
            try { muxer?.release() } catch (_: Exception) {}
            pfd?.close()
            try { enc?.stop() } catch (_: Exception) {}; enc?.release()
            ed.release(); free(*yuv)
            G.glDeleteTextures(3, intArrayOf(es.yTex, es.uvTex, es.vTex), 0)
            if (ok) Store.publish(ctx, out) else Store.discard(ctx, out)
        }
        val m = if (cancel.get() && !ok) "Abgebrochen" else msg
        val k = ok
        main.post { ui.finished(m, k, if (k) out else null) }
        if (!closed) guarded { if (dec.direct != null) seekTo(frameUs) else draw() }
    }
    // The packed frame (Y then interleaved chroma) into the encoder's planes, row by row.
    private fun copyPlanes(m: ByteBuffer, img: android.media.Image, W: Int, H: Int, bits: Int) {
        val sample = if (bits == 10) 2 else 1
        val p = img.planes
        fun rows(dst: ByteBuffer, stride: Int, from: Int, rowBytes: Int, count: Int) {
            val s = m.duplicate()
            if (stride == rowBytes) {
                s.limit(from + rowBytes * count); s.position(from)
                dst.position(0); dst.put(s)
                return
            }
            for (r in 0 until count) {
                s.limit(from + r * rowBytes + rowBytes); s.position(from + r * rowBytes)
                dst.position(r * stride); dst.put(s)
            }
        }
        rows(p[0].buffer, p[0].rowStride, 0, W * sample, H)
        if (p[1].pixelStride == 2 * sample) {
            // Semi-planar: the chroma rows go in as they are (NV12 / P010 order Cb, Cr).
            val u = p[1].buffer; val stride = p[1].rowStride
            val v = p[2].buffer
            // NV21 has Cr first: then V's buffer sees U's first byte one sample in. Probe twice against chance.
            val nv21 = run {
                val keep = u.get(0)
                u.put(0, 0x5a); val a = v.capacity() > sample && v.get(sample) == 0x5a.toByte()
                u.put(0, 0x25); val b = v.capacity() > sample && v.get(sample) == 0x25.toByte()
                u.put(0, keep); a && b
            }
            if (!nv21 && stride == W * sample) {
                val length = W * H * sample / 2
                val offset = W * H * sample
                val n = min(length, u.remaining())
                m.position(offset); m.limit(offset+n); u.put(m)
                m.limit(offset + length)
                for (q in n until length) v.put(q - sample, m.get(offset + q))
                return
            }
            val s = m.duplicate()
            for (r in 0 until H / 2) {
                val base = W * H * sample + r * W * sample
                if (!nv21) {
                    val n = min(W * sample, u.capacity() - r * stride)
                    s.limit(base + n); s.position(base); u.position(r * stride); u.put(s)
                    // U's buffer ends at the last Cb sample; the last Cr goes in through V's buffer.
                    for (q in n until W * sample) v.put(r * stride + q - sample, m.get(base + q))
                } else for (x in 0 until W / 2) for (b in 0 until sample) {
                    v.put(r * stride + x * 2 * sample + b, m.get(base + x * 2 * sample + sample + b))
                    v.put(r * stride + x * 2 * sample + sample + b, m.get(base + x * 2 * sample + b))
                }
            }
        } else {
            // Planar: split the chroma (slow path, rare on phones).
            for (r in 0 until H / 2) for (x in 0 until W / 2) for (b in 0 until sample) {
                val base = W * H * sample + r * W * sample + x * 2 * sample
                p[1].buffer.put(r * p[1].rowStride + x * p[1].pixelStride + b, m.get(base + b))
                p[2].buffer.put(r * p[2].rowStride + x * p[2].pixelStride + b, m.get(base + sample + b))
            }
        }
    }

    private fun exportPhoto(hdr: Boolean) {
        check(!hdr || android.os.Build.VERSION.SDK_INT >= 34) { "Ultra HDR benötigt Android 14." }
        val u = photoUri ?: return
        val e = view.edit.copy()
        val name = displayName(ctx, u).substringBeforeLast('.') + " – " + cat.looks[e.look].name + (if (hdr) " HDR.jpg" else ".jpg")
        main.post { ui.progress(.1f, name) }
        var ok = false; var msg: String
        val started = System.nanoTime()
        val ed = Develop(shaders, cat)
        var buf = 0; var out = 0
        val target = Store.create(ctx, name, false)
        try {
            val p = Photo.load(ctx, u, 0, maxBlock / 8)
            if (cancel.get()) throw java.util.concurrent.CancellationException()
            main.post { ui.progress(.4f, name) }
            buf = ssbo(p.pixels.capacity().toLong(), p.pixels, G.GL_STATIC_DRAW)
            out = ssbo(4L * p.w * p.h)
            val s = Source().also { it.photo = buf }
            ed.shape(p.w, p.h); ed.settings(e, p.w, p.h, 0, 0); ed.source(s, 0, 1f)
            ed.develop(s); ed.frameOut(out)
            if (cancel.get()) throw java.util.concurrent.CancellationException()
            val bmp = read(out, p.w, p.h)
            main.post { ui.progress(.8f, name) }
            try {
                if (hdr) UltraHdr.attach(bmp)
                ctx.contentResolver.openOutputStream(target)!!.use {
                    check(bmp.compress(Bitmap.CompressFormat.JPEG, 95, it)) { "JPEG konnte nicht geschrieben werden" }
                }
            } finally { bmp.recycle() }
            // Rewriting EXIF after compression can invalidate the JPEG's MPF gain map offsets.
            if (hdr) UltraHdr.verify(ctx, target) else Store.copyExif(ctx, u, target)
            if (cancel.get()) throw java.util.concurrent.CancellationException()
            ok = true
            msg = "Gespeichert in Bilder/Lichtwerk  ·  ${p.w} × ${p.h} in %.1f s".format((System.nanoTime() - started) / 1e9)
        } catch (_: java.util.concurrent.CancellationException) {
            msg = "Abgebrochen"
        } catch (x: Throwable) {
            Log.e(TAG, "photo export", x); msg = "Export fehlgeschlagen: ${x.message}"
        } finally {
            ed.release(); free(buf, out)
            if (ok) Store.publish(ctx, target) else Store.discard(ctx, target)
        }
        val m = msg; val k = ok
        main.post { ui.finished(m, k, if (k) target else null) }
        guarded { draw() }
    }
}
