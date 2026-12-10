package com.phnompenh.drive.engine

import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.sqrt
import kotlin.math.tan

const val PI_F: Float = PI.toFloat()
const val TWO_PI_F: Float = (2.0 * PI).toFloat()

data class V3(
    @JvmField var x: Float = 0f,
    @JvmField var y: Float = 0f,
    @JvmField var z: Float = 0f
) {
    operator fun plus(b: V3) = V3(x + b.x, y + b.y, z + b.z)
    operator fun minus(b: V3) = V3(x - b.x, y - b.y, z - b.z)
    operator fun times(s: Float) = V3(x * s, y * s, z * s)

    fun addInPlace(b: V3) {
        x += b.x
        y += b.y
        z += b.z
    }

    fun copyFrom(b: V3) {
        x = b.x
        y = b.y
        z = b.z
    }
}

inline fun v3(x: Float, y: Float, z: Float) = V3(x, y, z)

inline fun dot(a: V3, b: V3): Float = a.x * b.x + a.y * b.y + a.z * b.z

inline fun cross(a: V3, b: V3): V3 = V3(
    a.y * b.z - a.z * b.y,
    a.z * b.x - a.x * b.z,
    a.x * b.y - a.y * b.x
)

fun normalize(a: V3): V3 {
    val l = sqrt(dot(a, a))
    return if (l > 1e-6f) a * (1f / l) else a
}

inline fun clampf(v: Float, lo: Float, hi: Float): Float {
    if (!(v >= lo)) return lo
    if (v > hi) return hi
    return v
}

inline fun lerpf(a: Float, b: Float, t: Float): Float = a + (b - a) * t

inline fun approach(cur: Float, target: Float, rate: Float): Float =
    cur + (target - cur) * clampf(rate, 0f, 1f)

fun angleDelta(from: Float, to: Float): Float {
    var d = (to - from + PI_F) % TWO_PI_F
    if (d < 0f) d += TWO_PI_F
    return d - PI_F
}

class M4(val m: FloatArray = FloatArray(16)) {
    companion object {
        fun identity(): M4 {
            val r = M4()
            r.m[0] = 1f
            r.m[5] = 1f
            r.m[10] = 1f
            r.m[15] = 1f
            return r
        }

        fun mul(a: M4, b: M4): M4 {
            val r = M4()
            val am = a.m
            val bm = b.m
            val rm = r.m
            for (c in 0 until 4) {
                for (row in 0 until 4) {
                    var s = 0f
                    for (k in 0 until 4) {
                        s += am[k * 4 + row] * bm[c * 4 + k]
                    }
                    rm[c * 4 + row] = s
                }
            }
            return r
        }

        fun translate(x: Float, y: Float, z: Float): M4 {
            val r = identity()
            r.m[12] = x
            r.m[13] = y
            r.m[14] = z
            return r
        }

        fun translate(t: V3): M4 = translate(t.x, t.y, t.z)

        fun scale(sx: Float, sy: Float, sz: Float): M4 {
            val r = identity()
            r.m[0] = sx
            r.m[5] = sy
            r.m[10] = sz
            return r
        }

        fun scale(s: V3): M4 = scale(s.x, s.y, s.z)

        fun rotY(a: Float): M4 {
            val r = identity()
            val c = cos(a)
            val s = sin(a)
            r.m[0] = c
            r.m[2] = -s
            r.m[8] = s
            r.m[10] = c
            return r
        }

        fun rotZ(a: Float): M4 {
            val r = identity()
            val c = cos(a)
            val s = sin(a)
            r.m[0] = c
            r.m[1] = s
            r.m[4] = -s
            r.m[5] = c
            return r
        }

        fun rotX(a: Float): M4 {
            val r = identity()
            val c = cos(a)
            val s = sin(a)
            r.m[5] = c
            r.m[6] = s
            r.m[9] = -s
            r.m[10] = c
            return r
        }

        fun perspective(fovy: Float, aspect: Float, zn: Float, zf: Float): M4 {
            val r = M4()
            val f = 1f / tan(fovy * 0.5f)
            r.m[0] = f / aspect
            r.m[5] = f
            r.m[10] = (zf + zn) / (zn - zf)
            r.m[11] = -1f
            r.m[14] = (2f * zf * zn) / (zn - zf)
            return r
        }

        fun ortho(l: Float, r: Float, b: Float, t: Float, zn: Float, zf: Float): M4 {
            val o = M4()
            o.m[0] = 2f / (r - l)
            o.m[5] = 2f / (t - b)
            o.m[10] = -2f / (zf - zn)
            o.m[12] = -(r + l) / (r - l)
            o.m[13] = -(t + b) / (t - b)
            o.m[14] = -(zf + zn) / (zf - zn)
            o.m[15] = 1f
            return o
        }

        fun lookAt(eye: V3, at: V3, up: V3): M4 {
            val f = normalize(at - eye)
            val s = normalize(cross(f, up))
            val u = cross(s, f)
            val r = identity()
            r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z
            r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z
            r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z
            r.m[12] = -dot(s, eye)
            r.m[13] = -dot(u, eye)
            r.m[14] = dot(f, eye)
            return r
        }
    }

    operator fun times(b: M4): M4 = mul(this, b)
}
