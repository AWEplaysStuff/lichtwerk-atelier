package de.lichtwerk.atelier

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.max
import kotlin.math.roundToInt

// Mirrors Atelier/Color.h: the dials, their ranges and the per-file settings (Edit).
object D {
    const val Strength = 0; const val Exposure = 1; const val Contrast = 2; const val Warmth = 3
    const val Density = 4; const val Skin = 5; const val Depth = 6; const val Glow = 7; const val Dust = 8
    const val Edges = 9; const val Reference = 10; const val Shadows = 11; const val Highlights = 12
    const val TintAxis = 13; const val Shoulder = 14; const val Scatter = 15; const val HaloHue = 16
    const val HaloRadius = 17; const val HaloCut = 18; const val GrainScale = 19; const val GrainColor = 20
    const val Crisp = 21; const val ScatterRadius = 22
    // Photos (Android: the system decoder renders the RAW; these act on its linear light)
    const val RawTemp = 23; const val RawTint = 24; const val RawExposure = 25; const val RawTone = 26
    const val COUNT = 27
    const val GPU = 23  // dials the shader reads
}

class Control(val name: String, val low: Float, val high: Float, val initial: Float, val hint: String)

val controls = arrayOf(
    Control("Lookstärke", 0f, 100f, 50f, "Mischt die Farben. Effekte bleiben aktiv."),
    Control("Belichtung", -2f, 2f, 0f, "Regelt vor allem die Helligkeit der Mitten."),
    Control("Kontrast", -100f, 100f, 0f, "Spreizt helle und dunkle Bildbereiche."),
    Control("Wärme", -100f, 100f, 0f, "Links kühler, rechts wärmer."),
    Control("Farbdichte", -100f, 100f, 0f, "Links blasser, rechts kräftigere Farben."),
    Control("Hauttöne schützen", 0f, 100f, 80f, "Hält warme Hautfarben näher am Original."),
    Control("Lokaler Kontrast", 0f, 100f, 0f, "Betont Licht und Schatten im Motiv."),
    Control("Halation", 0f, 100f, 0f, "Roter Saum um helle Kanten, wie bei Kinofilm."),
    Control("Filmkorn", 0f, 100f, 0f, "Menge des Korns."),
    Control("Vignette", 0f, 100f, 0f, "Dunkelt die Bildränder ab."),
    Control("Fotoanteil", 0f, 100f, 40f, ""),
    Control("Tiefen", -100f, 100f, 0f, "Rechts hellt dunkle Flächen auf."),
    Control("Lichter", -100f, 100f, 0f, "Links dunkelt helle Flächen ab."),
    Control("Tönung", -100f, 100f, 0f, "Tönt das Bild grün oder magenta."),
    Control("Weiche Lichter", 0f, 100f, 0f, "Dämpft helle Spitzen in Schnee und Himmel."),
    Control("Lichtschein", 0f, 100f, 0f, "Streut Licht um helle Kanten."),
    Control("Rot bis Gold", 0f, 100f, 28f, "Färbt den Saum rot bis golden."),
    Control("Halationsradius", 2f, 42f, 9f, "Verbreitert den farbigen Saum."),
    Control("Lichtschwelle", 35f, 95f, 71f, "Rechts glühen nur die hellsten Kanten."),
    Control("Korngröße", .5f, 4f, 1.5f, "Vergrößert die einzelnen Körner."),
    Control("Farbiges Korn", 0f, 100f, 12f, "Fügt dem Korn Farbunterschiede hinzu."),
    Control("Schärfe", -100f, 100f, 0f, "Links weicher, rechts schärfer."),
    Control("Streuweite", 3f, 64f, 18f, "Verbreitert den warmen Lichtschein."),
    Control("Farbtemperatur", -100f, 100f, 0f, "Weißabgleich, links kühler."),
    Control("Grün bis Magenta", -100f, 100f, 0f, "Gleicht einen Grün- oder Magentastich aus."),
    Control("RAW-Belichtung", -3f, 3f, 0f, "Belichtet im linearen Licht, vor dem Look."),
    Control("Lichter retten", 0f, 100f, 0f, "Holt Zeichnung aus fast weißen Flächen zurück."),
)

fun valueText(d: Int, v: Float): String = when {
    d == D.Exposure || d == D.RawExposure -> "%+.2f EV".format(v)
    d == D.GrainScale -> "%.2f px".format(v)
    d == D.HaloRadius || d == D.ScatterRadius -> "%.0f px".format(v)
    d == D.HaloHue -> (if (v < 20) "Rot" else if (v < 40) "Rotorange" else if (v < 65) "Orange" else if (v < 85) "Goldorange" else "Gold") + " %.0f".format(v)
    d == D.Crisp && v != 0f -> (if (v < 0) "Weich" else "Scharf") + " %.0f".format(abs(v))
    d == D.Density && v != 0f -> (if (v < 0) "Blass" else "Kräftig") + " %.0f".format(abs(v))
    controls[d].low < 0 && v == 0f -> "Neutral"
    d == D.Warmth || d == D.RawTemp -> (if (v < 0) "Kühl" else "Warm") + " %.0f".format(abs(v))
    d == D.TintAxis || d == D.RawTint -> (if (v < 0) "Grün" else "Magenta") + " %.0f".format(abs(v))
    controls[d].low < 0 -> "%+.0f".format(v)
    else -> "%.0f %%".format(v)
}

class Look(val name: String, val group: String, val desc: String, val glow: Float, val grain: Float, val vignette: Float)

// looks.json + colors.bin (18 looks, 33³ RGB each), camera.bin (O-Log2, O-Log at 65³), tabs.bin (film tables)
class Catalog(ctx: Context) {
    val looks: List<Look>
    val colors: ByteBuffer
    val camera: ByteBuffer
    val tabs: ByteBuffer
    init {
        val json = JSONArray(ctx.assets.open("looks.json").bufferedReader().readText())
        looks = (0 until json.length()).map {
            val o = json.getJSONObject(it)
            Look(o.getString("name"), o.getString("group"), o.getString("desc"),
                o.optDouble("glow").toFloat(), o.optDouble("grain").toFloat(), o.optDouble("vignette").toFloat())
        }
        colors = rgbToVec4(read(ctx, "colors.bin"))
        camera = rgbToVec4(read(ctx, "camera.bin"))
        tabs = read(ctx, "tabs.bin")
    }
    private fun read(ctx: Context, name: String): ByteBuffer {
        val bytes = ctx.assets.open(name).use { it.readBytes() }
        return ByteBuffer.allocateDirect(bytes.size).order(ByteOrder.nativeOrder()).put(bytes).also { it.flip() }
    }
    // The shader reads vec4 (std430): pad each RGB triple.
    private fun rgbToVec4(b: ByteBuffer): ByteBuffer {
        val f = b.order(ByteOrder.LITTLE_ENDIAN).asFloatBuffer()
        val n = f.remaining() / 3
        val out = ByteBuffer.allocateDirect(n * 16).order(ByteOrder.nativeOrder())
        val o = out.asFloatBuffer()
        for (i in 0 until n) { o.put(f.get()); o.put(f.get()); o.put(f.get()); o.put(0f) }
        return out
    }
    fun index(name: String) = looks.indexOfFirst { it.name == name }.coerceAtLeast(0)
}

class Edit(var look: Int = 0, var mode: Int = 2) {
    val v = FloatArray(D.COUNT) { controls[it].initial }

    fun choose(id: Int, cat: Catalog) {
        look = id
        val l = cat.looks[id]
        v[D.Glow] = (l.glow * 100).roundToInt().toFloat()
        v[D.Dust] = (l.grain * 100).roundToInt().toFloat()
        v[D.Edges] = (l.vignette * 100).roundToInt().toFloat()
    }
    fun copy() = Edit(look, mode).also { v.copyInto(it.v) }
    // Image::make's "before": stock 11 without any dial.
    fun neutral() = Edit(look, mode).also { for (i in 0 until D.GPU) it.v[i] = 0f; v.copyInto(it.v, D.GPU, D.GPU, D.COUNT) }

    fun toJson(time: Double): JSONObject = JSONObject().put("look", look).put("mode", mode).put("time", time)
        .put("v", JSONArray().also { a -> v.forEach { a.put(it.toDouble()) } })

    companion object {
        fun fromJson(o: JSONObject): Pair<Edit, Double> {
            val e = Edit(o.optInt("look"), o.optInt("mode", 2))
            val a = o.optJSONArray("v")
            if (a != null) for (i in 0 until minOf(a.length(), D.COUNT)) e.v[i] = a.optDouble(i).toFloat()
            return e to o.optDouble("time", 0.0)
        }
    }
}

// film.h Params as Edit::filmSettings fills it.
class FilmParams(e: Edit) {
    val glow = .6f * e.v[D.Glow] * .01f
    val radius = e.v[D.HaloRadius]
    val hue = e.v[D.HaloHue] * .01f
    val cut = e.v[D.HaloCut] * .01f
    val dust = e.v[D.Dust] * .01f
    val color = e.v[D.GrainColor] * .01f
    val size = e.v[D.GrainScale]
    val edge = max(0f, e.v[D.Crisp]) * .01f
    val soft = max(0f, -e.v[D.Crisp]) * .005f
    val chroma = .88f
}
