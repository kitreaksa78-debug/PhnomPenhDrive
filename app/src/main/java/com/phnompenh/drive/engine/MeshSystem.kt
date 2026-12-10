package com.phnompenh.drive.engine

import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

const val VERTEX_PBR_FLOATS = 15
const val VERTEX_PBR_BYTES = VERTEX_PBR_FLOATS * 4

fun matTransformPoint(m: M4, p: V3): V3 {
    val a = m.m
    return V3(
        a[0] * p.x + a[4] * p.y + a[8] * p.z + a[12],
        a[1] * p.x + a[5] * p.y + a[9] * p.z + a[13],
        a[2] * p.x + a[6] * p.y + a[10] * p.z + a[14]
    )
}

fun matTransformDir(m: M4, d: V3): V3 {
    val a = m.m
    return normalize(
        V3(
            a[0] * d.x + a[4] * d.y + a[8] * d.z,
            a[1] * d.x + a[5] * d.y + a[9] * d.z,
            a[2] * d.x + a[6] * d.y + a[10] * d.z
        )
    )
}

data class PbrMat(
    val albedo: V3 = V3(0.8f, 0.8f, 0.8f),
    var rough: Float = 0.6f,
    var metal: Float = 0f,
    var ao: Float = 1f,
    var emissive: Float = 0f
)

object Materials {
    fun carPaint(rgb: V3) = PbrMat(rgb, 0.14f, 0.14f, 1f, 0f)
    fun chrome() = PbrMat(V3(0.88f, 0.90f, 0.92f), 0.10f, 0.96f, 1f, 0f)
    fun darkTrim() = PbrMat(V3(0.10f, 0.11f, 0.12f), 0.58f, 0.08f, 0.92f, 0f)
    fun tireRubber() = PbrMat(V3(0.08f, 0.08f, 0.09f), 0.86f, 0f, 0.82f, 0f)
    fun alloyRim() = PbrMat(V3(0.72f, 0.74f, 0.78f), 0.22f, 0.88f, 0.95f, 0f)
    fun glass() = PbrMat(V3(0.16f, 0.24f, 0.30f), 0.06f, 0.15f, 1f, 0f)
    fun interiorSeat() = PbrMat(V3(0.18f, 0.16f, 0.15f), 0.75f, 0f, 0.70f, 0f)
    fun headlight() = PbrMat(V3(1f, 0.96f, 0.84f), 0.08f, 0.10f, 1f, 2.2f)
    fun brakeLight() = PbrMat(V3(0.95f, 0.10f, 0.08f), 0.12f, 0.10f, 1f, 1.8f)
    fun concrete(rgb: V3 = V3(0.58f, 0.56f, 0.53f)) = PbrMat(rgb, 0.84f, 0f, 0.94f, 0f)
    fun asphalt() = PbrMat(V3(0.15f, 0.15f, 0.16f), 0.88f, 0f, 0.95f, 0f)
    fun gold() = PbrMat(V3(0.94f, 0.74f, 0.22f), 0.22f, 0.92f, 1f, 0f)
    fun terracotta() = PbrMat(V3(0.68f, 0.30f, 0.20f), 0.76f, 0f, 0.94f, 0f)
    fun wood(rgb: V3 = V3(0.42f, 0.26f, 0.14f)) = PbrMat(rgb, 0.74f, 0f, 0.92f, 0f)
    fun stone(rgb: V3 = V3(0.66f, 0.62f, 0.55f)) = PbrMat(rgb, 0.82f, 0f, 0.92f, 0f)
    fun foliage(rgb: V3 = V3(0.16f, 0.42f, 0.14f)) = PbrMat(rgb, 0.72f, 0f, 0.88f, 0f)
    fun bark() = PbrMat(V3(0.30f, 0.22f, 0.16f), 0.90f, 0f, 0.86f, 0f)
    fun skin(rgb: V3 = V3(0.72f, 0.54f, 0.40f)) = PbrMat(rgb, 0.56f, 0f, 0.96f, 0f)
    fun fabric(rgb: V3) = PbrMat(rgb, 0.86f, 0f, 0.92f, 0f)
    fun steel() = PbrMat(V3(0.45f, 0.48f, 0.52f), 0.34f, 0.85f, 0.95f, 0f)
    fun neonSign(rgb: V3) = PbrMat(rgb, 0.30f, 0f, 1f, 2.0f)
}

data class CollisionBox(
    val center: V3 = V3(),
    val halfExtents: V3 = V3(1f, 1f, 1f)
)

class MeshData {
    var verts: FloatArray = FloatArray(0)
    var vertCount: Int = 0
    var indices: IntArray = IntArray(0)
    var idxCount: Int = 0
    var boundsMin: V3 = V3()
    var boundsMax: V3 = V3()
    var boundRadius: Float = 0f

    fun clear() {
        vertCount = 0
        idxCount = 0
        boundsMin = V3()
        boundsMax = V3()
        boundRadius = 0f
    }

    fun empty(): Boolean = vertCount == 0 || idxCount == 0
    fun triangleCount(): Int = idxCount / 3

    fun ensureVertCapacity(neededVerts: Int) {
        val neededFloats = neededVerts * VERTEX_PBR_FLOATS
        if (verts.size < neededFloats) {
            val newCap = max(neededFloats, max(64 * VERTEX_PBR_FLOATS, verts.size * 2))
            verts = verts.copyOf(newCap)
        }
    }

    fun ensureIndexCapacity(neededIndices: Int) {
        if (indices.size < neededIndices) {
            val newCap = max(neededIndices, max(128, indices.size * 2))
            indices = indices.copyOf(newCap)
        }
    }

    fun addVertex(
        px: Float, py: Float, pz: Float,
        nx: Float, ny: Float, nz: Float,
        u: Float, v: Float,
        r: Float, g: Float, b: Float,
        rough: Float, metal: Float, ao: Float, emissive: Float
    ): Int {
        val idx = vertCount
        ensureVertCapacity(idx + 1)
        val o = idx * VERTEX_PBR_FLOATS
        val arr = verts
        arr[o] = px; arr[o + 1] = py; arr[o + 2] = pz
        arr[o + 3] = nx; arr[o + 4] = ny; arr[o + 5] = nz
        arr[o + 6] = u; arr[o + 7] = v
        arr[o + 8] = r; arr[o + 9] = g; arr[o + 10] = b
        arr[o + 11] = rough; arr[o + 12] = metal; arr[o + 13] = ao; arr[o + 14] = emissive
        vertCount = idx + 1
        return idx
    }

    fun addIndex(i: Int) {
        ensureIndexCapacity(idxCount + 1)
        indices[idxCount++] = i
    }

    fun addTriIndices(a: Int, b: Int, c: Int) {
        ensureIndexCapacity(idxCount + 3)
        val arr = indices
        var k = idxCount
        arr[k++] = a
        arr[k++] = b
        arr[k++] = c
        idxCount = k
    }

    fun computeBounds() {
        if (vertCount == 0) {
            boundsMin = V3()
            boundsMax = V3()
            boundRadius = 0f
            return
        }
        var minX = verts[0]; var minY = verts[1]; var minZ = verts[2]
        var maxX = minX; var maxY = minY; var maxZ = minZ
        for (i in 0 until vertCount) {
            val o = i * VERTEX_PBR_FLOATS
            val x = verts[o]; val y = verts[o + 1]; val z = verts[o + 2]
            if (x < minX) minX = x; if (x > maxX) maxX = x
            if (y < minY) minY = y; if (y > maxY) maxY = y
            if (z < minZ) minZ = z; if (z > maxZ) maxZ = z
        }
        boundsMin = V3(minX, minY, minZ)
        boundsMax = V3(maxX, maxY, maxZ)
        val cx = (minX + maxX) * 0.5f
        val cy = (minY + maxY) * 0.5f
        val cz = (minZ + maxZ) * 0.5f
        var maxR2 = 0f
        for (i in 0 until vertCount) {
            val o = i * VERTEX_PBR_FLOATS
            val dx = verts[o] - cx
            val dy = verts[o + 1] - cy
            val dz = verts[o + 2] - cz
            val r2 = dx * dx + dy * dy + dz * dz
            if (r2 > maxR2) maxR2 = r2
        }
        boundRadius = sqrt(maxR2)
    }

    fun appendTransformed(src: MeshData, transform: M4, overrideMat: PbrMat? = null) {
        if (src.empty()) return
        val baseIdx = vertCount
        ensureVertCapacity(baseIdx + src.vertCount)
        ensureIndexCapacity(idxCount + src.idxCount)
        val m = transform.m
        val sArr = src.verts
        for (i in 0 until src.vertCount) {
            val o = i * VERTEX_PBR_FLOATS
            val vx = sArr[o]; val vy = sArr[o + 1]; val vz = sArr[o + 2]
            val nx = sArr[o + 3]; val ny = sArr[o + 4]; val nz = sArr[o + 5]
            val px = m[0] * vx + m[4] * vy + m[8] * vz + m[12]
            val py = m[1] * vx + m[5] * vy + m[9] * vz + m[13]
            val pz = m[2] * vx + m[6] * vy + m[10] * vz + m[14]
            var tx = m[0] * nx + m[4] * ny + m[8] * nz
            var ty = m[1] * nx + m[5] * ny + m[9] * nz
            var tz = m[2] * nx + m[6] * ny + m[10] * nz
            val nl = sqrt(tx * tx + ty * ty + tz * tz)
            if (nl > 1e-6f) {
                val inv = 1f / nl
                tx *= inv; ty *= inv; tz *= inv
            }
            val r: Float; val g: Float; val b: Float
            val rough: Float; val metal: Float; val ao: Float; val emis: Float
            if (overrideMat != null) {
                r = overrideMat.albedo.x; g = overrideMat.albedo.y; b = overrideMat.albedo.z
                rough = overrideMat.rough; metal = overrideMat.metal; ao = overrideMat.ao; emis = overrideMat.emissive
            } else {
                r = sArr[o + 8]; g = sArr[o + 9]; b = sArr[o + 10]
                rough = sArr[o + 11]; metal = sArr[o + 12]; ao = sArr[o + 13]; emis = sArr[o + 14]
            }
            addVertex(px, py, pz, tx, ty, tz, sArr[o + 6], sArr[o + 7], r, g, b, rough, metal, ao, emis)
        }
        val si = src.indices
        for (k in 0 until src.idxCount) {
            addIndex(baseIdx + si[k])
        }
    }
}

object MeshLODLevel {
    const val LOD0 = 0
    const val LOD1 = 1
    const val LOD2 = 2
    const val LOD3 = 3
    const val LOD_COUNT = 4
}

class LODGroup(var name: String = "") {
    val lods: Array<MeshData> = Array(MeshLODLevel.LOD_COUNT) { MeshData() }
    var collision: CollisionBox = CollisionBox()
    val lodDistances: FloatArray = floatArrayOf(45f, 120f, 260f)

    fun selectLOD(dist: Float): Int = when {
        dist < lodDistances[0] -> MeshLODLevel.LOD0
        dist < lodDistances[1] -> MeshLODLevel.LOD1
        dist < lodDistances[2] -> MeshLODLevel.LOD2
        else -> MeshLODLevel.LOD3
    }

    fun meshForDistance(dist: Float): MeshData {
        var lvl = selectLOD(dist)
        while (lvl > 0 && lods[lvl].empty()) lvl--
        return lods[lvl]
    }
}

class MeshBuilder(private val mesh: MeshData) {
    private var mat: PbrMat = PbrMat()

    fun setMaterial(m: PbrMat) {
        mat = m
    }

    fun setAO(ao: Float) {
        mat = mat.copy(ao = ao)
    }

    private fun emitVert(p: V3, n: V3, u: Float, v: Float, aoScale: Float = 1f): Int =
        mesh.addVertex(
            p.x, p.y, p.z,
            n.x, n.y, n.z,
            u, v,
            mat.albedo.x, mat.albedo.y, mat.albedo.z,
            mat.rough, mat.metal, clampf(mat.ao * aoScale, 0.05f, 1f), mat.emissive
        )

    fun addTri(
        a: V3, b: V3, c: V3, normal: V3,
        ua: Float = 0f, va: Float = 0f,
        ub: Float = 1f, vb: Float = 0f,
        uc: Float = 0.5f, vc: Float = 1f
    ) {
        val n = normalize(normal)
        val i0 = emitVert(a, n, ua, va)
        val i1 = emitVert(b, n, ub, vb)
        val i2 = emitVert(c, n, uc, vc)
        mesh.addTriIndices(i0, i1, i2)
    }

    fun addQuad(
        a: V3, b: V3, c: V3, d: V3, normal: V3,
        u0: Float = 0f, v0: Float = 0f, u1: Float = 1f, v1: Float = 1f
    ) {
        val n = normalize(normal)
        val i0 = emitVert(a, n, u0, v0)
        val i1 = emitVert(b, n, u1, v0)
        val i2 = emitVert(c, n, u1, v1)
        val i3 = emitVert(d, n, u0, v1)
        mesh.addTriIndices(i0, i1, i2)
        mesh.addTriIndices(i0, i2, i3)
    }

    fun addBox(center: V3, size: V3, xform: M4? = null) {
        val h = size * 0.5f
        fun tp(x: Float, y: Float, z: Float): V3 {
            val q = V3(center.x + x, center.y + y, center.z + z)
            return if (xform != null) matTransformPoint(xform, q) else q
        }
        fun tn(x: Float, y: Float, z: Float): V3 {
            val n = V3(x, y, z)
            return if (xform != null) matTransformDir(xform, n) else n
        }

        addQuad(tp(-h.x, -h.y, h.z), tp(h.x, -h.y, h.z), tp(h.x, h.y, h.z), tp(-h.x, h.y, h.z), tn(0f, 0f, 1f))
        addQuad(tp(h.x, -h.y, -h.z), tp(-h.x, -h.y, -h.z), tp(-h.x, h.y, -h.z), tp(h.x, h.y, -h.z), tn(0f, 0f, -1f))
        addQuad(tp(h.x, -h.y, h.z), tp(h.x, -h.y, -h.z), tp(h.x, h.y, -h.z), tp(h.x, h.y, h.z), tn(1f, 0f, 0f))
        addQuad(tp(-h.x, -h.y, -h.z), tp(-h.x, -h.y, h.z), tp(-h.x, h.y, h.z), tp(-h.x, h.y, -h.z), tn(-1f, 0f, 0f))
        addQuad(tp(-h.x, h.y, h.z), tp(h.x, h.y, h.z), tp(h.x, h.y, -h.z), tp(-h.x, h.y, -h.z), tn(0f, 1f, 0f))
        addQuad(tp(-h.x, -h.y, -h.z), tp(h.x, -h.y, -h.z), tp(h.x, -h.y, h.z), tp(-h.x, -h.y, h.z), tn(0f, -1f, 0f))
    }

    fun addBeveledBox(center: V3, size: V3, bevel: Float, xform: M4? = null) {
        val b = min(min(bevel, size.x * 0.22f), min(size.y * 0.22f, size.z * 0.22f))
        if (b <= 0.002f) {
            addBox(center, size, xform)
            return
        }
        val h = size * 0.5f
        val ihx = h.x - b; val ihy = h.y - b; val ihz = h.z - b
        fun tp(x: Float, y: Float, z: Float): V3 {
            val q = V3(center.x + x, center.y + y, center.z + z)
            return if (xform != null) matTransformPoint(xform, q) else q
        }
        fun tn(x: Float, y: Float, z: Float): V3 {
            val n = V3(x, y, z)
            return if (xform != null) matTransformDir(xform, n) else n
        }

        // 6 inset faces
        addQuad(tp(-ihx, -ihy, h.z), tp(ihx, -ihy, h.z), tp(ihx, ihy, h.z), tp(-ihx, ihy, h.z), tn(0f, 0f, 1f))
        addQuad(tp(ihx, -ihy, -h.z), tp(-ihx, -ihy, -h.z), tp(-ihx, ihy, -h.z), tp(ihx, ihy, -h.z), tn(0f, 0f, -1f))
        addQuad(tp(h.x, -ihy, ihz), tp(h.x, -ihy, -ihz), tp(h.x, ihy, -ihz), tp(h.x, ihy, ihz), tn(1f, 0f, 0f))
        addQuad(tp(-h.x, -ihy, -ihz), tp(-h.x, -ihy, ihz), tp(-h.x, ihy, ihz), tp(-h.x, ihy, -ihz), tn(-1f, 0f, 0f))
        addQuad(tp(-ihx, h.y, ihz), tp(ihx, h.y, ihz), tp(ihx, h.y, -ihz), tp(-ihx, h.y, -ihz), tn(0f, 1f, 0f))
        addQuad(tp(-ihx, -h.y, -ihz), tp(ihx, -h.y, -ihz), tp(ihx, -h.y, ihz), tp(-ihx, -h.y, ihz), tn(0f, -1f, 0f))

        // Top 4 edges
        addQuad(tp(-ihx, ihy, h.z), tp(ihx, ihy, h.z), tp(ihx, h.y, ihz), tp(-ihx, h.y, ihz), tn(0f, 0.707f, 0.707f))
        addQuad(tp(ihx, ihy, -h.z), tp(-ihx, ihy, -h.z), tp(-ihx, h.y, -ihz), tp(ihx, h.y, -ihz), tn(0f, 0.707f, -0.707f))
        addQuad(tp(h.x, ihy, ihz), tp(h.x, ihy, -ihz), tp(ihx, h.y, -ihz), tp(ihx, h.y, ihz), tn(0.707f, 0.707f, 0f))
        addQuad(tp(-h.x, ihy, -ihz), tp(-h.x, ihy, ihz), tp(-ihx, h.y, ihz), tp(-ihx, h.y, -ihz), tn(-0.707f, 0.707f, 0f))

        // Bottom 4 edges
        addQuad(tp(-ihx, -h.y, ihz), tp(ihx, -h.y, ihz), tp(ihx, -ihy, h.z), tp(-ihx, -ihy, h.z), tn(0f, -0.707f, 0.707f))
        addQuad(tp(ihx, -h.y, -ihz), tp(-ihx, -h.y, -ihz), tp(-ihx, -ihy, -h.z), tp(ihx, -ihy, -h.z), tn(0f, -0.707f, -0.707f))
        addQuad(tp(ihx, -h.y, ihz), tp(ihx, -h.y, -ihz), tp(h.x, -ihy, -ihz), tp(h.x, -ihy, ihz), tn(0.707f, -0.707f, 0f))
        addQuad(tp(-h.x, -ihy, -ihz), tp(-ihx, -h.y, -ihz), tp(-ihx, -h.y, ihz), tp(-h.x, -ihy, ihz), tn(-0.707f, -0.707f, 0f))

        // Vertical 4 edges
        addQuad(tp(ihx, -ihy, h.z), tp(h.x, -ihy, ihz), tp(h.x, ihy, ihz), tp(ihx, ihy, h.z), tn(0.707f, 0f, 0.707f))
        addQuad(tp(h.x, -ihy, -ihz), tp(ihx, -ihy, -h.z), tp(ihx, ihy, -h.z), tp(h.x, ihy, -ihz), tn(0.707f, 0f, -0.707f))
        addQuad(tp(-h.x, -ihy, ihz), tp(-ihx, -ihy, h.z), tp(-ihx, ihy, h.z), tp(-h.x, ihy, ihz), tn(-0.707f, 0f, 0.707f))
        addQuad(tp(-ihx, -ihy, -h.z), tp(-h.x, -ihy, -ihz), tp(-h.x, ihy, -ihz), tp(-ihx, ihy, -h.z), tn(-0.707f, 0f, -0.707f))

        // 8 corner triangles
        val signs = intArrayOf(-1, 1)
        for (sx in signs) {
            for (sy in signs) {
                for (sz in signs) {
                    val vx = tp(sx * h.x, sy * ihy, sz * ihz)
                    val vy = tp(sx * ihx, sy * h.y, sz * ihz)
                    val vz = tp(sx * ihx, sy * ihy, sz * h.z)
                    val cn = tn(sx.toFloat(), sy.toFloat(), sz.toFloat())
                    if (sx * sy * sz > 0) addTri(vx, vy, vz, cn) else addTri(vx, vz, vy, cn)
                }
            }
        }
    }

    fun addCylinder(
        baseCenter: V3,
        rBottom: Float,
        rTop: Float,
        height: Float,
        segmentsIn: Int,
        capBottom: Boolean = true,
        capTop: Boolean = true,
        xform: M4? = null
    ) {
        val segments = max(3, segmentsIn)
        fun tp(p: V3): V3 = if (xform != null) matTransformPoint(xform, p) else p
        fun tn(n: V3): V3 = if (xform != null) matTransformDir(xform, n) else n

        val dr = rBottom - rTop
        val slopeLen = sqrt(dr * dr + height * height)
        val ny = if (slopeLen > 1e-5f) dr / slopeLen else 0f
        val nr = if (slopeLen > 1e-5f) height / slopeLen else 1f

        val baseV = mesh.vertCount
        for (i in 0..segments) {
            val u = i.toFloat() / segments
            val a = u * TWO_PI_F
            val ca = cos(a); val sa = sin(a)
            val n = tn(V3(ca * nr, ny, sa * nr))
            val pb = tp(V3(baseCenter.x + ca * rBottom, baseCenter.y, baseCenter.z + sa * rBottom))
            val pt = tp(V3(baseCenter.x + ca * rTop, baseCenter.y + height, baseCenter.z + sa * rTop))
            emitVert(pb, n, u, 0f)
            emitVert(pt, n, u, 1f)
        }
        for (i in 0 until segments) {
            val b0 = baseV + i * 2
            val t0 = b0 + 1
            val b1 = b0 + 2
            val t1 = b0 + 3
            mesh.addTriIndices(b0, t0, t1)
            mesh.addTriIndices(b0, t1, b1)
        }

        if (capTop && rTop > 0.001f) {
            val tc = tp(V3(baseCenter.x, baseCenter.y + height, baseCenter.z))
            val tnTop = tn(V3(0f, 1f, 0f))
            val cIdx = emitVert(tc, tnTop, 0.5f, 0.5f)
            for (i in 0 until segments) {
                val a0 = (i.toFloat() / segments) * TWO_PI_F
                val a1 = ((i + 1).toFloat() / segments) * TWO_PI_F
                val p0 = tp(V3(baseCenter.x + cos(a0) * rTop, baseCenter.y + height, baseCenter.z + sin(a0) * rTop))
                val p1 = tp(V3(baseCenter.x + cos(a1) * rTop, baseCenter.y + height, baseCenter.z + sin(a1) * rTop))
                val v0 = emitVert(p0, tnTop, 0.5f + 0.5f * cos(a0), 0.5f + 0.5f * sin(a0))
                val v1 = emitVert(p1, tnTop, 0.5f + 0.5f * cos(a1), 0.5f + 0.5f * sin(a1))
                mesh.addTriIndices(cIdx, v1, v0)
            }
        }

        if (capBottom && rBottom > 0.001f) {
            val bc = tp(baseCenter)
            val bn = tn(V3(0f, -1f, 0f))
            val cIdx = emitVert(bc, bn, 0.5f, 0.5f)
            for (i in 0 until segments) {
                val a0 = (i.toFloat() / segments) * TWO_PI_F
                val a1 = ((i + 1).toFloat() / segments) * TWO_PI_F
                val p0 = tp(V3(baseCenter.x + cos(a0) * rBottom, baseCenter.y, baseCenter.z + sin(a0) * rBottom))
                val p1 = tp(V3(baseCenter.x + cos(a1) * rBottom, baseCenter.y, baseCenter.z + sin(a1) * rBottom))
                val v0 = emitVert(p0, bn, 0.5f + 0.5f * cos(a0), 0.5f + 0.5f * sin(a0))
                val v1 = emitVert(p1, bn, 0.5f + 0.5f * cos(a1), 0.5f + 0.5f * sin(a1))
                mesh.addTriIndices(cIdx, v0, v1)
            }
        }
    }

    fun addWheel(center: V3, radius: Float, width: Float, segmentsIn: Int, rimRatio: Float = 0.58f, spokes: Int = 5) {
        val segments = max(8, segmentsIn)
        val hw = width * 0.5f
        val hwTread = hw * 0.82f
        val rShoulder = radius * 0.94f
        val rRim = radius * rimRatio
        val rHub = radius * 0.20f
        val rDisc = rRim * 0.72f

        setMaterial(Materials.tireRubber())
        for (i in 0 until segments) {
            val a0 = (i.toFloat() / segments) * TWO_PI_F
            val a1 = ((i + 1).toFloat() / segments) * TWO_PI_F
            val c0 = cos(a0); val s0 = sin(a0)
            val c1 = cos(a1); val s1 = sin(a1)
            val am = (a0 + a1) * 0.5f
            val nRad = normalize(V3(0f, sin(am), cos(am)))

            val t00 = center + V3(-hwTread, s0 * radius, c0 * radius)
            val t01 = center + V3(hwTread, s0 * radius, c0 * radius)
            val t11 = center + V3(hwTread, s1 * radius, c1 * radius)
            val t10 = center + V3(-hwTread, s1 * radius, c1 * radius)
            addQuad(t00, t01, t11, t10, nRad, 0f, i.toFloat() / segments, 1f, (i + 1).toFloat() / segments)

            val s0L = center + V3(-hw, s0 * rShoulder, c0 * rShoulder)
            val s1L = center + V3(-hw, s1 * rShoulder, c1 * rShoulder)
            addQuad(s0L, t00, t10, s1L, normalize(V3(-0.6f, nRad.y * 0.8f, nRad.z * 0.8f)))

            val s0R = center + V3(hw, s0 * rShoulder, c0 * rShoulder)
            val s1R = center + V3(hw, s1 * rShoulder, c1 * rShoulder)
            addQuad(t01, s0R, s1R, t11, normalize(V3(0.6f, nRad.y * 0.8f, nRad.z * 0.8f)))

            val r0L = center + V3(-hw * 0.94f, s0 * rRim, c0 * rRim)
            val r1L = center + V3(-hw * 0.94f, s1 * rRim, c1 * rRim)
            addQuad(r0L, s0L, s1L, r1L, V3(-1f, 0f, 0f))

            val r0R = center + V3(hw * 0.94f, s0 * rRim, c0 * rRim)
            val r1R = center + V3(hw * 0.94f, s1 * rRim, c1 * rRim)
            addQuad(s0R, r0R, r1R, s1R, V3(1f, 0f, 0f))
        }

        setMaterial(Materials.alloyRim())
        for (i in 0 until segments) {
            val a0 = (i.toFloat() / segments) * TWO_PI_F
            val a1 = ((i + 1).toFloat() / segments) * TWO_PI_F
            val c0 = cos(a0); val s0 = sin(a0)
            val c1 = cos(a1); val s1 = sin(a1)
            val nIn = normalize(V3(0f, -sin((a0 + a1) * 0.5f), -cos((a0 + a1) * 0.5f)))

            val r0L = center + V3(-hw * 0.94f, s0 * rRim, c0 * rRim)
            val r1L = center + V3(-hw * 0.94f, s1 * rRim, c1 * rRim)
            val d0L = center + V3(-hw * 0.56f, s0 * rRim * 0.92f, c0 * rRim * 0.92f)
            val d1L = center + V3(-hw * 0.56f, s1 * rRim * 0.92f, c1 * rRim * 0.92f)
            addQuad(d0L, r0L, r1L, d1L, nIn)

            val r0R = center + V3(hw * 0.94f, s0 * rRim, c0 * rRim)
            val r1R = center + V3(hw * 0.94f, s1 * rRim, c1 * rRim)
            val d0R = center + V3(hw * 0.56f, s0 * rRim * 0.92f, c0 * rRim * 0.92f)
            val d1R = center + V3(hw * 0.56f, s1 * rRim * 0.92f, c1 * rRim * 0.92f)
            addQuad(r0R, d0R, d1R, r1R, nIn)
        }

        if (spokes > 0) {
            setMaterial(Materials.steel())
            val discRot = M4.translate(center - V3(hw * 0.20f, 0f, 0f)) * M4.rotZ(-1.5707963f)
            addCylinder(V3(), rDisc, rDisc, hw * 0.40f, if (segments > 12) 12 else 8, true, true, discRot)
            setMaterial(Materials.alloyRim())
            val hubRot = M4.translate(center - V3(hw * 0.72f, 0f, 0f)) * M4.rotZ(-1.5707963f)
            addCylinder(V3(), rHub, rHub * 0.85f, hw * 1.44f, 10, true, true, hubRot)
        }

        setMaterial(Materials.alloyRim())
        for (s in 0 until spokes) {
            val ang = (s.toFloat() / spokes) * TWO_PI_F
            val rot = M4.translate(center) * M4.rotX(ang)
            addBox(V3(0f, (rRim * 0.92f + rHub) * 0.5f, 0f), V3(width * 0.78f, rRim * 0.92f - rHub, rRim * 0.14f), rot)
        }
    }

    fun addEllipsoid(center: V3, radii: V3, slicesIn: Int, stacksIn: Int, xform: M4? = null) {
        val slices = max(4, slicesIn)
        val stacks = max(3, stacksIn)
        fun tp(p: V3): V3 = if (xform != null) matTransformPoint(xform, p) else p
        fun tn(n: V3): V3 = if (xform != null) matTransformDir(xform, n) else n

        val baseV = mesh.vertCount
        for (st in 0..stacks) {
            val v = st.toFloat() / stacks
            val phi = v * PI_F
            val sp = sin(phi); val cp = cos(phi)
            for (sl in 0..slices) {
                val u = sl.toFloat() / slices
                val theta = u * TWO_PI_F
                val stT = sin(theta); val ct = cos(theta)
                val dx = sp * ct; val dy = cp; val dz = sp * stT
                val pos = tp(V3(center.x + dx * radii.x, center.y + dy * radii.y, center.z + dz * radii.z))
                val nrm = tn(normalize(V3(dx / max(radii.x, 1e-4f), dy / max(radii.y, 1e-4f), dz / max(radii.z, 1e-4f))))
                emitVert(pos, nrm, u, v)
            }
        }
        val stride = slices + 1
        for (st in 0 until stacks) {
            for (sl in 0 until slices) {
                val a = baseV + st * stride + sl
                val b = a + 1
                val c = a + stride
                val d = c + 1
                mesh.addTriIndices(a, c, b)
                mesh.addTriIndices(b, c, d)
            }
        }
    }

    fun addLathe(origin: V3, profile: List<Pair<Float, Float>>, segmentsIn: Int, xform: M4? = null) {
        val segments = max(3, segmentsIn)
        if (profile.size < 2) return
        fun tp(p: V3): V3 = if (xform != null) matTransformPoint(xform, p) else p
        fun tn(n: V3): V3 = if (xform != null) matTransformDir(xform, n) else n

        val baseV = mesh.vertCount
        val rows = profile.size
        for (r in 0 until rows) {
            val rad = profile[r].first
            val y = profile[r].second
            var dr = 0f; var dy = 1f
            if (r + 1 < rows) {
                dr = profile[r + 1].first - rad
                dy = profile[r + 1].second - y
            } else if (r > 0) {
                dr = rad - profile[r - 1].first
                dy = y - profile[r - 1].second
            }
            val len = sqrt(dr * dr + dy * dy)
            val nr = if (len > 1e-5f) dy / len else 1f
            val ny = if (len > 1e-5f) -dr / len else 0f
            val vCoord = r.toFloat() / (rows - 1)
            for (s in 0..segments) {
                val uCoord = s.toFloat() / segments
                val a = uCoord * TWO_PI_F
                val ca = cos(a); val sa = sin(a)
                val pos = tp(V3(origin.x + ca * rad, origin.y + y, origin.z + sa * rad))
                val nrm = tn(V3(ca * nr, ny, sa * nr))
                emitVert(pos, nrm, uCoord, vCoord)
            }
        }
        val stride = segments + 1
        for (r in 0 until rows - 1) {
            for (s in 0 until segments) {
                val a = baseV + r * stride + s
                val b = a + 1
                val c = a + stride
                val d = c + 1
                mesh.addTriIndices(a, c, b)
                mesh.addTriIndices(b, c, d)
            }
        }
    }

    fun addGableRoof(baseCenter: V3, widthX: Float, lengthZ: Float, ridgeHeight: Float, overhang: Float = 0.25f, xform: M4? = null) {
        val hx = widthX * 0.5f + overhang
        val hz = lengthZ * 0.5f + overhang
        fun tp(x: Float, y: Float, z: Float): V3 {
            val q = V3(baseCenter.x + x, baseCenter.y + y, baseCenter.z + z)
            return if (xform != null) matTransformPoint(xform, q) else q
        }
        fun tn(n: V3): V3 = if (xform != null) matTransformDir(xform, n) else n

        val nLeft = tn(normalize(V3(-ridgeHeight, hx, 0f)))
        val nRight = tn(normalize(V3(ridgeHeight, hx, 0f)))
        addQuad(tp(-hx, 0f, -hz), tp(-hx, 0f, hz), tp(0f, ridgeHeight, hz), tp(0f, ridgeHeight, -hz), nLeft)
        addQuad(tp(hx, 0f, hz), tp(hx, 0f, -hz), tp(0f, ridgeHeight, -hz), tp(0f, ridgeHeight, hz), nRight)
        addTri(tp(-hx, 0f, hz), tp(hx, 0f, hz), tp(0f, ridgeHeight, hz), tn(V3(0f, 0f, 1f)))
        addTri(tp(hx, 0f, -hz), tp(-hx, 0f, -hz), tp(0f, ridgeHeight, -hz), tn(V3(0f, 0f, -1f)))
    }
}

class PbrTextureMaps(
    val size: Int,
    val normalRGBA: ByteArray,
    val surfaceRGBA: ByteArray
)

private fun hash2(x: Int, y: Int): Float {
    var n = (x * 374761393 + y * 668265263)
    n = (n xor (n ushr 13)) * 1274126177
    return ((n xor (n ushr 16)) and 0xFFFF).toFloat() / 65535f
}

private fun smoothNoise(x: Float, y: Float, period: Int): Float {
    val ix = floor(x).toInt()
    val iy = floor(y).toInt()
    val fx = x - ix
    val fy = y - iy
    val ux = fx * fx * (3f - 2f * fx)
    val uy = fy * fy * (3f - 2f * fy)
    fun wrap(v: Int): Int {
        val m = v % period
        return if (m < 0) m + period else m
    }
    val a = hash2(wrap(ix), wrap(iy))
    val b = hash2(wrap(ix + 1), wrap(iy))
    val c = hash2(wrap(ix), wrap(iy + 1))
    val d = hash2(wrap(ix + 1), wrap(iy + 1))
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy)
}

fun generateProceduralPbrMaps(size: Int = 256): PbrTextureMaps {
    val normalRGBA = ByteArray(size * size * 4)
    val surfaceRGBA = ByteArray(size * size * 4)
    val height = FloatArray(size * size)
    for (y in 0 until size) {
        for (x in 0 until size) {
            val fx = x.toFloat() / size
            val fy = y.toFloat() / size
            val n1 = smoothNoise(fx * 8f, fy * 8f, 8)
            val n2 = smoothNoise(fx * 24f, fy * 24f, 24)
            val n3 = smoothNoise(fx * 64f, fy * 64f, 64)
            val ridge = 1f - abs(n2 * 2f - 1f)
            val crack = if (ridge > 0.93f) (ridge - 0.93f) * 8f else 0f
            val h = clampf(0.5f * n1 + 0.3f * n2 + 0.2f * n3 - 0.25f * crack, 0f, 1f)
            height[y * size + x] = h
            val roughU = (clampf(0.78f + 0.35f * (1f - h), 0.2f, 1f) * 255f).toInt().toByte()
            val aoU = (clampf(0.75f + 0.25f * h - 0.35f * crack, 0.2f, 1f) * 255f).toInt().toByte()
            val crackU = (clampf(crack, 0f, 1f) * 255f).toInt().toByte()
            val idx = (y * size + x) * 4
            surfaceRGBA[idx] = roughU
            surfaceRGBA[idx + 1] = aoU
            surfaceRGBA[idx + 2] = crackU
            surfaceRGBA[idx + 3] = 255.toByte()
        }
    }
    val strength = 2.4f
    for (y in 0 until size) {
        for (x in 0 until size) {
            val xm = (x - 1 + size) % size
            val xp = (x + 1) % size
            val ym = (y - 1 + size) % size
            val yp = (y + 1) % size
            val dx = (height[y * size + xp] - height[y * size + xm]) * strength
            val dy = (height[yp * size + x] - height[ym * size + x]) * strength
            val n = normalize(V3(-dx, -dy, 1f))
            val idx = (y * size + x) * 4
            normalRGBA[idx] = ((n.x * 0.5f + 0.5f) * 255f).toInt().toByte()
            normalRGBA[idx + 1] = ((n.y * 0.5f + 0.5f) * 255f).toInt().toByte()
            normalRGBA[idx + 2] = ((n.z * 0.5f + 0.5f) * 255f).toInt().toByte()
            normalRGBA[idx + 3] = (height[y * size + x] * 255f).toInt().toByte()
        }
    }
    return PbrTextureMaps(size, normalRGBA, surfaceRGBA)
}
