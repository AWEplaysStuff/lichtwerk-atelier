package de.lichtwerk.atelier

import android.content.Context
import android.opengl.EGL14
import android.opengl.EGLConfig
import android.opengl.EGLContext
import android.opengl.EGLDisplay
import android.opengl.EGLExt
import android.opengl.EGLSurface
import android.opengl.GLES31 as G
import android.util.Log
import android.view.Surface
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.ceil
import kotlin.math.exp
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

const val TAG = "Lichtwerk"

// One GLES 3.1 context. Everything GPU happens on the thread that made it current.
class Egl(hdrTypes: IntArray) {
    // EGL_EXT_gl_colorspace_bt2020_hlg / _pq. Only use a transfer the display supports.
    enum class Range(val colorSpace: Int) { HLG(0x3540), PQ(0x3340), SDR(0) }
    private val ranges: List<Range>
    var range = Range.SDR
        private set
    val display: EGLDisplay = EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY)
    val config: EGLConfig
    val context: EGLContext
    private val pbuffer: EGLSurface
    init {
        val v = IntArray(2)
        check(EGL14.eglInitialize(display, v, 0, v, 1)) { "EGL" }
        val ext = EGL14.eglQueryString(display, EGL14.EGL_EXTENSIONS).orEmpty().split(' ')
        val supported = buildList {
            if (android.view.Display.HdrCapabilities.HDR_TYPE_HLG in hdrTypes &&
                "EGL_EXT_gl_colorspace_bt2020_hlg" in ext) add(Range.HLG)
            if (android.view.Display.HdrCapabilities.HDR_TYPE_HDR10 in hdrTypes &&
                "EGL_EXT_gl_colorspace_bt2020_pq" in ext) add(Range.PQ)
        }
        fun choose(bits: Int, alpha: Int): EGLConfig? {
            val attrs = intArrayOf(EGL14.EGL_RED_SIZE,bits,EGL14.EGL_GREEN_SIZE,bits,EGL14.EGL_BLUE_SIZE,bits,
                EGL14.EGL_ALPHA_SIZE,alpha,EGL14.EGL_RENDERABLE_TYPE,EGLExt.EGL_OPENGL_ES3_BIT_KHR,
                EGL14.EGL_SURFACE_TYPE,EGL14.EGL_WINDOW_BIT or EGL14.EGL_PBUFFER_BIT,EGL14.EGL_NONE)
            val configs = arrayOfNulls<EGLConfig>(1); val n = IntArray(1)
            return if (EGL14.eglChooseConfig(display,attrs,0,configs,0,1,n,0) && n[0]>0) configs[0] else null
        }
        val ten = if (supported.isNotEmpty()) choose(10,2) else null
        ranges = (if (ten != null) supported else emptyList()) + Range.SDR
        config = ten ?: checkNotNull(choose(8,8)) { "EGL config" }
        context = EGL14.eglCreateContext(display, config, EGL14.EGL_NO_CONTEXT, intArrayOf(EGL14.EGL_CONTEXT_CLIENT_VERSION, 3, EGL14.EGL_NONE), 0)
        check(context != EGL14.EGL_NO_CONTEXT) { "GLES 3 context" }
        pbuffer = EGL14.eglCreatePbufferSurface(display, config, intArrayOf(EGL14.EGL_WIDTH, 1, EGL14.EGL_HEIGHT, 1, EGL14.EGL_NONE), 0)
        current(pbuffer)
    }
    fun close() {
        EGL14.eglMakeCurrent(display, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_SURFACE, EGL14.EGL_NO_CONTEXT)
        EGL14.eglDestroySurface(display, pbuffer)
        EGL14.eglDestroyContext(display, context)
        EGL14.eglReleaseThread()
        EGL14.eglTerminate(display)
    }
    fun window(s: Surface): EGLSurface {
        for (candidate in ranges) {
            val attrs = if (candidate == Range.SDR) intArrayOf(EGL14.EGL_NONE)
                else intArrayOf(0x309D, candidate.colorSpace, EGL14.EGL_NONE) // EGL_GL_COLORSPACE_KHR
            val win = EGL14.eglCreateWindowSurface(display, config, s, attrs, 0)
            if (win == EGL14.EGL_NO_SURFACE) continue
            if (current(win)) {
                range = candidate
                Log.i(TAG, "Vorschau: $candidate")
                return win
            }
            EGL14.eglDestroySurface(display, win)
        }
        error("Vorschaufläche nicht verfügbar")
    }
    fun current(s: EGLSurface? = null) = EGL14.eglMakeCurrent(display, s ?: pbuffer, s ?: pbuffer, context)
    fun swap(s: EGLSurface) = EGL14.eglSwapBuffers(display, s)
    fun release(s: EGLSurface) { current(); EGL14.eglDestroySurface(display, s) }
}

class Program(val id: Int) {
    private val locations = HashMap<String, Int>()
    fun use() = G.glUseProgram(id)
    fun loc(name: String) = locations.getOrPut(name) { G.glGetUniformLocation(id, name) }
}

class Shaders(ctx: Context) {
    private val source = ctx.assets.open("develop.comp").bufferedReader().readText()
    private val cache = HashMap<String, Program>()
    fun get(kernel: String, defines: String = ""): Program = cache.getOrPut(kernel + defines) {
        val code = "#version 310 es\n#define K_$kernel\n$defines\n$source"
        val s = G.glCreateShader(G.GL_COMPUTE_SHADER)
        G.glShaderSource(s, code); G.glCompileShader(s)
        val ok = IntArray(1); G.glGetShaderiv(s, G.GL_COMPILE_STATUS, ok, 0)
        if (ok[0] == 0) error("Shader $kernel: ${G.glGetShaderInfoLog(s)}")
        val p = G.glCreateProgram(); G.glAttachShader(p, s); G.glLinkProgram(p)
        G.glGetProgramiv(p, G.GL_LINK_STATUS, ok, 0)
        if (ok[0] == 0) error("Link $kernel: ${G.glGetProgramInfoLog(p)}")
        G.glDeleteShader(s)
        Program(p)
    }
}

fun ssbo(bytes: Long, data: ByteBuffer? = null, usage: Int = G.GL_DYNAMIC_COPY): Int {
    val id = IntArray(1); G.glGenBuffers(1, id, 0)
    G.glBindBuffer(G.GL_SHADER_STORAGE_BUFFER, id[0])
    G.glBufferData(G.GL_SHADER_STORAGE_BUFFER, max(16L, bytes).toInt(), data, usage)
    check(G.glGetError() == G.GL_NO_ERROR) { "GPU-Speicher nicht verfügbar (${bytes shr 20} MB)" }
    return id[0]
}
fun free(vararg ids: Int) { val a = ids.filter { it != 0 }.toIntArray(); if (a.isNotEmpty()) G.glDeleteBuffers(a.size, a, 0) }

// Layout of ParamBlock in develop.comp (std430: every field 4 bytes, arrays packed).
object P {
    private var n = 0
    private fun f(count: Int = 1) = n.also { n += count }
    val w = f(); val h = f(); val swap = f(); val flipX = f(); val flipY = f(); val full = f(); val mode = f(); val time = f()
    val kr = f(); val kb = f(); val v = f(23)
    val fit = f(); val src = f(5); val dst = f(5); val r3 = f(3); val b3 = f(3); val saturation = f()
    val film = f(); val halo = f(); val crisp = f(); val dust = f(); val bloom = f()
    val thr = f(); val fr = f(); val fg = f(); val fb = f(); val edge = f(); val soft = f(); val grain = f(); val cell = f()
    val mono = f(); val chroma = f(); val norm = f()
    val seed = f(); val bloomStrength = f(); val shoulder = f(); val grey = f(); val fromX = f(); val line = f()
    val depth = f(); val gw = f(); val gh = f(); val step = f(); val amount = f(); val relief = f(); val atmosphere = f()
    val hdrTransfer = f(); val hdrOutput = f()
    val fw = f(); val fh = f(); val ox = f(); val oy = f(); val scale = f()
    val sw = f(); val sh = f(); val bits = f(); val planar = f(); val swapUV = f(); val nv12 = f()
    val gainR = f(); val gainG = f(); val gainB = f(); val knee = f()
    val size = n
}

// What the grade kernel reads: decoder planes as integer textures, or a photo in linear light.
class Source {
    var external: ExternalFrames? = null
    var yTex = 0; var uvTex = 0; var vTex = 0
    var hdrTransfer = 0
    var bits = 10; var planar = false; var full = false; var kr = .2126f; var kb = .0722f
    var rot = 0              // clockwise degrees to show upright
    var w = 0; var h = 0     // coded size (before rotation)
    var photo = 0            // SSBO of oriented linear RGBA halves (photos)
    val ow get() = if (rot % 180 != 0) h else w
    val oh get() = if (rot % 180 != 0) w else h
}

// Develop.h for GLES: one set of buffers per output size, the same passes in the same order.
class Develop(private val sh: Shaders, private val cat: Catalog) {
    private val params = ByteBuffer.allocateDirect(P.size * 4).order(ByteOrder.nativeOrder())
    private val pf = params.asFloatBuffer(); private val pi = params.asIntBuffer()
    private var paramBuf = ssbo(P.size * 4L)
    private var camera = 0
    private var cameraId = -1
    private val tabs = ssbo(cat.tabs.capacity().toLong(), cat.tabs, G.GL_STATIC_DRAW)
    private var look = 0; private var lookId = -1
    private var img = 0; private var light = 0; private var turned = 0; private var grid = 0
    var w = 0; var h = 0; private set
    private var gw = 0; private var gh = 0
    private var kHalo = FloatArray(4); private var kBloom = FloatArray(4)
    private var film = false; private var halo = false; private var crisp = false; private var bloom = false; private var depth = false
    private var dummy = 0

    private fun seti(at: Int, x: Int) = pi.put(at, x)
    private fun setf(at: Int, x: Float) = pf.put(at, x)
    private fun decay(r: Float) = exp(-1f / max(.5f, r))

    // shape + derive: buffers for a w x h window of a fw x fh frame.
    fun shape(w: Int, h: Int) {
        if (w == this.w && h == this.h) return
        free(img, light, turned)
        this.w = w; this.h = h
        img = ssbo(8L * w * h); light = ssbo(8L * w * h); turned = ssbo(8L * w * h)
    }

    // apply + derive for one frame. fw x fh is the whole frame in output pixels.
    fun settings(e: Edit, fw: Int, fh: Int, ox: Int, oy: Int) {
        if (camera == 0 || (e.mode != 2 && e.mode != cameraId)) {
            free(camera)
            val vol = 65 * 65 * 65 * 16
            cameraId = if (e.mode == 2) -1 else e.mode
            camera = if (cameraId < 0) ssbo(16) else {
                val slice = cat.camera.duplicate()
                slice.position(cameraId * vol); slice.limit((cameraId + 1) * vol)
                ssbo(vol.toLong(), slice.slice(), G.GL_STATIC_DRAW)
            }
        }
        if (lookId != e.look) {
            free(look); lookId = e.look
            val vol = 33 * 33 * 33 * 16
            val slice = cat.colors.duplicate().order(ByteOrder.nativeOrder()); slice.position(e.look * vol); slice.limit((e.look + 1) * vol)
            look = ssbo(vol.toLong(), slice.slice(), G.GL_STATIC_DRAW)
        }
        params.clear()
        seti(P.w, w); seti(P.h, h); seti(P.mode, e.mode)
        for (i in 0 until D.GPU) setf(P.v + i, e.v[i])
        seti(P.fit, 0)
        seti(P.fw, fw); seti(P.fh, fh); seti(P.ox, ox); seti(P.oy, oy)
        val fp = FilmParams(e)
        val sc = fh / 1080f
        halo = fp.glow > 0; crisp = fp.soft > 0 || fp.edge > 0
        val dust = fp.dust > 0
        film = halo || crisp || dust
        seti(P.halo, b(halo)); seti(P.crisp, b(crisp)); seti(P.dust, b(dust)); seti(P.film, b(film))
        setf(P.thr, toScene(fp.cut)); setf(P.fr, 1.1f * fp.glow)
        setf(P.fg, (.12f + .5f * fp.hue) * fp.chroma + (1 - fp.chroma)); setf(P.fb, 1 - fp.chroma)
        setf(P.edge, fp.edge); setf(P.soft, fp.soft); setf(P.grain, fp.dust)
        setf(P.cell, max(fp.size * sc, .5f))
        val mono = 1 - fp.color; setf(P.mono, mono); setf(P.chroma, fp.color)
        setf(P.norm, 1 / sqrt(mono * mono + fp.color * fp.color + 1e-6f))
        val r = max(fp.radius * sc, .5f)
        kHalo = floatArrayOf(decay(r), decay(3.2f * r), decay(.8f * r), decay(1.2f * sc))
        bloom = e.v[D.Scatter] > 0
        seti(P.bloom, b(bloom)); setf(P.bloomStrength, e.v[D.Scatter] * .01f)
        val s = e.v[D.ScatterRadius] / 18f
        kBloom = floatArrayOf(decay(fh * .012f * s), decay(fh * .05f * s), .5f, .5f)
        setf(P.shoulder, e.v[D.Shoulder] * .01f)
        depth = e.v[D.Depth] > 0
        seti(P.depth, b(depth)); setf(P.amount, e.v[D.Depth] * .01f)
        setf(P.relief, .66f); setf(P.atmosphere, .028f)  // develop::stocks[0], Winterwald
        val step = max(1, fh / 180)
        val ngw = (w + step - 1) / step; val ngh = (h + step - 1) / step
        seti(P.step, step); seti(P.gw, ngw); seti(P.gh, ngh)
        if (ngw != gw || ngh != gh || grid == 0) { free(grid); gw = ngw; gh = ngh; grid = ssbo(16L * gw * gh) }
        // photo development (gradeRGB)
        val ev = Math.pow(2.0, e.v[D.RawExposure].toDouble()).toFloat()
        val t = e.v[D.RawTemp] * .01f; val tint = e.v[D.RawTint] * .01f
        var gr = Math.pow(2.0, .45 * t).toFloat(); var gb = Math.pow(2.0, -.45 * t).toFloat(); var gg = Math.pow(2.0, -.3 * tint).toFloat()
        val y = .2126f * gr + .7152f * gg + .0722f * gb
        gr /= y; gg /= y; gb /= y
        setf(P.gainR, gr * ev); setf(P.gainG, gg * ev); setf(P.gainB, gb * ev)
        setf(P.knee, 1 - .45f * e.v[D.RawTone] * .01f)
        seti(P.grey, 0); seti(P.fromX, 0); setf(P.line, 0f); setf(P.scale, 1f)
    }
    private fun b(x: Boolean) = if (x) 1 else 0
    // film.h toScene: the same table lookup as the shader
    private val sc = cat.tabs.duplicate().order(ByteOrder.nativeOrder()).asFloatBuffer()
    private fun toScene(d: Float): Float {
        val x = d.coerceIn(0f, 1f) * 4096; val i = x.toInt()
        return if (i >= 4096) sc.get(4096) else sc.get(i) + (sc.get(i + 1) - sc.get(i)) * (x - i)
    }

    fun source(s: Source, time: Int, scale: Float) {
        seti(P.swap, b(s.rot % 180 != 0))
        // Develop.h setup: rotation as flips of the coded frame, read through the swap.
        seti(P.flipX, b(s.rot == 90 || s.rot == 180)); seti(P.flipY, b(s.rot == 180 || s.rot == 270))
        seti(P.hdrTransfer, if (s.photo == 0) s.hdrTransfer else 0)
        seti(P.full, b(s.full)); setf(P.kr, s.kr); setf(P.kb, s.kb)
        seti(P.sw, s.ow); seti(P.sh, s.oh); seti(P.bits, s.bits); seti(P.planar, b(s.planar)); seti(P.swapUV, 0)
        setf(P.scale, scale)
        seti(P.time, time); seti(P.seed, time * 3 + 1)
    }
    fun view(grey: Boolean, fromX: Int, line: Float, range: Egl.Range, photo: Boolean) {
        seti(P.grey, b(grey)); seti(P.fromX, fromX); setf(P.line, line)
        seti(P.hdrOutput, when (range) {
            Egl.Range.SDR -> 0
            Egl.Range.HLG -> if (photo) 5 else 4
            Egl.Range.PQ -> if (photo) 7 else 6
        })
    }
    fun encoderLayout(bits: Int, output: Output) { seti(P.nv12, bits); seti(P.hdrOutput, output.hdrMode) }

    private fun upload() {
        G.glBindBuffer(G.GL_SHADER_STORAGE_BUFFER, paramBuf)
        params.position(0)
        G.glBufferSubData(G.GL_SHADER_STORAGE_BUFFER, 0, P.size * 4, params)
        G.glBindBufferBase(G.GL_SHADER_STORAGE_BUFFER, 0, paramBuf)
    }
    private fun bind(i: Int, buf: Int) = G.glBindBufferBase(G.GL_SHADER_STORAGE_BUFFER, i, buf)
    private fun barrier() = G.glMemoryBarrier(G.GL_SHADER_STORAGE_BARRIER_BIT)
    private fun run(kernel: String, x: Int, y: Int) {
        sh.get(kernel).use()
        G.glDispatchCompute((x + 15) / 16, (y + 15) / 16, 1)
        barrier()
    }
    private fun lineProgram(n: Int, floats: Boolean): Program {
        var l = 4
        while (ceil(n / l.toFloat()) > 256) l *= 2
        return sh.get("blur", "#define L $l\n" + if (floats) "#define BLUR_FLOAT\n" else "")
    }
    private fun lines(data: Int, floats: Boolean, n: Int, step: Int, lineStep: Int, count: Int, k: FloatArray) {
        val p = lineProgram(n, floats); p.use()
        bind(1, data)
        G.glUniform4ui(p.loc("shape"), n, step, lineStep, count)
        G.glUniform4f(p.loc("k"), k[0], k[1], k[2], k[3])
        G.glDispatchCompute(count, 1, 1)
        barrier()
    }
    // Columns first on the transposed copy, then rows (as in Develop.h).
    private fun blur(b: Int, k: FloatArray) {
        fun turn(from: Int, to: Int, x: Int, y: Int) {
            val p = sh.get("transpose"); p.use()
            bind(1, from); bind(2, to)
            G.glUniform2ui(p.loc("size"), x, y)
            G.glDispatchCompute((x + 15) / 16, (y + 15) / 16, 1)
            barrier()
        }
        turn(b, turned, w, h)
        lines(turned, false, h, 1, h, w, k)
        turn(turned, b, h, w)
        lines(b, false, w, 1, w, h, k)
    }

    // Everything up to the output kernel. Inputs: decoder textures or a photo buffer.
    fun develop(s: Source) {
        upload()
        bind(1, camera); bind(2, look); bind(3, img); bind(4, light); bind(5, tabs)
        if (s.photo != 0) {
            bind(6, s.photo)
            run("gradeRGB", w, h)
        } else if (s.external != null) {
            val p = sh.get("grade", EXTERNAL); p.use()
            s.external!!.bind(p)
            G.glDispatchCompute((w + 15) / 16, (h + 15) / 16, 1)
            barrier()
        } else {
            val p = sh.get("grade"); p.use()
            if (dummy == 0) dummy = Planes.texture(G.GL_R8UI, 1, 1)
            for ((unit, tex) in listOf(s.yTex, s.uvTex, if (s.planar) s.vTex else dummy).withIndex()) {
                G.glActiveTexture(G.GL_TEXTURE0 + unit); G.glBindTexture(G.GL_TEXTURE_2D, tex)
            }
            G.glUniform1i(p.loc("Yt"), 0); G.glUniform1i(p.loc("UVt"), 1); G.glUniform1i(p.loc("Vt"), 2)
            G.glDispatchCompute((w + 15) / 16, (h + 15) / 16, 1)
            barrier()
        }
        if (depth) {
            bind(3, img); bind(6, grid)
            run("gridMoments", gw, gh)
            fun pass(k: FloatArray) {
                lines(grid, true, gw, 1, gw, gh, k)
                lines(grid, true, gh, gw, 1, gw, k)
            }
            val H = gh.toFloat()
            pass(floatArrayOf(decay(H * .005f), decay(H * .005f), decay(H * .0304f), 0f))
            pass(floatArrayOf(0f, decay(H * .030f), 0f, 0f))
            run("gridHaze", gw, gh)
            pass(floatArrayOf(0f, 0f, 0f, decay(H * .08f)))
            bind(6, grid)
            run("localContrast", w, h)
        }
        bind(3, img); bind(4, light)
        if (bloom) {
            run("bloomSource", w, h)
            blur(light, kBloom)
            bind(3, img); bind(4, light)
            run("bloomApply", w, h)
        }
        if (film) {
            if (bloom || depth) run("scene", w, h)
            if (halo || crisp) blur(light, kHalo)
        }
        bind(0, paramBuf); bind(3, img); bind(4, light); bind(5, tabs)
    }

    // Output kernels, after develop().
    fun show(view: Int) {
        G.glBindImageTexture(0, view, 0, false, 0, G.GL_WRITE_ONLY, G.GL_RGBA16F)
        run("show", w, h)
        G.glMemoryBarrier(G.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT or G.GL_TEXTURE_FETCH_BARRIER_BIT)
    }
    fun finish(out: Int, bits: Int, width: Int, height: Int) { bind(7, out); run("finish", if (bits == 8) width / 4 else width / 2, height / 2) }
    fun frameOut(out: Int) { bind(7, out); run("frameOut", w, h) }
    // Neutral render for split and "Neutral" share the buffers: call develop() again with other settings.

    fun release() { if (dummy != 0) G.glDeleteTextures(1, intArrayOf(dummy), 0); free(paramBuf, camera, tabs, look, img, light, turned, grid); paramBuf = 0 }
}

