package com.phnompenh.drive.gl

import com.phnompenh.drive.engine.Game
import com.phnompenh.drive.engine.clampf
import java.util.Locale
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.sin

data class HudState(
    var steer: Float = 0f,
    var throttle: Float = 0f,
    var brake: Float = 0f,
    var gasHeld: Boolean = false,
    var brakeHeld: Boolean = false,
    var handbrakeHeld: Boolean = false,
    var minimapRange: Float = 300f,
    var fullMap: Boolean = false,
    var fullMapCenterX: Float = 0f,
    var fullMapCenterZ: Float = 0f,
    var fullMapRange: Float = 1600f
)

private class MapPoi(
    val lat: Double,
    val lon: Double,
    val name: String,
    val r: Float,
    val g: Float,
    val b: Float
)

private class MapZoneLbl(
    val wx: Float,
    val wz: Float,
    val name: String,
    val water: Boolean
)

internal object HudAndMapBuilder {
    private val kFont3x5 = arrayOf(
        intArrayOf(2, 5, 7, 5, 5), intArrayOf(3, 5, 3, 5, 3), intArrayOf(6, 1, 1, 1, 6),
        intArrayOf(3, 5, 5, 5, 3), intArrayOf(7, 1, 3, 1, 7), intArrayOf(7, 1, 3, 1, 1),
        intArrayOf(6, 1, 5, 5, 6), intArrayOf(5, 5, 7, 5, 5), intArrayOf(7, 2, 2, 2, 7),
        intArrayOf(4, 4, 4, 5, 2), intArrayOf(5, 5, 3, 5, 5), intArrayOf(1, 1, 1, 1, 7),
        intArrayOf(5, 7, 7, 5, 5), intArrayOf(5, 3, 7, 2, 5), intArrayOf(2, 5, 5, 5, 2),
        intArrayOf(3, 5, 3, 1, 1), intArrayOf(2, 5, 5, 3, 6), intArrayOf(3, 5, 3, 5, 5),
        intArrayOf(6, 1, 2, 4, 3), intArrayOf(7, 2, 2, 2, 2), intArrayOf(5, 5, 5, 5, 7),
        intArrayOf(5, 5, 5, 5, 2), intArrayOf(5, 5, 7, 7, 5), intArrayOf(5, 5, 2, 5, 5),
        intArrayOf(5, 5, 2, 2, 2), intArrayOf(7, 4, 2, 1, 7), intArrayOf(4, 4, 2, 1, 1),
        intArrayOf(0, 0, 7, 0, 0), intArrayOf(0, 0, 0, 0, 2), intArrayOf(0, 2, 0, 2, 0),
        intArrayOf(0, 0, 0, 0, 0), intArrayOf(2, 3, 2, 2, 7), intArrayOf(3, 4, 2, 1, 7),
        intArrayOf(3, 4, 2, 4, 3), intArrayOf(5, 5, 7, 4, 4), intArrayOf(7, 1, 3, 4, 3),
        intArrayOf(6, 1, 7, 5, 7), intArrayOf(7, 4, 2, 2, 2), intArrayOf(7, 5, 7, 5, 7),
        intArrayOf(7, 5, 7, 4, 3), intArrayOf(7, 5, 5, 5, 7)
    )
    private const val kFontChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZ/-.: 1234567890"
    private val kSeg = intArrayOf(0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F)

    private val kMapPois = arrayOf(
        MapPoi(11.5564, 104.9282, "INDEPENDENCE MONUMENT", 0.98f, 0.58f, 0.12f),
        MapPoi(11.5637, 104.9313, "ROYAL PALACE", 0.98f, 0.82f, 0.24f),
        MapPoi(11.5761, 104.9231, "WAT PHNOM", 0.96f, 0.72f, 0.28f),
        MapPoi(11.5696, 104.9212, "CENTRAL MARKET", 0.95f, 0.52f, 0.30f),
        MapPoi(11.5586, 104.9122, "OLYMPIC STADIUM", 0.32f, 0.88f, 0.52f),
        MapPoi(11.5734, 104.9189, "VATTANAC CAPITAL", 0.32f, 0.82f, 0.98f),
        MapPoi(11.5658, 104.9291, "NATIONAL MUSEUM", 0.92f, 0.44f, 0.28f),
        MapPoi(11.5553, 104.9377, "NAGAWORLD", 0.96f, 0.78f, 0.26f),
        MapPoi(11.5475, 104.9328, "AEON MALL 1", 0.92f, 0.36f, 0.70f),
        MapPoi(11.5535, 104.9435, "KOH PICH", 0.30f, 0.92f, 0.80f),
        MapPoi(11.5880, 104.8975, "MOUNTAIN ZONE (HIGHLANDS)", 0.46f, 0.90f, 0.42f)
    )

    private val kMapZones = arrayOf(
        MapZoneLbl(-200f, -1350f, "DAUN PENH", false),
        MapZoneLbl(150f, 750f, "BKK 1", false),
        MapZoneLbl(-1900f, -850f, "TOUL KORK", false),
        MapZoneLbl(-200f, 1750f, "TOUL TOM POUNG", false),
        MapZoneLbl(1150f, -1200f, "TONLE SAP RIVER", true),
        MapZoneLbl(1850f, 200f, "MEKONG RIVER", true)
    )

    private fun glyphIndex(ch: Char): Int {
        val c = if (ch in 'a'..'z') (ch.code - 'a'.code + 'A'.code).toChar() else ch
        return kFontChars.indexOf(c)
    }

    fun buildHud(
        game: Game,
        hud: HudState,
        ax: Float,
        width: Int,
        height: Int,
        outVerts: FloatVec,
        tmpXZ: FloatArray
    ) {
        outVerts.clear()

        fun quadN(x: Float, y: Float, w: Float, h: Float, r: Float, g: Float, b: Float, a: Float) {
            val x1 = x + w; val y1 = y + h
            outVerts.push6(x, y, r, g, b, a)
            outVerts.push6(x1, y, r, g, b, a)
            outVerts.push6(x1, y1, r, g, b, a)
            outVerts.push6(x, y, r, g, b, a)
            outVerts.push6(x1, y1, r, g, b, a)
            outVerts.push6(x, y1, r, g, b, a)
        }

        fun tri(x0: Float, y0: Float, x1: Float, y1: Float, x2: Float, y2: Float, r: Float, g: Float, b: Float, a: Float) {
            outVerts.push6(x0 / ax, y0, r, g, b, a)
            outVerts.push6(x1 / ax, y1, r, g, b, a)
            outVerts.push6(x2 / ax, y2, r, g, b, a)
        }

        fun quad(x: Float, y: Float, w: Float, h: Float, r: Float, g: Float, b: Float, a: Float) {
            quadN(x / ax, y, w / ax, h, r, g, b, a)
        }

        fun disc(cx: Float, cy: Float, rad: Float, r: Float, g: Float, b: Float, a: Float, seg: Int = 20) {
            for (i in 0 until seg) {
                val t0 = 6.2831853f * i / seg
                val t1 = 6.2831853f * (i + 1) / seg
                tri(cx, cy, cx + cos(t0) * rad, cy + sin(t0) * rad, cx + cos(t1) * rad, cy + sin(t1) * rad, r, g, b, a)
            }
        }

        fun lineSeg(x0: Float, y0: Float, x1: Float, y1: Float, halfW: Float, r: Float, g: Float, b: Float, a: Float) {
            val dx = x1 - x0
            val dy = y1 - y0
            val len = hypot(dx, dy)
            if (len < 1e-4f) return
            val nx = -dy / len * halfW
            val ny = dx / len * halfW
            tri(x0 + nx, y0 + ny, x0 - nx, y0 - ny, x1 - nx, y1 - ny, r, g, b, a)
            tri(x0 + nx, y0 + ny, x1 - nx, y1 - ny, x1 + nx, y1 + ny, r, g, b, a)
        }

        fun arc(cx: Float, cy: Float, r0: Float, r1: Float, a0: Float, a1: Float, r: Float, g: Float, b: Float, a: Float) {
            val seg = 40
            for (i in 0 until seg) {
                val t0 = a0 + (a1 - a0) * i / seg
                val t1 = a0 + (a1 - a0) * (i + 1) / seg
                val c0 = cos(t0); val s0 = sin(t0)
                val c1 = cos(t1); val s1 = sin(t1)
                val xi0 = cx + c0 * r0; val yi0 = cy + s0 * r0
                val xo0 = cx + c0 * r1; val yo0 = cy + s0 * r1
                val xi1 = cx + c1 * r0; val yi1 = cy + s1 * r0
                val xo1 = cx + c1 * r1; val yo1 = cy + s1 * r1
                tri(xi0, yi0, xo0, yo0, xo1, yo1, r, g, b, a)
                tri(xi0, yi0, xo1, yo1, xi1, yi1, r, g, b, a)
            }
        }

        fun star(cx: Float, cy: Float, rad: Float, r: Float, g: Float, b: Float, a: Float) {
            val sx = FloatArray(10)
            val sy = FloatArray(10)
            for (i in 0 until 10) {
                val ang = 1.5707963f + 6.2831853f * i / 10f
                val rr = if ((i and 1) != 0) rad * 0.44f else rad
                sx[i] = cx + cos(ang) * rr
                sy[i] = cy + sin(ang) * rr
            }
            for (i in 0 until 10) {
                val j = (i + 1) % 10
                tri(cx, cy, sx[i], sy[i], sx[j], sy[j], r, g, b, a)
            }
        }

        fun text(s: String, startX: Float, y: Float, px: Float, r: Float, g: Float, b: Float, a: Float) {
            var x = startX
            for (idx in s.indices) {
                val gi = glyphIndex(s[idx])
                if (gi < 0) {
                    x += px * 4f
                    continue
                }
                val glyph = kFont3x5[gi]
                for (row in 0 until 5) {
                    val bits = glyph[row]
                    for (col in 0 until 3) {
                        if ((bits and (1 shl col)) != 0) {
                            quad(x + col * px, y + (4 - row) * px, px * 0.86f, px * 0.86f, r, g, b, a)
                        }
                    }
                }
                x += px * 4f
            }
        }

        fun textWidth(s: String, px: Float): Float = s.length * px * 4f

        fun seg(digit: Int, x: Float, y: Float, w: Float, h: Float, cr: Float, cg: Float, cb: Float, ca: Float) {
            val sg = kSeg[digit % 10]
            val t = w * 0.20f
            if ((sg and 0x01) != 0) quad(x + t, y + h - t, w - 2 * t, t, cr, cg, cb, ca)
            if ((sg and 0x02) != 0) quad(x + w - t, y + h * 0.5f, t, h * 0.5f - t, cr, cg, cb, ca)
            if ((sg and 0x04) != 0) quad(x + w - t, y, t, h * 0.5f - t, cr, cg, cb, ca)
            if ((sg and 0x08) != 0) quad(x + t, y, w - 2 * t, t, cr, cg, cb, ca)
            if ((sg and 0x10) != 0) quad(x, y, t, h * 0.5f - t, cr, cg, cb, ca)
            if ((sg and 0x20) != 0) quad(x, y + h * 0.5f, t, h * 0.5f - t, cr, cg, cb, ca)
            if ((sg and 0x40) != 0) quad(x + t, y + h * 0.5f - t * 0.5f, w - 2 * t, t, cr, cg, cb, ca)
        }

        fun panel(x: Float, y: Float, w: Float, h: Float, cr: Float, cg: Float, cb: Float, ca: Float) {
            quad(x, y, w, h, cr, cg, cb, ca)
            disc(x + h * 0.5f, y + h * 0.5f, h * 0.5f, cr, cg, cb, ca, 10)
            disc(x + w - h * 0.5f, y + h * 0.5f, h * 0.5f, cr, cg, cb, ca, 10)
        }

        if (hud.fullMap) {
            val rZ = hud.fullMapRange
            fun worldToHudX(wx: Float) = (wx - hud.fullMapCenterX) / rZ
            fun worldToHudY(wz: Float) = -(wz - hud.fullMapCenterZ) / rZ

            for (poi in kMapPois) {
                game.worldFromLatLon(poi.lat, poi.lon, tmpXZ)
                val mx = worldToHudX(tmpXZ[0])
                val my = worldToHudY(tmpXZ[1])
                if (abs(mx) < ax - 0.08f && abs(my) < 0.88f) {
                    disc(mx, my, 0.024f, poi.r, poi.g, poi.b, 0.98f, 14)
                    disc(mx, my, 0.010f, 1f, 1f, 1f, 0.98f, 10)
                    val lw = textWidth(poi.name, 0.0046f)
                    panel(mx - lw * 0.5f - 0.016f, my + 0.032f, lw + 0.032f, 0.038f, 0.04f, 0.05f, 0.08f, 0.86f)
                    text(poi.name, mx - lw * 0.5f, my + 0.043f, 0.0046f, poi.r, poi.g, poi.b, 0.98f)
                }
            }
            for (z in kMapZones) {
                val mx = worldToHudX(z.wx)
                val my = worldToHudY(z.wz)
                if (abs(mx) < ax - 0.10f && abs(my) < 0.88f) {
                    val lw = textWidth(z.name, 0.0052f)
                    text(
                        z.name, mx - lw * 0.5f, my, 0.0052f,
                        if (z.water) 0.52f else 0.82f,
                        if (z.water) 0.84f else 0.86f,
                        if (z.water) 1f else 0.92f, 0.72f
                    )
                }
            }
            if (game.onFoot) {
                val cx = worldToHudX(game.carX)
                val cy = worldToHudY(game.carZ)
                if (abs(cx) < ax && abs(cy) < 1f) {
                    disc(cx, cy, 0.024f, 0.25f, 0.85f, 0.98f, 0.98f, 14)
                }
            }
            run {
                val pxh = worldToHudX(game.px)
                val pyh = worldToHudY(game.pz)
                if (abs(pxh) < ax && abs(pyh) < 1f) {
                    val mh = 0.046f
                    val s = sin(game.heading); val c = cos(game.heading)
                    val x0 = pxh + mh * s; val y0 = pyh - mh * c
                    val x1 = pxh - (-mh * 0.62f) * c + (-mh * 0.72f) * s
                    val y1 = pyh - (-mh * 0.62f) * s - (-mh * 0.72f) * c
                    val x2 = pxh - (mh * 0.62f) * c + (-mh * 0.72f) * s
                    val y2 = pyh - (mh * 0.62f) * s - (-mh * 0.72f) * c
                    tri(x0, y0, x1, y1, x2, y2, 1f, 0.92f, 0.18f, 1f)
                }
            }

            run {
                val ttl = "PHNOM PENH MAP"
                val tw = textWidth(ttl, 0.0085f)
                panel(-ax + 0.05f, 0.80f, tw + 0.10f, 0.11f, 0.04f, 0.06f, 0.10f, 0.90f)
                text(ttl, -ax + 0.10f, 0.835f, 0.0085f, 0.45f, 0.88f, 0.98f, 1f)
            }
            run {
                val bw = 0.23f; val bh = 0.11f; val bx = ax - 0.05f - bw; val by = 0.80f
                panel(bx, by, bw, bh, 0.78f, 0.16f, 0.18f, 0.94f)
                val cw = textWidth("CLOSE", 0.0080f)
                text("CLOSE", bx + (bw - cw) * 0.5f, by + 0.035f, 0.0080f, 1f, 1f, 1f, 1f)
            }
            run {
                val zx = ax - 0.14f; val zPlusY = -0.48f; val zMinusY = -0.74f; val zr = 0.095f
                disc(zx, zPlusY, zr, 0.06f, 0.08f, 0.12f, 0.92f, 20)
                arc(zx, zPlusY, zr * 0.88f, zr, 0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.90f)
                quad(zx - 0.045f, zPlusY - 0.010f, 0.090f, 0.020f, 1f, 1f, 1f, 0.98f)
                quad(zx - 0.010f, zPlusY - 0.045f, 0.020f, 0.090f, 1f, 1f, 1f, 0.98f)

                disc(zx, zMinusY, zr, 0.06f, 0.08f, 0.12f, 0.92f, 20)
                arc(zx, zMinusY, zr * 0.88f, zr, 0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.90f)
                quad(zx - 0.045f, zMinusY - 0.010f, 0.090f, 0.020f, 1f, 1f, 1f, 0.98f)
            }
            run {
                val bw = 0.30f; val bh = 0.11f; val bx = -ax + 0.06f; val by = -0.80f
                panel(bx, by, bw, bh, 0.06f, 0.08f, 0.12f, 0.92f)
                val cw = textWidth("CENTER", 0.0075f)
                text("CENTER", bx + (bw - cw) * 0.5f, by + 0.036f, 0.0075f, 0.96f, 0.97f, 0.99f, 1f)
            }
            return
        }

        // Left controls: walking joystick vs driving steering buttons
        if (game.onFoot) {
            val px0 = -ax + 0.34f; val py0 = -0.58f; val pr = 0.215f
            disc(px0, py0, pr * 1.04f, 0.04f, 0.05f, 0.06f, 0.45f, 28)
            disc(px0, py0, pr, 0.10f, 0.12f, 0.14f, 0.38f, 28)
            arc(px0, py0, pr * 0.90f, pr, 0f, 6.2831853f, 0.85f, 0.88f, 0.92f, 0.65f)
            val knobX = px0 + hud.steer * pr * 0.44f
            val knobY = py0 + clampf(game.speed / 6.8f, -1f, 1f) * pr * 0.38f
            disc(knobX, knobY, pr * 0.42f, 0.88f, 0.90f, 0.94f, 0.62f, 20)
            tri(px0 - pr * 0.76f, py0, px0 - pr * 0.48f, py0 + pr * 0.18f, px0 - pr * 0.48f, py0 - pr * 0.18f, 0.96f, 0.97f, 1f, 0.88f)
            tri(px0 + pr * 0.76f, py0, px0 + pr * 0.48f, py0 + pr * 0.18f, px0 + pr * 0.48f, py0 - pr * 0.18f, 0.96f, 0.97f, 1f, 0.88f)
            tri(px0, py0 + pr * 0.76f, px0 - pr * 0.18f, py0 + pr * 0.48f, px0 + pr * 0.18f, py0 + pr * 0.48f, 0.96f, 0.97f, 1f, 0.88f)
            tri(px0, py0 - pr * 0.76f, px0 - pr * 0.18f, py0 - pr * 0.48f, px0 + pr * 0.18f, py0 - pr * 0.48f, 0.96f, 0.97f, 1f, 0.88f)
        } else {
            val lx = -ax + 0.23f; val rx = -ax + 0.58f; val sy = -0.60f; val sr = 0.155f
            val leftHeld = hud.steer < -0.15f
            val rightHeld = hud.steer > 0.15f
            disc(lx, sy, sr * 1.05f, 0.03f, 0.04f, 0.05f, 0.50f, 24)
            disc(lx, sy, sr, if (leftHeld) 0.28f else 0.12f, if (leftHeld) 0.62f else 0.14f, if (leftHeld) 0.95f else 0.18f, 0.78f, 24)
            arc(lx, sy, sr * 0.88f, sr, 0f, 6.2831853f, 0.88f, 0.92f, 0.98f, 0.78f)
            tri(lx - sr * 0.40f, sy, lx + sr * 0.22f, sy + sr * 0.34f, lx + sr * 0.22f, sy - sr * 0.34f, 1f, 1f, 1f, 0.96f)

            disc(rx, sy, sr * 1.05f, 0.03f, 0.04f, 0.05f, 0.50f, 24)
            disc(rx, sy, sr, if (rightHeld) 0.28f else 0.12f, if (rightHeld) 0.62f else 0.14f, if (rightHeld) 0.95f else 0.18f, 0.78f, 24)
            arc(rx, sy, sr * 0.88f, sr, 0f, 6.2831853f, 0.88f, 0.92f, 0.98f, 0.78f)
            tri(rx + sr * 0.40f, sy, rx - sr * 0.22f, sy + sr * 0.34f, rx - sr * 0.22f, sy - sr * 0.34f, 1f, 1f, 1f, 0.96f)
            text("STEER", (lx + rx) * 0.5f - textWidth("STEER", 0.0052f) * 0.5f, sy - sr - 0.046f, 0.0052f, 1f, 1f, 1f, 0.92f)
        }

        // Speedometer (driving mode)
        if (!game.onFoot) {
            val kmh = abs(game.speedKmh())
            val frac = clampf(kmh / 160f, 0f, 1f)
            val sx = ax - 0.96f; val sy = -0.68f; val sr = 0.165f
            disc(sx, sy, sr * 1.10f, 0.03f, 0.04f, 0.05f, 0.65f, 24)
            disc(sx, sy, sr * 0.99f, 0.09f, 0.10f, 0.12f, 0.80f, 24)
            val a0 = 3.665f; val a1 = -0.524f
            arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, a1, 0.16f, 0.17f, 0.19f, 0.95f)
            val ar0 = a0 + (a1 - a0) * 0.82f
            arc(sx, sy, sr * 0.74f, sr * 0.94f, ar0, a1, 0.86f, 0.16f, 0.14f, 0.95f)
            val af = a0 + (a1 - a0) * frac
            val cR = if (frac < 0.55f) 0.30f else if (frac < 0.8f) 0.98f else 0.95f
            val cG = if (frac < 0.55f) 0.90f else if (frac < 0.8f) 0.78f else 0.24f
            arc(sx, sy, sr * 0.74f, sr * 0.94f, a0, af, cR, cG, 0.32f, 1f)
            val cn = cos(af); val sn = sin(af)
            tri(
                sx + cn * sr * 0.64f, sy + sn * sr * 0.64f,
                sx + cn * sr * 0.28f - sn * 0.009f, sy + sn * sr * 0.28f + cn * 0.009f,
                sx + cn * sr * 0.28f + sn * 0.009f, sy + sn * sr * 0.28f - cn * 0.009f,
                1f, 0.22f, 0.16f, 0.98f
            )
            disc(sx, sy, sr * 0.12f, 0.90f, 0.90f, 0.94f, 0.95f, 14)

            var value = (kmh + 0.5f).toInt()
            if (value > 999) value = 999
            val dw = 0.025f; val dh = 0.042f; val gap = 0.007f
            val digits = if (value >= 100) 3 else if (value >= 10) 2 else 1
            val total = digits * dw + (digits - 1) * gap
            var v = value
            for (i in 0 until digits) {
                seg(v % 10, sx - total * 0.5f + (digits - 1 - i) * (dw + gap), sy + 0.026f, dw, dh, 1f, 1f, 1f, 0.98f)
                v /= 10
            }
            text("KM/H", sx - textWidth("KM/H", 0.0062f) * 0.5f, sy - 0.056f, 0.0062f, 0.80f, 0.84f, 0.88f, 0.95f)

            val fw = 0.26f; val fx = sx - fw * 0.5f; val fy = sy - 0.120f
            quad(fx - 0.008f, fy - 0.008f, fw + 0.016f, 0.034f, 0.03f, 0.04f, 0.05f, 0.65f)
            val fuel = clampf(game.fuel, 0f, 1f)
            quad(fx, fy, fw, 0.018f, 0.10f, 0.11f, 0.12f, 0.85f)
            quad(fx, fy, fw * fuel, 0.018f, if (fuel < 0.22f) 0.95f else 0.28f, if (fuel < 0.22f) 0.25f else 0.88f, 0.30f, 0.95f)
        }

        // Action buttons
        if (game.onFoot) {
            val gx = ax - 0.25f; val gy = -0.60f; val gr = 0.165f
            disc(gx, gy, gr * 1.06f, 0.02f, 0.04f, 0.03f, 0.50f, 24)
            disc(gx, gy, gr, if (hud.gasHeld) 0.34f else 0.16f, if (hud.gasHeld) 0.95f else 0.66f, if (hud.gasHeld) 0.38f else 0.26f, 0.80f, 24)
            arc(gx, gy, gr * 0.89f, gr, 0f, 6.2831853f, 0.90f, 0.98f, 0.92f, 0.78f)
            tri(gx, gy + gr * 0.42f, gx - gr * 0.32f, gy - gr * 0.16f, gx + gr * 0.32f, gy - gr * 0.16f, 1f, 1f, 1f, 0.96f)
            text("SPRINT", gx - textWidth("SPRINT", 0.0056f) * 0.5f, gy - gr - 0.046f, 0.0056f, 1f, 1f, 1f, 0.98f)

            val bx = ax - 0.60f; val by = -0.68f; val br = 0.135f
            disc(bx, by, br * 1.06f, 0.04f, 0.02f, 0.02f, 0.50f, 22)
            disc(bx, by, br, if (hud.brakeHeld) 0.94f else 0.68f, if (hud.brakeHeld) 0.26f else 0.18f, if (hud.brakeHeld) 0.22f else 0.16f, 0.80f, 22)
            arc(bx, by, br * 0.88f, br, 0f, 6.2831853f, 0.96f, 0.90f, 0.90f, 0.75f)
            tri(bx, by + br * 0.38f, bx - br * 0.30f, by - br * 0.12f, bx + br * 0.30f, by - br * 0.12f, 1f, 1f, 1f, 0.96f)
            text("JUMP", bx - textWidth("JUMP", 0.0056f) * 0.5f, by - br - 0.046f, 0.0056f, 1f, 1f, 1f, 0.98f)

            if (game.nearVehicle(6f)) {
                val cx2 = ax - 0.42f; val cy2 = -0.30f; val cr2 = 0.125f
                disc(cx2, cy2, cr2 * 1.06f, 0.03f, 0.04f, 0.05f, 0.50f, 22)
                disc(cx2, cy2, cr2, 0.12f, 0.14f, 0.18f, 0.78f, 22)
                arc(cx2, cy2, cr2 * 0.88f, cr2, 0f, 6.2831853f, 0.92f, 0.94f, 0.98f, 0.78f)
                quad(cx2 - cr2 * 0.50f, cy2 - cr2 * 0.22f, cr2 * 1.00f, cr2 * 0.28f, 1f, 1f, 1f, 0.96f)
                quad(cx2 - cr2 * 0.34f, cy2 + cr2 * 0.06f, cr2 * 0.68f, cr2 * 0.22f, 1f, 1f, 1f, 0.96f)
                disc(cx2 - cr2 * 0.28f, cy2 - cr2 * 0.24f, cr2 * 0.12f, 0.15f, 0.15f, 0.18f, 1f, 10)
                disc(cx2 + cr2 * 0.28f, cy2 - cr2 * 0.24f, cr2 * 0.12f, 0.15f, 0.15f, 0.18f, 1f, 10)
                text("CAR", cx2 - textWidth("CAR", 0.0052f) * 0.5f, cy2 - cr2 - 0.042f, 0.0052f, 1f, 1f, 1f, 0.96f)
            }
        } else {
            val gx = ax - 0.23f; val gy = -0.58f; val gr = 0.175f
            disc(gx, gy, gr * 1.06f, 0.02f, 0.04f, 0.03f, 0.50f, 24)
            disc(gx, gy, gr, if (hud.gasHeld) 0.34f else 0.16f, if (hud.gasHeld) 0.95f else 0.66f, if (hud.gasHeld) 0.38f else 0.26f, 0.84f, 24)
            arc(gx, gy, gr * 0.89f, gr, 0f, 6.2831853f, 0.90f, 0.98f, 0.92f, 0.82f)
            quad(gx - gr * 0.24f, gy - gr * 0.42f, gr * 0.48f, gr * 0.84f, 1f, 1f, 1f, 0.94f)
            quad(gx - gr * 0.18f, gy + gr * 0.04f, gr * 0.36f, gr * 0.07f, 0.18f, 0.60f, 0.24f, 0.95f)
            quad(gx - gr * 0.18f, gy - gr * 0.16f, gr * 0.36f, gr * 0.07f, 0.18f, 0.60f, 0.24f, 0.95f)
            text("GAS", gx - textWidth("GAS", 0.0058f) * 0.5f, gy - gr - 0.046f, 0.0058f, 1f, 1f, 1f, 0.98f)

            val bx = ax - 0.59f; val by = -0.64f; val br = 0.145f
            disc(bx, by, br * 1.06f, 0.04f, 0.02f, 0.02f, 0.50f, 22)
            disc(bx, by, br, if (hud.brakeHeld) 0.94f else 0.68f, if (hud.brakeHeld) 0.26f else 0.18f, if (hud.brakeHeld) 0.22f else 0.16f, 0.84f, 22)
            arc(bx, by, br * 0.88f, br, 0f, 6.2831853f, 0.96f, 0.90f, 0.90f, 0.78f)
            quad(bx - br * 0.36f, by - br * 0.26f, br * 0.72f, br * 0.52f, 1f, 1f, 1f, 0.94f)
            quad(bx - br * 0.28f, by - br * 0.04f, br * 0.56f, br * 0.08f, 0.68f, 0.18f, 0.16f, 0.95f)
            text("BRAKE", bx - textWidth("BRAKE", 0.0056f) * 0.5f, by - br - 0.046f, 0.0056f, 1f, 1f, 1f, 0.98f)

            val cx2 = ax - 0.40f; val cy2 = -0.26f; val cr2 = 0.120f
            disc(cx2, cy2, cr2 * 1.06f, 0.03f, 0.04f, 0.05f, 0.50f, 22)
            disc(cx2, cy2, cr2, 0.14f, 0.16f, 0.22f, 0.80f, 22)
            arc(cx2, cy2, cr2 * 0.88f, cr2, 0f, 6.2831853f, 0.95f, 0.82f, 0.30f, 0.85f)
            quad(cx2 - cr2 * 0.48f, cy2 - cr2 * 0.20f, cr2 * 0.96f, cr2 * 0.26f, 1f, 1f, 1f, 0.96f)
            quad(cx2 - cr2 * 0.32f, cy2 + cr2 * 0.06f, cr2 * 0.64f, cr2 * 0.20f, 1f, 1f, 1f, 0.96f)
            disc(cx2 - cr2 * 0.26f, cy2 - cr2 * 0.22f, cr2 * 0.11f, 0.15f, 0.15f, 0.18f, 1f, 10)
            disc(cx2 + cr2 * 0.26f, cy2 - cr2 * 0.22f, cr2 * 0.11f, 0.15f, 0.15f, 0.18f, 1f, 10)
            text("EXIT", cx2 - textWidth("EXIT", 0.0052f) * 0.5f, cy2 - cr2 - 0.042f, 0.0052f, 1f, 1f, 1f, 0.96f)
        }

        // Circular minimap frame + markers
        val mmPixels = (min(width, height) * 0.28f).toInt()
        val mmLeft = (0.035f * width).toInt()
        val mmBottom = height - mmPixels - (0.045f * height).toInt()
        val mmX = (2f * mmLeft) / width - 1f
        val mmY = (2f * mmBottom) / height - 1f
        val mmH = (2f * mmPixels) / height
        val mmW = (2f * mmPixels) / width
        val mmCxA = (mmX + mmW * 0.5f) * ax
        val mmCy = mmY + mmH * 0.5f
        val mmRad = mmH * 0.5f

        arc(mmCxA, mmCy, mmRad * 1.04f, mmRad * 1.09f, 0f, 6.2831853f, 0.03f, 0.04f, 0.06f, 0.88f)
        arc(mmCxA, mmCy, mmRad * 0.95f, mmRad * 1.04f, 0f, 6.2831853f, 0.45f, 0.88f, 0.98f, 0.96f)

        run {
            val ny = mmCy + mmRad
            disc(mmCxA, ny, 0.036f, 0.05f, 0.06f, 0.08f, 0.92f, 16)
            arc(mmCxA, ny, 0.031f, 0.037f, 0f, 6.2831853f, 0.92f, 0.94f, 0.96f, 0.92f)
            text("N", mmCxA - textWidth("N", 0.0072f) * 0.5f, ny - 0.017f, 0.0072f, 1f, 1f, 1f, 0.98f)
        }
        run {
            val lw = mmRad * 1.65f
            panel(mmCxA - lw * 0.5f, mmCy - mmRad - 0.068f, lw, 0.046f, 0.03f, 0.04f, 0.05f, 0.84f)
            val tw = textWidth("PHNOM PENH", 0.0064f)
            text("PHNOM PENH", mmCxA - tw * 0.5f, mmCy - mmRad - 0.055f, 0.0064f, 0.96f, 0.97f, 0.98f, 0.98f)
        }
        val activeRoute = game.activeRoute
        if (activeRoute != null && activeRoute.waypointsX.size >= 2) {
            val ptsX = activeRoute.waypointsX
            val ptsZ = activeRoute.waypointsZ
            val radClip = mmRad * 0.90f
            for (i in 0 until ptsX.size - 1) {
                val ax = (ptsX[i] - game.px) / hud.minimapRange * mmRad
                val az = (ptsZ[i] - game.pz) / hud.minimapRange * mmRad
                val bx = (ptsX[i + 1] - game.px) / hud.minimapRange * mmRad
                val bz = (ptsZ[i + 1] - game.pz) / hud.minimapRange * mmRad
                val d0 = hypot(ax, az)
                val d1 = hypot(bx, bz)
                if (d0 > radClip && d1 > radClip) continue
                val ca = if (d0 > radClip) radClip / d0 else 1f
                val cb = if (d1 > radClip) radClip / d1 else 1f
                lineSeg(
                    mmCxA + ax * ca, mmCy - az * ca,
                    mmCxA + bx * cb, mmCy - bz * cb,
                    0.0085f, 0.16f, 0.54f, 0.99f, 0.98f
                )
            }
            var dxDest = (ptsX.last() - game.px) / hud.minimapRange * mmRad
            var dzDest = (ptsZ.last() - game.pz) / hud.minimapRange * mmRad
            val dDest = hypot(dxDest, dzDest)
            if (dDest > mmRad * 0.86f) {
                dxDest *= (mmRad * 0.86f) / dDest
                dzDest *= (mmRad * 0.86f) / dDest
            }
            disc(mmCxA + dxDest, mmCy - dzDest, 0.023f, 0.96f, 0.24f, 0.22f, 0.99f, 14)
            disc(mmCxA + dxDest, mmCy - dzDest, 0.009f, 1f, 1f, 1f, 0.99f, 10)
        } else {
            var wx = (0f - game.px) / hud.minimapRange * mmRad
            var wz = (0f - game.pz) / hud.minimapRange * mmRad
            val wLen = hypot(wx, wz)
            if (wLen > mmRad * 0.86f) {
                wx *= (mmRad * 0.86f) / wLen
                wz *= (mmRad * 0.86f) / wLen
            }
            disc(mmCxA + wx, mmCy - wz, 0.020f, 0.98f, 0.58f, 0.12f, 0.98f, 12)
        }
        if (game.onFoot) {
            val dx = (game.carX - game.px) / hud.minimapRange * mmRad
            val dz = (game.carZ - game.pz) / hud.minimapRange * mmRad
            if (dx * dx + dz * dz < (mmRad * 0.88f) * (mmRad * 0.88f)) {
                disc(mmCxA + dx, mmCy - dz, 0.018f, 0.25f, 0.85f, 0.98f, 0.98f, 12)
            }
        }
        if (activeRoute == null) {
            val dMon = hypot(game.px, game.pz)
            val msg = if (dMon > 30f) "GO TO INDEPENDENCE MONUMENT" else "INDEPENDENCE MONUMENT"
            val mw = textWidth(msg, 0.0062f)
            panel(-mw * 0.5f - 0.04f, 0.88f, mw + 0.08f, 0.056f, 0.04f, 0.05f, 0.07f, 0.65f)
            text(msg, -mw * 0.5f, 0.896f, 0.0062f, 0.98f, 0.98f, 1f, 0.96f)
        }
        run {
            val mh = 0.028f
            val s = sin(game.heading); val c = cos(game.heading)
            val x0 = mmCxA + mh * s; val y0 = mmCy - mh * c
            val x1 = mmCxA - (-mh * 0.62f) * c + (-mh * 0.72f) * s
            val y1 = mmCy - (-mh * 0.62f) * s - (-mh * 0.72f) * c
            val x2 = mmCxA - (mh * 0.62f) * c + (-mh * 0.72f) * s
            val y2 = mmCy - (mh * 0.62f) * s - (-mh * 0.72f) * c
            tri(x0, y0, x1, y1, x2, y2, 1f, 0.92f, 0.18f, 1f)
        }

        // Top right: clock, money, health/armor bars, wanted stars
        run {
            val pw = 0.265f; val ph = 0.086f; val pxc = ax - 0.05f - pw; val pyc = 0.902f
            panel(pxc, pyc, pw, ph, 0.02f, 0.03f, 0.04f, 0.80f)
            val isDay = game.timeOfDay > 6f && game.timeOfDay < 18.5f
            disc(
                pxc + 0.045f, pyc + ph * 0.5f, 0.021f,
                if (isDay) 1f else 0.92f, if (isDay) 0.84f else 0.92f, if (isDay) 0.20f else 0.80f,
                0.95f, 16
            )
            if (!isDay) {
                disc(pxc + 0.053f, pyc + ph * 0.5f + 0.006f, 0.017f, 0.02f, 0.03f, 0.04f, 0.92f, 14)
            }
            val minutes = (game.timeOfDay * 60f).toInt() % 1440
            val hh = (minutes / 60) % 24
            val mm = minutes % 60
            val clockStr = String.format(Locale.US, "%02d:%02d", hh, mm)
            text(clockStr, pxc + 0.082f, pyc + 0.032f, 0.0090f, 1f, 1f, 1f, 0.98f)
        }
        run {
            val money = game.money + (game.distanceDriven * 3f).toInt()
            val moneyStr = String.format(Locale.US, "$%07d", money % 10000000)
            val pxm = 0.0132f
            val wm = textWidth(moneyStr, pxm)
            text(moneyStr, ax - 0.055f - wm, 0.818f, pxm, 0.34f, 0.90f, 0.42f, 1f)

            val bw2 = 0.265f; val bx2 = ax - 0.05f - bw2
            quad(bx2 - 0.004f, 0.762f, bw2 + 0.008f, 0.028f, 0.02f, 0.02f, 0.03f, 0.85f)
            quad(bx2, 0.766f, bw2 * clampf(game.health, 0f, 1f), 0.020f, 0.26f, 0.80f, 0.34f, 0.98f)
            quad(bx2 - 0.004f, 0.720f, bw2 + 0.008f, 0.028f, 0.02f, 0.02f, 0.03f, 0.85f)
            quad(bx2, 0.724f, bw2 * clampf(game.armor, 0f, 1f), 0.020f, 0.24f, 0.64f, 0.94f, 0.98f)
        }
        run {
            val sxp = ax - 0.075f - 4 * 0.062f; val syp = 0.656f; val srad = 0.028f
            for (i in 0 until 5) {
                val lit = i < game.wantedStars
                star(
                    sxp + i * 0.062f, syp, srad,
                    if (lit) 1f else 0.16f,
                    if (lit) 0.82f else 0.17f,
                    if (lit) 0.16f else 0.19f, 0.96f
                )
            }
        }
    }
}
