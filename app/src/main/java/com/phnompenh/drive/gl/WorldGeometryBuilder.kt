package com.phnompenh.drive.gl

import android.opengl.GLES30
import com.phnompenh.drive.engine.BuildingKind
import com.phnompenh.drive.engine.Game
import com.phnompenh.drive.engine.MapData
import com.phnompenh.drive.engine.RoadClass
import com.phnompenh.drive.engine.V3
import com.phnompenh.drive.engine.clampf
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

internal val SUN_DIR = V3(0.44f, 0.62f, 0.35f)

internal class FloatVec(initialCap: Int = 256) {
    var data: FloatArray = FloatArray(initialCap)
    var size: Int = 0

    fun clear() {
        size = 0
    }

    fun clearAndRelease() {
        size = 0
        data = FloatArray(0)
    }

    private fun ensure(extra: Int) {
        val req = size + extra
        if (req > data.size) {
            val grow = if (data.size >= 2_097_152) data.size + (data.size ushr 1) else data.size * 2
            data = data.copyOf(max(req, max(256, grow)))
        }
    }

    fun push(v: Float) {
        ensure(1)
        data[size++] = v
    }

    fun push6(a: Float, b: Float, c: Float, d: Float, e: Float, f: Float) {
        ensure(6)
        val arr = data
        var k = size
        arr[k++] = a; arr[k++] = b; arr[k++] = c; arr[k++] = d; arr[k++] = e; arr[k++] = f
        size = k
    }

    fun push8(a: Float, b: Float, c: Float, d: Float, e: Float, f: Float, g: Float, h: Float) {
        ensure(8)
        val arr = data
        var k = size
        arr[k++] = a; arr[k++] = b; arr[k++] = c; arr[k++] = d
        arr[k++] = e; arr[k++] = f; arr[k++] = g; arr[k++] = h
        size = k
    }

    fun tri8(
        x0: Float, y0: Float, z0: Float, u0: Float, v0: Float,
        x1: Float, y1: Float, z1: Float, u1: Float, v1: Float,
        x2: Float, y2: Float, z2: Float, u2: Float, v2: Float,
        r: Float, g: Float, b: Float
    ) {
        ensure(24)
        val arr = data
        var k = size
        arr[k++] = x0; arr[k++] = y0; arr[k++] = z0; arr[k++] = u0; arr[k++] = v0; arr[k++] = r; arr[k++] = g; arr[k++] = b
        arr[k++] = x1; arr[k++] = y1; arr[k++] = z1; arr[k++] = u1; arr[k++] = v1; arr[k++] = r; arr[k++] = g; arr[k++] = b
        arr[k++] = x2; arr[k++] = y2; arr[k++] = z2; arr[k++] = u2; arr[k++] = v2; arr[k++] = r; arr[k++] = g; arr[k++] = b
        size = k
    }

    val vertCount8: Int get() = size / 8
    val vertCount6: Int get() = size / 6
}

internal class IntVec(initialCap: Int = 64) {
    var data: IntArray = IntArray(initialCap)
    var size: Int = 0

    fun clear() {
        size = 0
    }

    fun push(v: Int) {
        if (size >= data.size) {
            data = data.copyOf(max(size + 1, data.size * 2))
        }
        data[size++] = v
    }

    fun removeAt(idx: Int) {
        val tail = size - idx - 1
        if (tail > 0) System.arraycopy(data, idx + 1, data, idx, tail)
        size--
    }
}

internal class ChunkGpu(
    var vbo: Int = 0,
    var vertices: Int = 0,
    var buildings: Int = 0,
    var x: Float = 0f,
    var z: Float = 0f,
    var lastSeen: Long = 0L
)

internal class StaticWorldBuffers(
    val roadVbo: Int,
    val roadVerts: Int,
    val waterVbo: Int,
    val waterVerts: Int,
    val minimapVbo: Int,
    val minimapVerts: Int
)

internal class DirectUploadScratch {
    companion object {
        private const val STREAM_CHUNK_BYTES = 2 * 1024 * 1024 // 2 MB native scratch cap for streaming huge VBOs/IBOs
        private const val STREAM_CHUNK_ELEMS = STREAM_CHUNK_BYTES / 4
    }

    private var byteBuf: ByteBuffer = ByteBuffer.allocateDirect(256 * 1024).order(ByteOrder.nativeOrder())

    fun asFloatBuffer(src: FloatArray, floatCount: Int, offsetFloats: Int = 0): ByteBuffer {
        val needed = floatCount * 4
        if (byteBuf.capacity() < needed) {
            byteBuf = ByteBuffer.allocateDirect(needed).order(ByteOrder.nativeOrder())
        }
        byteBuf.clear()
        val fb = byteBuf.asFloatBuffer()
        fb.put(src, offsetFloats, floatCount)
        byteBuf.position(0)
        byteBuf.limit(needed)
        return byteBuf
    }

    fun asIntBuffer(src: IntArray, intCount: Int, offsetInts: Int = 0): ByteBuffer {
        val needed = intCount * 4
        if (byteBuf.capacity() < needed) {
            byteBuf = ByteBuffer.allocateDirect(needed).order(ByteOrder.nativeOrder())
        }
        byteBuf.clear()
        val ib = byteBuf.asIntBuffer()
        ib.put(src, offsetInts, intCount)
        byteBuf.position(0)
        byteBuf.limit(needed)
        return byteBuf
    }

    fun uploadExistingVbo(vbo: Int, src: FloatArray, floatCount: Int, usage: Int = GLES30.GL_STATIC_DRAW) {
        if (vbo == 0) return
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, vbo)
        if (floatCount <= 0) {
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, 0, null, usage)
            return
        }
        if (floatCount <= STREAM_CHUNK_ELEMS) {
            val buf = asFloatBuffer(src, floatCount, 0)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, floatCount * 4, buf, usage)
            return
        }
        GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, floatCount * 4, null, usage)
        var off = 0
        while (off < floatCount) {
            val chunk = min(STREAM_CHUNK_ELEMS, floatCount - off)
            val buf = asFloatBuffer(src, chunk, off)
            GLES30.glBufferSubData(GLES30.GL_ARRAY_BUFFER, off * 4, chunk * 4, buf)
            off += chunk
        }
    }

    fun uploadExistingIbo(ibo: Int, src: IntArray, intCount: Int, usage: Int = GLES30.GL_STATIC_DRAW) {
        if (ibo == 0) return
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, ibo)
        if (intCount <= 0) {
            GLES30.glBufferData(GLES30.GL_ELEMENT_ARRAY_BUFFER, 0, null, usage)
            return
        }
        if (intCount <= STREAM_CHUNK_ELEMS) {
            val buf = asIntBuffer(src, intCount, 0)
            GLES30.glBufferData(GLES30.GL_ELEMENT_ARRAY_BUFFER, intCount * 4, buf, usage)
            return
        }
        GLES30.glBufferData(GLES30.GL_ELEMENT_ARRAY_BUFFER, intCount * 4, null, usage)
        var off = 0
        while (off < intCount) {
            val chunk = min(STREAM_CHUNK_ELEMS, intCount - off)
            val buf = asIntBuffer(src, chunk, off)
            GLES30.glBufferSubData(GLES30.GL_ELEMENT_ARRAY_BUFFER, off * 4, chunk * 4, buf)
            off += chunk
        }
    }

    fun uploadNewVbo(src: FloatArray, floatCount: Int, usage: Int = GLES30.GL_STATIC_DRAW): Int {
        if (floatCount <= 0) return 0
        val ids = IntArray(1)
        GLES30.glGenBuffers(1, ids, 0)
        val vbo = ids[0]
        if (vbo == 0) return 0
        uploadExistingVbo(vbo, src, floatCount, usage)
        return vbo
    }
}

internal object WorldGeometryBuilder {
    private fun blockTint(id: Int): Float {
        val h = id.toLong() * 2654435761L
        return 0.86f + ((h ushr 9) and 0xFFL).toFloat() / 255f * 0.22f
    }

    private fun roadTint(cls: Int): V3 = when (cls) {
        RoadClass.TRUNK -> V3(0.15f, 0.15f, 0.16f)
        RoadClass.PRIMARY -> V3(0.16f, 0.16f, 0.17f)
        RoadClass.SECONDARY -> V3(0.17f, 0.17f, 0.18f)
        RoadClass.TERTIARY -> V3(0.19f, 0.19f, 0.20f)
        RoadClass.RESIDENTIAL -> V3(0.22f, 0.21f, 0.20f)
        RoadClass.SERVICE -> V3(0.26f, 0.24f, 0.22f)
        else -> V3(0.36f, 0.34f, 0.30f)
    }

    private fun triangulate(px: FloatVec, pz: FloatVec, idxScratch: IntVec, out: IntVec) {
        val n = px.size
        out.clear()
        if (n < 3) return
        val pxArr = px.data
        val pzArr = pz.data
        idxScratch.clear()
        for (i in 0 until n) idxScratch.push(i)

        var area = 0f
        for (i in 0 until n) {
            val j = (i + 1) % n
            area += pxArr[i] * pzArr[j] - pxArr[j] * pzArr[i]
        }
        val ccw = area > 0f

        var guard = 0
        val maxGuard = n * n
        while (idxScratch.size > 3 && guard++ < maxGuard) {
            var clipped = false
            val sz = idxScratch.size
            val arr = idxScratch.data
            for (k in 0 until sz) {
                val i0 = arr[(k + sz - 1) % sz]
                val i1 = arr[k]
                val i2 = arr[(k + 1) % sz]
                val ax = pxArr[i0]; val az = pzArr[i0]
                val bx = pxArr[i1]; val bz = pzArr[i1]
                val cx = pxArr[i2]; val cz = pzArr[i2]
                val cross = (bx - ax) * (cz - az) - (bz - az) * (cx - ax)
                val convex = if (ccw) cross > 0f else cross < 0f
                if (!convex || abs(cross) < 1e-6f) continue
                var contains = false
                for (m in 0 until sz) {
                    val p = arr[m]
                    if (p == i0 || p == i1 || p == i2) continue
                    val ppx = pxArr[p]; val ppz = pzArr[p]
                    val d1 = (bx - ax) * (ppz - az) - (bz - az) * (ppx - ax)
                    val d2 = (cx - bx) * (ppz - bz) - (cz - bz) * (ppx - bx)
                    val d3 = (ax - cx) * (ppz - cz) - (az - cz) * (ppx - cx)
                    val neg = d1 < 0f || d2 < 0f || d3 < 0f
                    val pos = d1 > 0f || d2 > 0f || d3 > 0f
                    if (!(neg && pos)) {
                        contains = true
                        break
                    }
                }
                if (contains) continue
                out.push(i0)
                out.push(i1)
                out.push(i2)
                idxScratch.removeAt(k)
                clipped = true
                break
            }
            if (!clipped) break
        }
        if (idxScratch.size == 3) {
            out.push(idxScratch.data[0])
            out.push(idxScratch.data[1])
            out.push(idxScratch.data[2])
        } else if (idxScratch.size > 3) {
            val anchor = idxScratch.data[0]
            for (k in 1 until idxScratch.size - 1) {
                out.push(anchor)
                out.push(idxScratch.data[k])
                out.push(idxScratch.data[k + 1])
            }
        }
    }

    internal fun buildRoadVertices(game: Game): FloatVec {
        val map = game.map
        val ptCount = map.roadPtsX.size
        val segAx = FloatArray(ptCount)
        val segAz = FloatArray(ptCount)
        val segBx = FloatArray(ptCount)
        val segBz = FloatArray(ptCount)
        val segHalf = FloatArray(ptCount)
        val segCls = IntArray(ptCount)
        val segRoad = IntArray(ptCount)
        var segCount = 0

        val cellSize = 40f
        val gridW = 220
        val gridHalf = gridW / 2
        val gridCells = gridW * gridW
        val cellCounts = IntArray(gridCells + 1)

        // First pass: collect road segments and count grid entries
        for (ri in map.roads.indices) {
            val rd = map.roads[ri]
            val half = map.roadWidth(rd.cls) * 0.5f
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = map.roadPtsX[i0]; val az = map.roadPtsZ[i0]
                val bx = map.roadPtsX[i1]; val bz = map.roadPtsZ[i1]
                if (hypot(bx - ax, bz - az) < 0.3f) continue
                val sIdx = segCount++
                segAx[sIdx] = ax; segAz[sIdx] = az
                segBx[sIdx] = bx; segBz[sIdx] = bz
                segHalf[sIdx] = half
                segCls[sIdx] = rd.cls
                segRoad[sIdx] = ri

                val pad = half + 4f
                val gx0 = clampf(floor((min(ax, bx) - pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
                val gx1 = clampf(floor((max(ax, bx) + pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
                val gz0 = clampf(floor((min(az, bz) - pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
                val gz1 = clampf(floor((max(az, bz) + pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
                for (gz in gz0..gz1) {
                    for (gx in gx0..gx1) {
                        cellCounts[gz * gridW + gx + 1]++
                    }
                }
            }
        }
        for (c in 0 until gridCells) {
            cellCounts[c + 1] += cellCounts[c]
        }
        val gridItems = IntArray(cellCounts[gridCells])
        val cursor = cellCounts.copyOf(gridCells)
        for (sIdx in 0 until segCount) {
            val pad = segHalf[sIdx] + 4f
            val ax = segAx[sIdx]; val az = segAz[sIdx]
            val bx = segBx[sIdx]; val bz = segBz[sIdx]
            val gx0 = clampf(floor((min(ax, bx) - pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            val gx1 = clampf(floor((max(ax, bx) + pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            val gz0 = clampf(floor((min(az, bz) - pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            val gz1 = clampf(floor((max(az, bz) + pad) / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            for (gz in gz0..gz1) {
                for (gx in gx0..gx1) {
                    gridItems[cursor[gz * gridW + gx]++] = sIdx
                }
            }
        }

        fun overlapsOtherRoad(x: Float, z: Float, selfRi: Int, maxCls: Int, pad: Float): Boolean {
            val gx = clampf(floor(x / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            val gz = clampf(floor(z / cellSize) + gridHalf, 0f, (gridW - 1).toFloat()).toInt()
            val cell = gz * gridW + gx
            for (k in cellCounts[cell] until cellCounts[cell + 1]) {
                val sIdx = gridItems[k]
                if (segRoad[sIdx] == selfRi || segCls[sIdx] > maxCls) continue
                val ax = segAx[sIdx]; val az = segAz[sIdx]
                val vx = segBx[sIdx] - ax; val vz = segBz[sIdx] - az
                val len2 = vx * vx + vz * vz
                if (len2 < 0.01f) continue
                var t = ((x - ax) * vx + (z - az) * vz) / len2
                if (t < 0f) t = 0f else if (t > 1f) t = 1f
                val cx = ax + vx * t; val cz = az + vz * t
                val r = segHalf[sIdx] + pad
                val dx = x - cx; val dz = z - cz
                if (dx * dx + dz * dz < r * r) return true
            }
            return false
        }

        val roads = FloatVec(max(65536, min(5_242_880, map.roads.size * 1024)))
        val sides = floatArrayOf(-1f, 1f)
        val centerOffs = floatArrayOf(-0.22f, 0.22f)

        for (ri in map.roads.indices) {
            val rd = map.roads[ri]
            val half = map.roadWidth(rd.cls) * 0.5f
            val tint = roadTint(rd.cls)
            val y = 0.044f + (RoadClass.FOOT - min(rd.cls, RoadClass.FOOT)) * 0.0045f + (ri % 7) * 0.0003f

            if (rd.cls < RoadClass.FOOT) {
                val segs = if (rd.cls <= RoadClass.TERTIARY) 8 else 5
                for (k in 0 until rd.ptCount) {
                    var emitCap = (k == 0 || k == rd.ptCount - 1)
                    val ptIdx = rd.firstPt + k
                    val ptx = map.roadPtsX[ptIdx]; val ptz = map.roadPtsZ[ptIdx]
                    if (!emitCap) {
                        val dx0 = ptx - map.roadPtsX[ptIdx - 1]
                        val dz0 = ptz - map.roadPtsZ[ptIdx - 1]
                        val dx1 = map.roadPtsX[ptIdx + 1] - ptx
                        val dz1 = map.roadPtsZ[ptIdx + 1] - ptz
                        val l0 = hypot(dx0, dz0)
                        val l1 = hypot(dx1, dz1)
                        if (l0 > 0.3f && l1 > 0.3f) {
                            val dot = (dx0 * dx1 + dz0 * dz1) / (l0 * l1)
                            if (dot < 0.992f) emitCap = true
                        }
                    }
                    if (!emitCap) continue
                    for (s in 0 until segs) {
                        val a0 = 6.2831853f * s / segs
                        val a1 = 6.2831853f * (s + 1) / segs
                        roads.tri8(
                            ptx, y, ptz, -1f, -1f,
                            ptx + cos(a0) * half, y, ptz + sin(a0) * half, -1f, -1f,
                            ptx + cos(a1) * half, y, ptz + sin(a1) * half, -1f, -1f,
                            tint.x, tint.y, tint.z
                        )
                    }
                }
            }

            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = map.roadPtsX[i0]; val az = map.roadPtsZ[i0]
                val bx = map.roadPtsX[i1]; val bz = map.roadPtsZ[i1]
                var dx = bx - ax; var dz = bz - az
                val len = hypot(dx, dz)
                if (len < 0.3f) continue
                dx /= len; dz /= len
                val nx = -dz * half; val nz = dx * half
                val ux = nx / half; val uz = nz / half
                roads.tri8(ax + nx, y, az + nz, -1f, -1f, ax - nx, y, az - nz, -1f, -1f, bx - nx, y, bz - nz, -1f, -1f, tint.x, tint.y, tint.z)
                roads.tri8(ax + nx, y, az + nz, -1f, -1f, bx - nx, y, bz - nz, -1f, -1f, bx + nx, y, bz + nz, -1f, -1f, tint.x, tint.y, tint.z)

                val segMx = 0.5f * (ax + bx)
                val segMz = 0.5f * (az + bz)
                val inCBD = abs(segMx) < 950f && abs(segMz) < 950f

                if (rd.cls <= RoadClass.TERTIARY || (rd.cls == RoadClass.RESIDENTIAL && inCBD)) {
                    val swW = 1.45f
                    val swH = 0.14f
                    val chunkStep = when {
                        rd.cls <= RoadClass.PRIMARY -> if (inCBD) 10f else 28f
                        rd.cls <= RoadClass.TERTIARY -> if (inCBD) 16f else 40f
                        else -> 22f
                    }
                    var s = 0f
                    while (s < len) {
                        val s0 = s; val s1 = min(len, s + chunkStep)
                        val ax0 = ax + dx * s0; val az0 = az + dz * s0
                        val bx0 = ax + dx * s1; val bz0 = az + dz * s1
                        val mx = 0.5f * (ax0 + bx0); val mz = 0.5f * (az0 + bz0)
                        for (side in sides) {
                            val ox0 = (half + 0.02f) * side
                            val ox1 = (half + swW) * side
                            val chkX = mx + ux * ((half + swW * 0.5f) * side)
                            val chkZ = mz + uz * ((half + swW * 0.5f) * side)
                            if (overlapsOtherRoad(chkX, chkZ, ri, RoadClass.FOOT, 0.35f)) continue
                            roads.tri8(ax0 + ux * ox0, y, az0 + uz * ox0, -1f, -1f, bx0 + ux * ox0, y, bz0 + uz * ox0, -1f, -1f, bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1f, -1f, 0.42f, 0.42f, 0.40f)
                            roads.tri8(ax0 + ux * ox0, y, az0 + uz * ox0, -1f, -1f, bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1f, -1f, ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1f, -1f, 0.42f, 0.42f, 0.40f)
                            roads.tri8(ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1f, -1f, bx0 + ux * ox0, y + swH, bz0 + uz * ox0, -1f, -1f, bx0 + ux * ox1, y + swH, bz0 + uz * ox1, -1f, -1f, 0.52f, 0.51f, 0.48f)
                            roads.tri8(ax0 + ux * ox0, y + swH, az0 + uz * ox0, -1f, -1f, bx0 + ux * ox1, y + swH, bz0 + uz * ox1, -1f, -1f, ax0 + ux * ox1, y + swH, az0 + uz * ox1, -1f, -1f, 0.52f, 0.51f, 0.48f)
                        }
                        s += chunkStep
                    }
                }

                val markY = y + 0.003f
                if (rd.cls <= RoadClass.PRIMARY) {
                    val markStep = if (inCBD) 10f else 24f
                    var s = 0f
                    while (s < len) {
                        val s0 = s; val s1 = min(len, s + markStep)
                        val x0 = ax + dx * s0; val z0 = az + dz * s0
                        val x1 = ax + dx * s1; val z1 = az + dz * s1
                        val mx = 0.5f * (x0 + x1); val mz = 0.5f * (z0 + z1)
                        if (!overlapsOtherRoad(mx, mz, ri, rd.cls, 0.8f)) {
                            for (off in centerOffs) {
                                val lw = 0.11f
                                val ox0 = off - lw; val ox1 = off + lw
                                roads.tri8(x0 + ux * ox0, markY, z0 + uz * ox0, -1f, -1f, x1 + ux * ox0, markY, z1 + uz * ox0, -1f, -1f, x1 + ux * ox1, markY, z1 + uz * ox1, -1f, -1f, 0.92f, 0.74f, 0.16f)
                                roads.tri8(x0 + ux * ox0, markY, z0 + uz * ox0, -1f, -1f, x1 + ux * ox1, markY, z1 + uz * ox1, -1f, -1f, x0 + ux * ox1, markY, z0 + uz * ox1, -1f, -1f, 0.92f, 0.74f, 0.16f)
                            }
                        }
                        s += markStep
                    }
                    val laneOff = half * 0.50f
                    val dashStep = if (inCBD) 9f else 16f
                    s = 0f
                    while (s < len) {
                        val s0 = s; val s1 = min(len, s + 3.4f)
                        val x0 = ax + dx * s0; val z0 = az + dz * s0
                        val x1 = ax + dx * s1; val z1 = az + dz * s1
                        val mx = 0.5f * (x0 + x1); val mz = 0.5f * (z0 + z1)
                        if (!overlapsOtherRoad(mx, mz, ri, rd.cls, 0.8f)) {
                            for (side in sides) {
                                val lo = side * laneOff - 0.10f
                                val hi = side * laneOff + 0.10f
                                roads.tri8(x0 + ux * lo, markY, z0 + uz * lo, -1f, -1f, x1 + ux * lo, markY, z1 + uz * lo, -1f, -1f, x1 + ux * hi, markY, z1 + uz * hi, -1f, -1f, 0.90f, 0.90f, 0.88f)
                                roads.tri8(x0 + ux * lo, markY, z0 + uz * lo, -1f, -1f, x1 + ux * hi, markY, z1 + uz * hi, -1f, -1f, x0 + ux * hi, markY, z0 + uz * hi, -1f, -1f, 0.90f, 0.90f, 0.88f)
                            }
                        }
                        s += dashStep
                    }
                    // Zebra crosswalk stripes at major CBD avenue ends
                    if (inCBD && len > 28f && (k == 0 || k == rd.ptCount - 2)) {
                        val cwS = if (k == 0) 2.2f else len - 5.2f
                        val cx0 = ax + dx * cwS
                        val cz0 = az + dz * cwS
                        val cx1 = cx0 + dx * 2.8f
                        val cz1 = cz0 + dz * 2.8f
                        var stripeLat = -half + 1.0f
                        while (stripeLat < half - 0.8f) {
                            val sw0 = stripeLat - 0.34f
                            val sw1 = stripeLat + 0.34f
                            roads.tri8(cx0 + ux * sw0, markY, cz0 + uz * sw0, -1f, -1f, cx1 + ux * sw0, markY, cz1 + uz * sw0, -1f, -1f, cx1 + ux * sw1, markY, cz1 + uz * sw1, -1f, -1f, 0.94f, 0.94f, 0.92f)
                            roads.tri8(cx0 + ux * sw0, markY, cz0 + uz * sw0, -1f, -1f, cx1 + ux * sw1, markY, cz1 + uz * sw1, -1f, -1f, cx0 + ux * sw1, markY, cz0 + uz * sw1, -1f, -1f, 0.94f, 0.94f, 0.92f)
                            stripeLat += 1.55f
                        }
                    }
                } else if (rd.cls <= RoadClass.TERTIARY) {
                    val dashStep = if (inCBD) 9f else 16f
                    var s = 0f
                    while (s < len) {
                        val s0 = s; val s1 = min(len, s + 3.4f)
                        val x0 = ax + dx * s0; val z0 = az + dz * s0
                        val x1 = ax + dx * s1; val z1 = az + dz * s1
                        val mx = 0.5f * (x0 + x1); val mz = 0.5f * (z0 + z1)
                        if (!overlapsOtherRoad(mx, mz, ri, rd.cls, 0.8f)) {
                            val w = 0.16f
                            roads.tri8(x0 - ux * w, markY, z0 - uz * w, -1f, -1f, x1 - ux * w, markY, z1 - uz * w, -1f, -1f, x1 + ux * w, markY, z1 + uz * w, -1f, -1f, 0.88f, 0.86f, 0.78f)
                            roads.tri8(x0 - ux * w, markY, z0 - uz * w, -1f, -1f, x1 + ux * w, markY, z1 + uz * w, -1f, -1f, x0 + ux * w, markY, z0 + uz * w, -1f, -1f, 0.88f, 0.86f, 0.78f)
                        }
                        s += dashStep
                    }
                }
            }
        }
        return roads
    }

    fun buildStaticGeometry(game: Game, upload: DirectUploadScratch, existingMinimapVbo: Int): StaticWorldBuffers {
        val map = game.map
        val roads = buildRoadVertices(game)
        val roadVerts = roads.vertCount8
        val roadVbo = upload.uploadNewVbo(roads.data, roads.size, GLES30.GL_STATIC_DRAW)
        roads.clearAndRelease()

        val water = FloatVec(8192)
        val px = FloatVec(128)
        val pz = FloatVec(128)
        val idxScratch = IntVec(128)
        val tris = IntVec(256)

        for (w in map.waters) {
            px.clear(); pz.clear()
            for (k in 0 until w.ptCount) {
                px.push(map.waterPtsX[w.firstPt + k])
                pz.push(map.waterPtsZ[w.firstPt + k])
            }
            triangulate(px, pz, idxScratch, tris)
            var t = 0
            while (t + 2 < tris.size) {
                for (c in 0 until 3) {
                    val i = tris.data[t + c]
                    water.push8(px.data[i], 0.10f, pz.data[i], 0f, 0f, 1f, 1f, 1f)
                }
                t += 3
            }
        }
        val waterVerts = water.vertCount8
        val waterVbo = upload.uploadNewVbo(water.data, water.size, GLES30.GL_STATIC_DRAW)
        water.clearAndRelease()

        // Minimap static mesh
        val mm = FloatVec(65536)
        val mtnDiscs = arrayOf(
            floatArrayOf(-3340f, -3500f, 620f, 0.16f, 0.30f, 0.16f),
            floatArrayOf(-3100f, -3720f, 520f, 0.18f, 0.34f, 0.17f),
            floatArrayOf(-3560f, -3300f, 480f, 0.18f, 0.34f, 0.17f),
            floatArrayOf(-3340f, -3500f, 360f, 0.28f, 0.44f, 0.22f),
            floatArrayOf(-3340f, -3500f, 180f, 0.44f, 0.52f, 0.30f)
        )
        for (md in mtnDiscs) {
            val segs = 24
            for (i in 0 until segs) {
                val a0 = 6.2831853f * i / segs
                val a1 = 6.2831853f * (i + 1) / segs
                mm.push6(md[0], md[1], md[3], md[4], md[5], 0.92f)
                mm.push6(md[0] + cos(a0) * md[2], md[1] + sin(a0) * md[2], md[3], md[4], md[5], 0.92f)
                mm.push6(md[0] + cos(a1) * md[2], md[1] + sin(a1) * md[2], md[3], md[4], md[5], 0.92f)
            }
        }

        for (w in map.waters) {
            px.clear(); pz.clear()
            for (k in 0 until w.ptCount) {
                px.push(map.waterPtsX[w.firstPt + k])
                pz.push(map.waterPtsZ[w.firstPt + k])
            }
            triangulate(px, pz, idxScratch, tris)
            var t = 0
            while (t + 2 < tris.size) {
                for (c in 0 until 3) {
                    val i = tris.data[t + c]
                    mm.push6(px.data[i], pz.data[i], 0.14f, 0.34f, 0.54f, 0.95f)
                }
                t += 3
            }
        }

        for (b in map.buildings) {
            if (b.ptCount < 3) continue
            px.clear(); pz.clear()
            for (k in 0 until b.ptCount) {
                px.push(map.buildPtsX[b.firstPt + k])
                pz.push(map.buildPtsZ[b.firstPt + k])
            }
            triangulate(px, pz, idxScratch, tris)
            var br = 0.24f; var bg = 0.27f; var bb = 0.32f
            if (b.kind == BuildingKind.TEMPLE) {
                br = 0.65f; bg = 0.54f; bb = 0.22f
            } else if (b.height > 45f) {
                br = 0.30f; bg = 0.42f; bb = 0.58f
            } else if (b.height > 18f) {
                br = 0.28f; bg = 0.33f; bb = 0.40f
            }
            var t = 0
            while (t + 2 < tris.size) {
                for (c in 0 until 3) {
                    val i = tris.data[t + c]
                    mm.push6(px.data[i], pz.data[i], br, bg, bb, 0.90f)
                }
                t += 3
            }
        }

        for (rd in map.roads) {
            val half = max(map.roadWidth(rd.cls) * 0.5f, 3f)
            val tint = when {
                rd.cls <= RoadClass.PRIMARY -> V3(0.95f, 0.78f, 0.35f)
                rd.cls <= RoadClass.TERTIARY -> V3(0.80f, 0.72f, 0.55f)
                else -> V3(0.55f, 0.58f, 0.62f)
            }
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = map.roadPtsX[i0]; val az = map.roadPtsZ[i0]
                val bx = map.roadPtsX[i1]; val bz = map.roadPtsZ[i1]
                var dx = bx - ax; var dz = bz - az
                val len = hypot(dx, dz)
                if (len < 0.3f) continue
                dx /= len; dz /= len
                val nx = -dz * half; val nz = dx * half
                mm.push6(ax + nx, az + nz, tint.x, tint.y, tint.z, 1f)
                mm.push6(ax - nx, az - nz, tint.x, tint.y, tint.z, 1f)
                mm.push6(bx - nx, bz - nz, tint.x, tint.y, tint.z, 1f)
                mm.push6(ax + nx, az + nz, tint.x, tint.y, tint.z, 1f)
                mm.push6(bx - nx, bz - nz, tint.x, tint.y, tint.z, 1f)
                mm.push6(bx + nx, bz + nz, tint.x, tint.y, tint.z, 1f)
            }
        }

        val minimapVerts = mm.vertCount6
        upload.uploadExistingVbo(existingMinimapVbo, mm.data, mm.size, GLES30.GL_STATIC_DRAW)
        mm.clearAndRelease()

        return StaticWorldBuffers(roadVbo, roadVerts, waterVbo, waterVerts, existingMinimapVbo, minimapVerts)
    }

    private val kGlassPal = arrayOf(
        V3(0.70f, 0.84f, 0.98f),
        V3(0.62f, 0.84f, 0.82f),
        V3(0.92f, 0.85f, 0.68f),
        V3(0.64f, 0.74f, 0.88f),
        V3(0.88f, 0.92f, 0.96f),
        V3(0.82f, 0.74f, 0.64f)
    )

    private val kKhmerWallPal = arrayOf(
        V3(0.96f, 0.93f, 0.84f), // Classic Phnom Penh cream stucco
        V3(0.95f, 0.84f, 0.50f), // Phnom Penh Colonial ochre yellow
        V3(0.96f, 0.96f, 0.95f), // Clean white townhouse stucco
        V3(0.94f, 0.79f, 0.65f), // Warm terracotta peach
        V3(0.82f, 0.91f, 0.83f), // Pastel tropical mint
        V3(0.80f, 0.88f, 0.96f), // Soft sky-blue shophouse
        V3(0.91f, 0.85f, 0.73f), // Warm sandstone beige
        V3(0.92f, 0.73f, 0.60f), // Khmer coral stucco
        V3(0.94f, 0.89f, 0.72f), // Champagne villa plaster
        V3(0.86f, 0.87f, 0.89f)  // Modern urban light-grey
    )

    fun buildChunk(map: MapData, cx: Int, cz: Int, upload: DirectUploadScratch): ChunkGpu {
        val mesh = FloatVec(16384)
        val count = buildChunkVertices(map, cx, cz, mesh)
        val cell = map.grid.cellSize
        val vbo = if (mesh.size > 0) upload.uploadNewVbo(mesh.data, mesh.size, GLES30.GL_STATIC_DRAW) else 0
        val vertCount = mesh.vertCount8
        mesh.clearAndRelease()
        return ChunkGpu(
            vbo = vbo,
            vertices = vertCount,
            buildings = count,
            x = map.grid.originX + (cx + 0.5f) * cell,
            z = map.grid.originZ + (cz + 0.5f) * cell
        )
    }

    internal fun buildChunkVertices(map: MapData, cx: Int, cz: Int, mesh: FloatVec): Int {
        var count = 0
        val px = FloatVec(64)
        val pz = FloatVec(64)
        val idxScratch = IntVec(64)
        val tris = IntVec(128)
        val uvTmp = FloatArray(4)

        fun tileUV(t: Int) {
            val col = t and 7
            uvTmp[0] = col * 0.125f + 0.0016f
            uvTmp[2] = (col + 1) * 0.125f - 0.0016f
            if (t < 8) {
                // Bottom-to-top match for upright wall tiles stored top-down in facade_atlas
                uvTmp[1] = 0.9984f
                uvTmp[3] = 0.5016f
            } else {
                uvTmp[1] = 0.4984f
                uvTmp[3] = 0.0016f
            }
        }

        val kConcrete = 8
        val kTrim = 9
        val kGold = 10
        val kRoofFlat = 11
        val kGlass = 12
        val kMetal = 13
        val kRoofTile = 14
        val kRoofZinc = 15

        map.grid.forEachInCell(cx, cz) { index ->
            val b = map.buildings[index]
            val n = b.ptCount
            if (n < 3) return@forEachInCell
            px.clear(); pz.clear()
            var cxs = 0f; var czs = 0f
            for (k in 0 until n) {
                val ptx = map.buildPtsX[b.firstPt + k]
                val ptz = map.buildPtsZ[b.firstPt + k]
                px.push(ptx); pz.push(ptz)
                cxs += ptx; czs += ptz
            }
            cxs /= n; czs /= n

            var hh = (index.toLong() * 2654435761L) and 0xFFFFFFFFL
            hh = hh xor (hh ushr 13)
            hh = (hh * 2246822519L) and 0xFFFFFFFFL
            hh = hh xor (hh ushr 15)

            var minBx = px.data[0]; var maxBx = minBx
            var minBz = pz.data[0]; var maxBz = minBz
            var area2 = 0f
            for (k in 0 until n) {
                val xk = px.data[k]; val zk = pz.data[k]
                if (xk < minBx) minBx = xk; if (xk > maxBx) maxBx = xk
                if (zk < minBz) minBz = zk; if (zk > maxBz) maxBz = zk
                val k2 = (k + 1) % n
                area2 += xk * pz.data[k2] - px.data[k2] * zk
            }
            val footprintArea = abs(area2) * 0.5f
            val cbdDist = hypot(cxs, czs)

            val bName = if (b.nameOff >= 0) map.name(b.nameOff).lowercase() else ""
            val isTemple = b.kind == BuildingKind.TEMPLE ||
                bName.contains("wat ") || bName.contains("វត្ត") || bName.contains("pagoda") ||
                bName.contains("ព្រះទីនាំង") || bName.contains("វិហារ") || bName.contains("mondop")
            val isGovHeritage = b.kind == BuildingKind.GOVERNMENT || b.kind == BuildingKind.SCHOOL ||
                bName.contains("ក្រសួង") || bName.contains("សាលារាជធានី") || bName.contains("ប្រៃសណីយ៍") ||
                bName.contains("ស្ថានីយ៍") || bName.contains("embassy") || bName.contains("ស្ថានទូត") ||
                bName.contains("chaktomuk") || bName.contains("ចតុមុខ")
            val isNamedHouse = b.kind == BuildingKind.RESIDENTIAL ||
                bName.contains("house") || bName.contains("villa") || bName.contains("ផ្ទះ")
            val isNamedTower = bName.contains("vattanac") || bName.contains("canadia") ||
                bName.contains("exchange") || bName.contains("morgan") || bName.contains("peak")

            // Real Phnom Penh urban zoning from Google Maps / Sub-Decree 42:
            val inHeritageZone = (cxs in -240f..640f && czs in -1180f..240f) || cbdDist < 340f
            val inDaunPenhCbd = (cxs in -1550f..-550f && czs in -2150f..-1180f)
            val inBkkKohPich = (cxs in -450f..1700f && czs in 240f..1450f) ||
                (cxs in 820f..1720f && czs in -220f..960f)
            val inHighRiseZone = inDaunPenhCbd || inBkkKohPich

            val hv = ((hh ushr 9) and 1023L).toInt()
            var height = b.height
            val isDefaultPlaceholder = abs(height - 10f) < 0.05f
            if (isTemple) {
                height = if (!isDefaultPlaceholder && b.height > 6f) min(b.height, 14f) else 6.8f + (hv % 3) * 1.4f
            } else if (isNamedTower) {
                height = if (!isDefaultPlaceholder && b.height > 20f) b.height else max(48f, b.levels.coerceAtLeast(24) * 3.8f)
            } else if (isGovHeritage) {
                height = if (!isDefaultPlaceholder && b.height > 12f) min(b.height, 22f) else 7.2f + (hv % 3) * 2.1f
            } else if (!isDefaultPlaceholder && b.height > 12f) {
                height = if (inHeritageZone && b.height > 24f) 14f + (hv % 4) * 2.2f else b.height
            } else if (b.levels >= 4 && !isNamedHouse) {
                val lvlH = b.levels * 3.25f
                height = if (inHeritageZone) min(lvlH, 16f) else if (inHighRiseZone) min(lvlH, 95f) else min(lvlH, 32f)
            } else {
                height = when {
                    footprintArea < 95f -> 3.8f + (hv % 4) * 1.05f
                    footprintArea < 260f -> when {
                        isNamedHouse || inHeritageZone -> 5.8f + (hv % 4) * 1.45f
                        inHighRiseZone -> 7.2f + (hv % 5) * 1.65f
                        else -> 6.0f + (hv % 4) * 1.50f
                    }
                    footprintArea < 460f -> when {
                        inHeritageZone -> 7.4f + (hv % 4) * 1.6f
                        inHighRiseZone -> 10.8f + (hv % 6) * 2.4f
                        else -> 8.5f + (hv % 5) * 1.8f
                    }
                    else -> when {
                        inHeritageZone -> 8.6f + (hv % 4) * 1.8f
                        inHighRiseZone && (hv % 5) == 0 -> 26.0f + (hv % 12) * 4.5f
                        inHighRiseZone -> 13.5f + (hv % 6) * 3.0f
                        else -> 10.5f + (hv % 5) * 2.4f
                    }
                }
            }

            val isHighRise = height > 38f
            val isCommercialMid = height > 18f && !isHighRise
            val isIndustrial = b.kind == BuildingKind.INDUSTRIAL
            val tile = when {
                isTemple -> 5
                isIndustrial -> 7
                isHighRise -> if ((hh and 1L) != 0L) 6 else 2
                isCommercialMid -> if ((hh and 1L) != 0L) 2 else 1
                isGovHeritage || inHeritageZone -> if (((hh ushr 4) and 1L) != 0L) 4 else 0
                else -> {
                    val t3 = ((hh ushr 5) % 4L).toInt()
                    when (t3) {
                        0 -> 0 // Classic Phnom Penh shophouse grilled windows + AC unit
                        1 -> 1 // Modern townhouse / apartment balcony
                        2 -> 4 // French-Khmer shuttered villa / house
                        else -> 0
                    }
                }
            }

            val shadeBase = blockTint(index)
            val isShop = b.kind == BuildingKind.SHOP || b.kind == BuildingKind.MARKET ||
                (!isTemple && !isNamedHouse && !isHighRise && !isIndustrial && footprintArea in 50f..260f && height in 5.8f..15.5f && ((hh ushr 2) and 1L) == 0L)
            val hasPitchedRoof = !isTemple && !isHighRise && height <= 13.5f &&
                (footprintArea < 360f || isNamedHouse || isGovHeritage || isIndustrial) &&
                (isNamedHouse || isGovHeritage || isIndustrial || (hh % 5L != 0L))

            val wallCol: V3
            val trimCol: V3
            val roofCol: V3
            val pitchedRoofTile: Int
            if (isTemple) {
                wallCol = V3(0.98f, 0.95f, 0.86f)
                trimCol = V3(0.98f, 0.84f, 0.34f)
                roofCol = V3(1.00f, 0.84f, 0.28f)
                pitchedRoofTile = kGold
            } else if (isGovHeritage) {
                wallCol = if (((hh ushr 4) and 1L) != 0L) V3(0.96f, 0.83f, 0.46f) else V3(0.96f, 0.92f, 0.80f)
                trimCol = V3(0.97f, 0.96f, 0.93f)
                roofCol = V3(0.80f, 0.30f, 0.18f)
                pitchedRoofTile = kRoofTile
            } else if (isIndustrial || b.kind == BuildingKind.MARKET) {
                wallCol = V3(0.84f, 0.85f, 0.86f)
                trimCol = V3(0.68f, 0.70f, 0.74f)
                roofCol = if (((hh ushr 4) and 1L) != 0L) V3(0.24f, 0.48f, 0.80f) else V3(0.76f, 0.28f, 0.22f)
                pitchedRoofTile = kRoofZinc
            } else if (isHighRise) {
                wallCol = kGlassPal[((hh ushr 11) % 6L).toInt()]
                trimCol = V3(0.22f, 0.25f, 0.30f)
                roofCol = V3(0.46f, 0.48f, 0.52f)
                pitchedRoofTile = kRoofFlat
            } else {
                wallCol = if (inHeritageZone && ((hh ushr 10) and 1L) == 0L) {
                    V3(0.96f, 0.84f, 0.48f) // Heritage district iconic Phnom Penh yellow-ochre
                } else {
                    kKhmerWallPal[((hh ushr 11) % 10L).toInt()]
                }
                trimCol = if (isCommercialMid) V3(0.34f, 0.37f, 0.42f) else V3(0.95f, 0.94f, 0.91f)
                val rp = ((hh ushr 15) % 6L).toInt()
                when (rp) {
                    0, 1, 2 -> {
                        roofCol = V3(0.84f, 0.33f, 0.20f) // Classic Khmer terracotta clay tile
                        pitchedRoofTile = kRoofTile
                    }
                    3 -> {
                        roofCol = V3(0.22f, 0.45f, 0.78f) // Royal blue Khmer house zinc roof
                        pitchedRoofTile = kRoofZinc
                    }
                    4 -> {
                        roofCol = V3(0.20f, 0.54f, 0.38f) // Emerald zinc roof
                        pitchedRoofTile = kRoofZinc
                    }
                    else -> {
                        roofCol = V3(0.56f, 0.58f, 0.62f) // Modern slate zinc roof
                        pitchedRoofTile = kRoofZinc
                    }
                }
            }
            val goldCol = V3(1.0f, 0.84f, 0.28f)

            fun faceC(
                wx0: Float, wz0: Float, wx1: Float, wz1: Float, y0: Float, y1: Float,
                nx: Float, nz: Float, off: Float, t: Int, lt: Float, col: V3
            ) {
                tileUV(t)
                val u0 = uvTmp[0]; val v0 = uvTmp[1]; val u1 = uvTmp[2]; val v1 = uvTmp[3]
                val ax0 = wx0 + nx * off; val az0 = wz0 + nz * off
                val ax1 = wx1 + nx * off; val az1 = wz1 + nz * off
                val r = lt * col.x; val g = lt * col.y; val bl = lt * col.z
                mesh.tri8(ax0, y0, az0, u0, v0, ax1, y0, az1, u1, v0, ax1, y1, az1, u1, v1, r, g, bl)
                mesh.tri8(ax0, y0, az0, u0, v0, ax1, y1, az1, u1, v1, ax0, y1, az0, u0, v1, r, g, bl)
            }

            fun face(wx0: Float, wz0: Float, wx1: Float, wz1: Float, y0: Float, y1: Float, nx: Float, nz: Float, off: Float, t: Int, lt: Float) {
                val col = when (t) {
                    kTrim -> trimCol
                    kGold -> goldCol
                    kRoofFlat, kRoofTile, kRoofZinc -> roofCol
                    else -> wallCol
                }
                faceC(wx0, wz0, wx1, wz1, y0, y1, nx, nz, off, t, lt, col)
            }

            fun ledge(wx0: Float, wz0: Float, wx1: Float, wz1: Float, y: Float, nx: Float, nz: Float, off: Float, t: Int, lt: Float) {
                tileUV(t)
                val au = (uvTmp[0] + uvTmp[2]) * 0.5f; val av = (uvTmp[1] + uvTmp[3]) * 0.5f
                val ax1 = wx1 + nx * off; val az1 = wz1 + nz * off
                val ax0 = wx0 + nx * off; val az0 = wz0 + nz * off
                val col = if (t == kGold) goldCol else trimCol
                val r = lt * col.x; val g = lt * col.y; val bl = lt * col.z
                mesh.tri8(wx0, y, wz0, au, av, wx1, y, wz1, au, av, ax1, y, az1, au, av, r, g, bl)
                mesh.tri8(wx0, y, wz0, au, av, ax1, y, az1, au, av, ax0, y, az0, au, av, r, g, bl)
            }

            fun cap(cx0: Float, cz0: Float, cx1: Float, cz1: Float, y: Float, t: Int, lt: Float, col: V3 = roofCol) {
                tileUV(t)
                val u0 = uvTmp[0]; val v0 = uvTmp[1]; val u1 = uvTmp[2]; val v1 = uvTmp[3]
                val r = lt * col.x; val g = lt * col.y; val bl = lt * col.z
                mesh.tri8(cx0, y, cz0, u0, v0, cx1, y, cz0, u1, v0, cx1, y, cz1, u1, v1, r, g, bl)
                mesh.tri8(cx0, y, cz0, u0, v0, cx1, y, cz1, u1, v1, cx0, y, cz1, u0, v1, r, g, bl)
            }

            val floors = if (isHighRise) {
                clampf(floor(height / 4.2f + 0.5f), 10f, 32f).toInt()
            } else {
                clampf(floor(height / 3.3f + 0.5f), 1f, 12f).toInt()
            }
            val fh = height / floors
            val lightTop = (0.78f + 0.22f * SUN_DIR.y) * shadeBase
            val baseLight = (0.62f + 0.38f * max(0f, SUN_DIR.x)) * shadeBase
            val lightDown = 0.34f * shadeBase
            val bayTarget = if (isHighRise) 4.4f else if (isShop) 3.4f else 3.8f

            for (k in 0 until n) {
                val k2 = (k + 1) % n
                val wx0 = px.data[k]; val wz0 = pz.data[k]
                val wx1 = px.data[k2]; val wz1 = pz.data[k2]
                var ex = wx1 - wx0; var ez = wz1 - wz0
                val len = hypot(ex, ez)
                if (len < 0.4f) continue
                ex /= len; ez /= len
                var nx = -ez; var nz = ex
                val mx = (wx0 + wx1) * 0.5f - cxs
                val mz = (wz0 + wz1) * 0.5f - czs
                if (nx * mx + nz * mz < 0f) {
                    nx = -nx; nz = -nz
                }
                val ndl = max(0f, nx * SUN_DIR.x + nz * SUN_DIR.z)
                val light = (0.64f + 0.36f * ndl) * shadeBase
                val segs = clampf(ceil(len / bayTarget), 1f, 10f).toInt()
                val awningCol = when (((hh ushr 6) % 4L).toInt()) {
                    0 -> V3(0.84f, 0.22f, 0.18f) // Khmer crimson storefront awning
                    1 -> V3(0.16f, 0.44f, 0.78f) // Blue shop canopy
                    2 -> V3(0.92f, 0.72f, 0.18f) // Warm gold shop canopy
                    else -> V3(0.20f, 0.56f, 0.34f) // Emerald street awning
                }
                val showAwning = isShop && height >= 4.2f && len >= 4.4f && footprintArea >= 42f

                for (sg in 0 until segs) {
                    val t0 = sg.toFloat() / segs
                    val t1 = (sg + 1).toFloat() / segs
                    val sx0 = wx0 + (wx1 - wx0) * t0; val sz0 = wz0 + (wz1 - wz0) * t0
                    val sx1 = wx0 + (wx1 - wx0) * t1; val sz1 = wz0 + (wz1 - wz0) * t1
                    for (f in 0 until floors) {
                        val y0 = f * fh
                        val y1 = y0 + fh
                        val winLo = y0 + (if (f == 0) (if (isShop) 0.12f else 0.72f) else 0.28f)
                        val winHi = y1 - 0.36f
                        if (winLo - y0 > 0.08f) {
                            face(sx0, sz0, sx1, sz1, y0, winLo, nx, nz, 0f, kConcrete, light * 0.92f)
                        }
                        if (winHi - winLo > 0.25f) {
                            val faceTile = if (f == 0 && (isShop || isCommercialMid || isHighRise)) {
                                if (isHighRise || isCommercialMid || (hh and 1L) == 0L) kGlass else 3
                            } else {
                                tile
                            }
                            face(sx0, sz0, sx1, sz1, winLo, winHi, nx, nz, -0.14f, faceTile, light)
                        } else {
                            face(sx0, sz0, sx1, sz1, winLo, y1, nx, nz, 0f, kConcrete, light * 0.92f)
                        }
                        face(sx0, sz0, sx1, sz1, winHi, y1, nx, nz, 0.16f, kTrim, light * 0.90f)
                        ledge(sx0, sz0, sx1, sz1, y1, nx, nz, 0.16f, kTrim, lightTop)
                        ledge(sx0, sz0, sx1, sz1, winHi, nx, nz, 0.16f, kTrim, lightDown)
                        if (f == 0 && showAwning) {
                            faceC(sx0, sz0, sx1, sz1, 2.95f, 3.25f, nx, nz, 1.35f, kTrim, light * 0.94f, awningCol)
                            ledge(sx0, sz0, sx1, sz1, 3.25f, nx, nz, 1.35f, kTrim, lightTop)
                            ledge(sx0, sz0, sx1, sz1, 2.95f, nx, nz, 1.35f, kTrim, lightDown)
                        }
                    }
                }
                if (!hasPitchedRoof) {
                    val ph = min(0.95f, max(0.45f, fh * 0.26f))
                    face(wx0, wz0, wx1, wz1, height, height + ph, nx, nz, 0f, kTrim, light * 0.96f)
                    ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, 0.22f, kTrim, lightTop)
                    ledge(wx0, wz0, wx1, wz1, height + ph, nx, nz, -0.22f, kTrim, lightTop)
                }
            }

            if (hasPitchedRoof) {
                tileUV(pitchedRoofTile)
                val ru0 = uvTmp[0]; val rv0 = uvTmp[1]; val ru1 = uvTmp[2]; val rv1 = uvTmp[3]
                val spanX = max(1f, maxBx - minBx)
                val spanZ = max(1f, maxBz - minBz)
                val ridgeH = clampf(min(spanX, spanZ) * 0.25f, 1.40f, 3.6f)
                val ridgeY = height + ridgeH
                val eaveY = height - 0.10f
                val alongX = spanX >= spanZ
                val ridgeHalf = max(0f, abs(spanX - spanZ) * 0.42f)

                for (k in 0 until n) {
                    val k2 = (k + 1) % n
                    val wx0 = px.data[k]; val wz0 = pz.data[k]
                    val wx1 = px.data[k2]; val wz1 = pz.data[k2]
                    val ex0 = cxs + (wx0 - cxs) * 1.09f; val ez0 = czs + (wz0 - czs) * 1.09f
                    val ex1 = cxs + (wx1 - cxs) * 1.09f; val ez1 = czs + (wz1 - czs) * 1.09f

                    val edx = wx1 - wx0; val edz = wz1 - wz0
                    val elen = hypot(edx, edz)
                    if (elen < 0.2f) continue
                    var rnx = -edz / elen; var rnz = edx / elen
                    if (rnx * ((wx0 + wx1) * 0.5f - cxs) + rnz * ((wz0 + wz1) * 0.5f - czs) < 0f) {
                        rnx = -rnx; rnz = -rnz
                    }
                    val rLt = (0.76f + 0.24f * max(0.18f, rnx * SUN_DIR.x + rnz * SUN_DIR.z + 0.35f * SUN_DIR.y)) * shadeBase
                    val rr = rLt * roofCol.x; val rg = rLt * roofCol.y; val rb = rLt * roofCol.z

                    val rx0: Float; val rz0: Float; val rx1: Float; val rz1: Float
                    if (alongX) {
                        rx0 = clampf(wx0, cxs - ridgeHalf, cxs + ridgeHalf)
                        rx1 = clampf(wx1, cxs - ridgeHalf, cxs + ridgeHalf)
                        rz0 = czs; rz1 = czs
                    } else {
                        rx0 = cxs; rx1 = cxs
                        rz0 = clampf(wz0, czs - ridgeHalf, czs + ridgeHalf)
                        rz1 = clampf(wz1, czs - ridgeHalf, czs + ridgeHalf)
                    }
                    val rSegs = clampf(ceil(elen / 3.8f), 1f, 5f).toInt()
                    for (rs in 0 until rSegs) {
                        val f0 = rs.toFloat() / rSegs
                        val f1 = (rs + 1).toFloat() / rSegs
                        val qex0 = ex0 + (ex1 - ex0) * f0; val qez0 = ez0 + (ez1 - ez0) * f0
                        val qex1 = ex0 + (ex1 - ex0) * f1; val qez1 = ez0 + (ez1 - ez0) * f1
                        val qrx0 = rx0 + (rx1 - rx0) * f0; val qrz0 = rz0 + (rz1 - rz0) * f0
                        val qrx1 = rx0 + (rx1 - rx0) * f1; val qrz1 = rz0 + (rz1 - rz0) * f1
                        if (abs(qrx1 - qrx0) + abs(qrz1 - qrz0) > 0.08f) {
                            mesh.tri8(qex0, eaveY, qez0, ru0, rv0, qex1, eaveY, qez1, ru1, rv0, qrx1, ridgeY, qrz1, ru1, rv1, rr, rg, rb)
                            mesh.tri8(qex0, eaveY, qez0, ru0, rv0, qrx1, ridgeY, qrz1, ru1, rv1, qrx0, ridgeY, qrz0, ru0, rv1, rr, rg, rb)
                        } else {
                            val ruMid = (ru0 + ru1) * 0.5f
                            mesh.tri8(qex0, eaveY, qez0, ru0, rv0, qex1, eaveY, qez1, ru1, rv0, qrx0, ridgeY, qrz0, ruMid, rv1, rr, rg, rb)
                        }
                    }
                }
            } else if (!isTemple) {
                triangulate(px, pz, idxScratch, tris)
                tileUV(kRoofFlat)
                val ru0 = uvTmp[0]; val rv0 = uvTmp[1]; val ru1 = uvTmp[2]; val rv1 = uvTmp[3]
                val spanX = max(4f, maxBx - minBx)
                val spanZ = max(4f, maxBz - minBz)
                val du = ru1 - ru0
                val dv = rv1 - rv0
                var t = 0
                while (t + 2 < tris.size) {
                    for (c in 0 until 3) {
                        val i = tris.data[t + c]
                        val vx = px.data[i]; val vz = pz.data[i]
                        val ux = clampf((vx - minBx) / spanX, 0f, 1f)
                        val vzN = clampf((vz - minBz) / spanZ, 0f, 1f)
                        mesh.push8(
                            vx, height, vz,
                            ru0 + ux * du, rv0 + vzN * dv,
                            lightTop * roofCol.x, lightTop * roofCol.y, lightTop * roofCol.z
                        )
                    }
                    t += 3
                }
            }

            val prop = ((hh ushr 7) and 3L).toInt()
            if (!isTemple && !hasPitchedRoof && height > 6.5f) {
                if (prop == 0) {
                    val r = 0.85f; val th = 1.65f; val sidesCnt = 8
                    val tankCol = V3(0.86f, 0.88f, 0.90f)
                    for (i in 0 until sidesCnt) {
                        val a0 = 6.2831853f * i / sidesCnt
                        val a1 = 6.2831853f * (i + 1) / sidesCnt
                        val am = (a0 + a1) * 0.5f
                        faceC(cxs + cos(a0) * r, czs + sin(a0) * r, cxs + cos(a1) * r, czs + sin(a1) * r, height, height + th, cos(am), sin(am), 0f, kMetal, lightTop * 0.95f, tankCol)
                    }
                    tileUV(kMetal)
                    val au = (uvTmp[0] + uvTmp[2]) * 0.5f; val av = (uvTmp[1] + uvTmp[3]) * 0.5f
                    for (i in 0 until sidesCnt) {
                        val a0 = 6.2831853f * i / sidesCnt
                        val a1 = 6.2831853f * (i + 1) / sidesCnt
                        mesh.tri8(
                            cxs, height + th, czs, au, av,
                            cxs + cos(a0) * r, height + th, czs + sin(a0) * r, au, av,
                            cxs + cos(a1) * r, height + th, czs + sin(a1) * r, au, av,
                            lightTop * tankCol.x, lightTop * tankCol.y, lightTop * tankCol.z
                        )
                    }
                } else if (prop == 1 && height > 12f) {
                    val bw = 3.2f; val bd = 2.6f; val bh = 1.5f
                    val ox = cxs + 1.5f; val oz = czs - 1.2f
                    val x0 = ox - bw * 0.5f; val x1 = ox + bw * 0.5f
                    val z0 = oz - bd * 0.5f; val z1 = oz + bd * 0.5f
                    val metalCol = V3(0.76f, 0.78f, 0.82f)
                    faceC(x0, z0, x1, z0, height, height + bh, 0f, -1f, 0f, kMetal, baseLight * 0.92f, metalCol)
                    faceC(x1, z0, x1, z1, height, height + bh, 1f, 0f, 0f, kMetal, baseLight * 0.75f, metalCol)
                    faceC(x1, z1, x0, z1, height, height + bh, 0f, 1f, 0f, kMetal, baseLight * 1.02f, metalCol)
                    faceC(x0, z1, x0, z0, height, height + bh, -1f, 0f, 0f, kMetal, baseLight * 0.80f, metalCol)
                    cap(x0, z0, x1, z1, height + bh, kMetal, lightTop, metalCol)
                }
            }

            if (isTemple) {
                var yy = height
                var kx = 1f
                for (tier in 0 until 3) {
                    val th = 1.9f
                    val over = 0.85f - tier * 0.15f
                    for (k in 0 until n) {
                        val k2 = (k + 1) % n
                        val ax0 = cxs + (px.data[k] - cxs) * kx
                        val az0 = czs + (pz.data[k] - czs) * kx
                        val ax1 = cxs + (px.data[k2] - cxs) * kx
                        val az1 = czs + (pz.data[k2] - czs) * kx
                        var ex = ax1 - ax0; var ez = az1 - az0
                        val len = hypot(ex, ez)
                        if (len < 0.3f) continue
                        ex /= len; ez /= len
                        var nx = -ez; var nz = ex
                        if (nx * (ax0 - cxs) + nz * (az0 - czs) < 0f) {
                            nx = -nx; nz = -nz
                        }
                        val ndl = max(0f, nx * SUN_DIR.x + nz * SUN_DIR.z)
                        val lt = (0.62f + 0.38f * ndl) * shadeBase
                        face(ax0, az0, ax1, az1, yy, yy + th, nx, nz, over, kGold, lt)
                        ledge(ax0, az0, ax1, az1, yy + th, nx, nz, over, kGold, lightTop)
                    }
                    yy += th
                    kx *= 0.80f
                }
                val sr = 0.9f
                for (i in 0 until 4) {
                    val a0 = 1.5707963f * i; val a1 = 1.5707963f * (i + 1)
                    val am = (a0 + a1) * 0.5f
                    face(cxs + cos(a0) * sr, czs + sin(a0) * sr, cxs + cos(a1) * sr, czs + sin(a1) * sr, yy, yy + 4.5f, cos(am), sin(am), 0f, kGold, lightTop)
                }
            }
            count++
        }
        return count
    }
}
