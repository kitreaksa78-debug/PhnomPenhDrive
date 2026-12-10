package com.phnompenh.drive.engine

import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

object BoneId {
    const val PELVIS = 0
    const val SPINE = 1
    const val CHEST = 2
    const val NECK = 3
    const val HEAD = 4
    const val L_UPPER_ARM = 5
    const val L_FOREARM = 6
    const val L_HAND = 7
    const val R_UPPER_ARM = 8
    const val R_FOREARM = 9
    const val R_HAND = 10
    const val L_THIGH = 11
    const val L_SHIN = 12
    const val L_FOOT = 13
    const val R_THIGH = 14
    const val R_SHIN = 15
    const val R_FOOT = 16
    const val COUNT = 17
}

enum class CharAnimState {
    IDLE, WALK, RUN, JUMP, DRIVE, SWIM
}

data class Bone(val parent: Int = -1, val restOffset: V3 = V3())

data class HumanVariant(
    val heightScale: Float = 1f,
    val widthScale: Float = 1f,
    val hairStyle: Int = 0,
    val topStyle: Int = 0,
    val hasGlasses: Boolean = false,
    val skinColor: V3 = V3(0.74f, 0.56f, 0.42f),
    val hairColor: V3 = V3(0.09f, 0.08f, 0.07f),
    val shirtColor: V3 = V3(0.20f, 0.34f, 0.24f),
    val jacketColor: V3 = V3(0.08f, 0.09f, 0.11f),
    val pantsColor: V3 = V3(0.18f, 0.24f, 0.34f),
    val shoeColor: V3 = V3(0.12f, 0.12f, 0.13f)
)

class RealHumanLod(
    val vertCount: Int,
    val x: FloatArray, val y: FloatArray, val z: FloatArray,
    val nx: FloatArray, val ny: FloatArray, val nz: FloatArray,
    val u: FloatArray, val v: FloatArray,
    val bone: ByteArray,
    val weight: IntArray,
    val indices: IntArray
)

private val kSkins = arrayOf(
    V3(0.78f, 0.60f, 0.46f), V3(0.72f, 0.53f, 0.39f), V3(0.64f, 0.46f, 0.33f),
    V3(0.84f, 0.68f, 0.56f), V3(0.52f, 0.36f, 0.25f), V3(0.42f, 0.28f, 0.20f)
)
private val kHairs = arrayOf(
    V3(0.07f, 0.06f, 0.06f), V3(0.14f, 0.10f, 0.08f), V3(0.24f, 0.16f, 0.10f),
    V3(0.46f, 0.34f, 0.18f), V3(0.35f, 0.35f, 0.36f), V3(0.10f, 0.10f, 0.12f),
    V3(0.28f, 0.12f, 0.09f)
)
private val kShirts = arrayOf(
    V3(0.88f, 0.88f, 0.90f), V3(0.16f, 0.32f, 0.62f), V3(0.74f, 0.16f, 0.16f),
    V3(0.18f, 0.44f, 0.28f), V3(0.86f, 0.64f, 0.14f), V3(0.14f, 0.15f, 0.18f),
    V3(0.52f, 0.22f, 0.44f), V3(0.20f, 0.52f, 0.58f), V3(0.82f, 0.40f, 0.18f),
    V3(0.44f, 0.48f, 0.34f), V3(0.68f, 0.26f, 0.32f), V3(0.28f, 0.34f, 0.46f),
    V3(0.78f, 0.72f, 0.56f), V3(0.12f, 0.24f, 0.36f), V3(0.56f, 0.30f, 0.20f),
    V3(0.34f, 0.22f, 0.48f)
)
private val kJackets = arrayOf(
    V3(0.07f, 0.07f, 0.09f), V3(0.16f, 0.20f, 0.28f), V3(0.26f, 0.18f, 0.12f),
    V3(0.14f, 0.26f, 0.18f), V3(0.42f, 0.12f, 0.12f), V3(0.24f, 0.25f, 0.27f),
    V3(0.32f, 0.28f, 0.20f), V3(0.12f, 0.18f, 0.32f)
)
private val kPants = arrayOf(
    V3(0.14f, 0.20f, 0.34f), V3(0.10f, 0.11f, 0.13f), V3(0.28f, 0.26f, 0.24f),
    V3(0.42f, 0.36f, 0.26f), V3(0.20f, 0.28f, 0.44f), V3(0.22f, 0.24f, 0.20f),
    V3(0.16f, 0.14f, 0.14f), V3(0.32f, 0.24f, 0.18f), V3(0.24f, 0.30f, 0.34f),
    V3(0.48f, 0.46f, 0.42f)
)
private val kShoes = arrayOf(
    V3(0.10f, 0.10f, 0.11f), V3(0.82f, 0.82f, 0.84f), V3(0.32f, 0.20f, 0.12f),
    V3(0.16f, 0.24f, 0.42f), V3(0.58f, 0.16f, 0.16f)
)

fun getHumanVariant(variantId: Int): HumanVariant {
    val id = ((variantId % 100) + 100) % 100
    if (id == 0) {
        return HumanVariant(
            heightScale = 1.0f,
            widthScale = 1.0f,
            hairStyle = 1,
            topStyle = 2,
            hasGlasses = false,
            skinColor = V3(0.75f, 0.56f, 0.41f),
            hairColor = V3(0.06f, 0.055f, 0.055f),
            shirtColor = V3(0.14f, 0.15f, 0.17f),
            jacketColor = V3(0.065f, 0.070f, 0.082f),
            pantsColor = V3(0.14f, 0.25f, 0.44f),
            shoeColor = V3(0.16f, 0.16f, 0.18f)
        )
    }
    val topStyle = (id * 3 + id / 7) % CharacterRig.TOP_STYLES
    val shirt = kShirts[(id * 13) % 16]
    val jacket = if (topStyle == 0 || topStyle == 1) shirt else kJackets[(id * 9) % 8]
    return HumanVariant(
        heightScale = 0.91f + ((id * 17) % 19) * 0.01f,
        widthScale = 0.88f + ((id * 23) % 15) * 0.018f,
        hairStyle = (id * 7 + id / 10) % CharacterRig.HAIR_STYLES,
        topStyle = topStyle,
        hasGlasses = ((id * 11) % 5) == 0,
        skinColor = kSkins[(id * 5) % 6],
        hairColor = kHairs[(id * 3) % 7],
        shirtColor = shirt,
        jacketColor = jacket,
        pantsColor = kPants[(id * 7) % 10],
        shoeColor = kShoes[(id * 11) % 5]
    )
}

class CharacterRig {
    companion object {
        const val HAIR_STYLES = 10
        const val TOP_STYLES = 5

        private const val TAG_SKIN = 0.561f
        private const val TAG_SHIRT = 0.861f
        private const val TAG_JACKET = 0.781f
        private const val TAG_PANTS = 0.881f
        private const val TAG_SHOE = 0.581f
        private const val TAG_HAIR = 0.741f
    }

    val bones = Array(BoneId.COUNT) { Bone() }
    val boneMeshes = Array(BoneId.COUNT) { LODGroup("char_bone") }
    val hairMeshes = Array(HAIR_STYLES) { LODGroup("char_hair") }
    val topExtraMeshes = Array(TOP_STYLES) { LODGroup("char_top") }
    val glassesMesh = LODGroup("char_glasses")

    private val realLods = ArrayList<RealHumanLod>()
    private val realPack = ArrayList<List<RealHumanLod>>()

    fun hasRealMesh(): Boolean = realPack.isNotEmpty() || realLods.isNotEmpty()
    fun hasRealPack(): Boolean = realPack.isNotEmpty()

    private fun rotXYZ(rx: Float, ry: Float, rz: Float): M4 =
        M4.rotY(ry) * (M4.rotX(rx) * M4.rotZ(rz))

    private fun approxTag(r: Float, tag: Float): Boolean = abs(r - tag) < 0.002f

    private fun appendRecolored(out: MeshData, src: MeshData, xform: M4, v: HumanVariant, recolorHair: Boolean) {
        if (src.empty()) return
        val base = out.vertCount
        out.ensureVertCapacity(base + src.vertCount)
        out.ensureIndexCapacity(out.idxCount + src.idxCount)
        val m = xform.m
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
            val rough = sArr[o + 11]
            var r = sArr[o + 8]; var g = sArr[o + 9]; var b = sArr[o + 10]
            when {
                approxTag(rough, TAG_SKIN) -> { r = v.skinColor.x; g = v.skinColor.y; b = v.skinColor.z }
                approxTag(rough, TAG_SHIRT) -> { r = v.shirtColor.x; g = v.shirtColor.y; b = v.shirtColor.z }
                approxTag(rough, TAG_JACKET) -> { r = v.jacketColor.x; g = v.jacketColor.y; b = v.jacketColor.z }
                approxTag(rough, TAG_PANTS) -> { r = v.pantsColor.x; g = v.pantsColor.y; b = v.pantsColor.z }
                approxTag(rough, TAG_SHOE) -> { r = v.shoeColor.x; g = v.shoeColor.y; b = v.shoeColor.z }
                recolorHair && approxTag(rough, TAG_HAIR) -> { r = v.hairColor.x; g = v.hairColor.y; b = v.hairColor.z }
            }
            out.addVertex(px, py, pz, tx, ty, tz, sArr[o + 6], sArr[o + 7], r, g, b, rough, sArr[o + 12], sArr[o + 13], sArr[o + 14])
        }
        val si = src.indices
        for (k in 0 until src.idxCount) {
            out.addIndex(base + si[k])
        }
    }

    fun build() {
        bones[BoneId.PELVIS] = Bone(-1, V3(0f, 0.94f, 0f))
        bones[BoneId.SPINE] = Bone(BoneId.PELVIS, V3(0f, 0.12f, 0f))
        bones[BoneId.CHEST] = Bone(BoneId.SPINE, V3(0f, 0.20f, 0f))
        bones[BoneId.NECK] = Bone(BoneId.CHEST, V3(0f, 0.24f, 0f))
        bones[BoneId.HEAD] = Bone(BoneId.NECK, V3(0f, 0.08f, 0f))

        bones[BoneId.L_UPPER_ARM] = Bone(BoneId.CHEST, V3(-0.21f, 0.19f, 0f))
        bones[BoneId.L_FOREARM] = Bone(BoneId.L_UPPER_ARM, V3(0f, -0.28f, 0f))
        bones[BoneId.L_HAND] = Bone(BoneId.L_FOREARM, V3(0f, -0.25f, 0f))

        bones[BoneId.R_UPPER_ARM] = Bone(BoneId.CHEST, V3(0.21f, 0.19f, 0f))
        bones[BoneId.R_FOREARM] = Bone(BoneId.R_UPPER_ARM, V3(0f, -0.28f, 0f))
        bones[BoneId.R_HAND] = Bone(BoneId.R_FOREARM, V3(0f, -0.25f, 0f))

        bones[BoneId.L_THIGH] = Bone(BoneId.PELVIS, V3(-0.10f, -0.04f, 0f))
        bones[BoneId.L_SHIN] = Bone(BoneId.L_THIGH, V3(0f, -0.43f, 0f))
        bones[BoneId.L_FOOT] = Bone(BoneId.L_SHIN, V3(0f, -0.42f, 0f))

        bones[BoneId.R_THIGH] = Bone(BoneId.PELVIS, V3(0.10f, -0.04f, 0f))
        bones[BoneId.R_SHIN] = Bone(BoneId.R_THIGH, V3(0f, -0.43f, 0f))
        bones[BoneId.R_FOOT] = Bone(BoneId.R_SHIN, V3(0f, -0.42f, 0f))

        val skinM = PbrMat(V3(0.74f, 0.56f, 0.42f), TAG_SKIN, 0f, 0.96f, 0f)
        val hairM = PbrMat(V3(0.09f, 0.08f, 0.07f), TAG_HAIR, 0f, 0.92f, 0f)
        val eyeM = PbrMat(V3(0.09f, 0.09f, 0.10f), 0.52f, 0.05f, 0.92f, 0f)
        val shirtM = PbrMat(V3(0.20f, 0.34f, 0.24f), TAG_SHIRT, 0f, 0.92f, 0f)
        val jacketM = PbrMat(V3(0.05f, 0.05f, 0.06f), TAG_JACKET, 0f, 0.92f, 0f)
        val pantsM = PbrMat(V3(0.18f, 0.24f, 0.34f), TAG_PANTS, 0f, 0.92f, 0f)
        val shoeM = PbrMat(V3(0.10f, 0.11f, 0.12f), TAG_SHOE, 0.08f, 0.92f, 0f)

        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val seg = when (l) {
                MeshLODLevel.LOD0 -> 10
                MeshLODLevel.LOD1 -> 8
                MeshLODLevel.LOD2 -> 6
                else -> 4
            }
            val sphS = when (l) {
                MeshLODLevel.LOD0 -> 10
                MeshLODLevel.LOD1 -> 8
                else -> 5
            }

            MeshBuilder(boneMeshes[BoneId.PELVIS].lods[l]).apply {
                setMaterial(pantsM)
                addBeveledBox(V3(0f, 0.01f, 0f), V3(0.31f, 0.19f, 0.21f), if (l <= 1) 0.04f else 0f)
                if (l <= 1) {
                    setMaterial(Materials.darkTrim())
                    addBeveledBox(V3(0f, 0.095f, 0f), V3(0.32f, 0.036f, 0.218f), 0.008f)
                    setMaterial(Materials.alloyRim())
                    addBox(V3(0f, 0.095f, 0.112f), V3(0.048f, 0.032f, 0.014f))
                }
            }
            MeshBuilder(boneMeshes[BoneId.SPINE].lods[l]).apply {
                setMaterial(jacketM)
                addBeveledBox(V3(0f, 0.11f, 0f), V3(0.32f, 0.23f, 0.21f), if (l <= 1) 0.035f else 0f)
                if (l <= 1) {
                    setMaterial(shirtM)
                    addBox(V3(0f, 0.11f, 0.098f), V3(0.09f, 0.20f, 0.024f))
                    setMaterial(Materials.darkTrim())
                    addBeveledBox(V3(0f, 0.005f, 0f), V3(0.33f, 0.042f, 0.218f), 0.010f)
                }
            }
            MeshBuilder(boneMeshes[BoneId.CHEST].lods[l]).apply {
                setMaterial(jacketM)
                addBeveledBox(V3(0f, 0.125f, 0f), V3(0.39f, 0.26f, 0.235f), if (l <= 1) 0.045f else 0f)
                if (l <= 1) {
                    addBeveledBox(V3(0f, 0.245f, -0.02f), V3(0.22f, 0.055f, 0.18f), 0.018f)
                    setMaterial(shirtM)
                    addBox(V3(0f, 0.12f, 0.108f), V3(0.11f, 0.23f, 0.028f))
                    setMaterial(Materials.steel())
                    addBox(V3(-0.058f, 0.12f, 0.116f), V3(0.016f, 0.22f, 0.012f))
                    addBox(V3(0.058f, 0.12f, 0.116f), V3(0.016f, 0.22f, 0.012f))
                    setMaterial(jacketM)
                    addBeveledBox(V3(-0.12f, 0.18f, 0.108f), V3(0.08f, 0.14f, 0.025f), 0.008f)
                    addBeveledBox(V3(0.12f, 0.18f, 0.108f), V3(0.08f, 0.14f, 0.025f), 0.008f)
                }
            }
            MeshBuilder(boneMeshes[BoneId.NECK].lods[l]).apply {
                setMaterial(skinM)
                addCylinder(V3(0f, -0.02f, 0f), 0.058f, 0.052f, 0.115f, seg)
            }
            MeshBuilder(boneMeshes[BoneId.HEAD].lods[l]).apply {
                setMaterial(skinM)
                addEllipsoid(V3(0f, 0.11f, 0.01f), V3(0.095f, 0.118f, 0.108f), sphS, sphS)
                if (l <= 1) {
                    addBeveledBox(V3(0f, 0.04f, 0.045f), V3(0.106f, 0.068f, 0.08f), 0.022f)
                    addBox(V3(0f, 0.10f, 0.115f), V3(0.024f, 0.046f, 0.032f))
                    setMaterial(eyeM)
                    addBox(V3(-0.035f, 0.125f, 0.105f), V3(0.022f, 0.013f, 0.015f))
                    addBox(V3(0.035f, 0.125f, 0.105f), V3(0.022f, 0.013f, 0.015f))
                    setMaterial(hairM)
                    addBox(V3(-0.035f, 0.144f, 0.106f), V3(0.030f, 0.007f, 0.012f))
                    addBox(V3(0.035f, 0.144f, 0.106f), V3(0.030f, 0.007f, 0.012f))
                    setMaterial(skinM)
                    addEllipsoid(V3(-0.096f, 0.11f, 0.005f), V3(0.016f, 0.028f, 0.020f), 6, 5)
                    addEllipsoid(V3(0.096f, 0.11f, 0.005f), V3(0.016f, 0.028f, 0.020f), 6, 5)
                }
            }

            for (side in 0..1) {
                val up = if (side == 0) BoneId.L_UPPER_ARM else BoneId.R_UPPER_ARM
                val fo = if (side == 0) BoneId.L_FOREARM else BoneId.R_FOREARM
                val ha = if (side == 0) BoneId.L_HAND else BoneId.R_HAND
                val thumbX = if (side == 0) 0.026f else -0.026f
                MeshBuilder(boneMeshes[up].lods[l]).apply {
                    setMaterial(jacketM)
                    addEllipsoid(V3(0f, 0f, 0f), V3(0.072f, 0.070f, 0.070f), sphS, sphS)
                    addCylinder(V3(0f, -0.28f, 0f), 0.056f, 0.068f, 0.28f, seg)
                }
                MeshBuilder(boneMeshes[fo].lods[l]).apply {
                    setMaterial(jacketM)
                    addEllipsoid(V3(0f, 0f, 0f), V3(0.054f, 0.054f, 0.054f), sphS, sphS)
                    addCylinder(V3(0f, -0.22f, 0f), 0.044f, 0.055f, 0.22f, seg)
                    setMaterial(skinM)
                    addCylinder(V3(0f, -0.255f, 0f), 0.036f, 0.041f, 0.045f, seg)
                }
                MeshBuilder(boneMeshes[ha].lods[l]).apply {
                    setMaterial(skinM)
                    addEllipsoid(V3(0f, -0.036f, 0.006f), V3(0.028f, 0.044f, 0.036f), sphS, sphS)
                    addBeveledBox(V3(0f, -0.075f, 0.008f), V3(0.044f, 0.055f, 0.060f), if (l <= 1) 0.015f else 0f)
                    if (l <= 1) {
                        addBeveledBox(V3(thumbX, -0.048f, 0.032f), V3(0.020f, 0.042f, 0.022f), 0.007f)
                    }
                }
            }

            for (side in 0..1) {
                val th = if (side == 0) BoneId.L_THIGH else BoneId.R_THIGH
                val sh = if (side == 0) BoneId.L_SHIN else BoneId.R_SHIN
                val ft = if (side == 0) BoneId.L_FOOT else BoneId.R_FOOT
                MeshBuilder(boneMeshes[th].lods[l]).apply {
                    setMaterial(pantsM)
                    addEllipsoid(V3(0f, 0f, 0f), V3(0.092f, 0.088f, 0.092f), sphS, sphS)
                    addCylinder(V3(0f, -0.43f, 0f), 0.072f, 0.092f, 0.43f, seg)
                }
                MeshBuilder(boneMeshes[sh].lods[l]).apply {
                    setMaterial(pantsM)
                    addEllipsoid(V3(0f, 0f, 0f), V3(0.072f, 0.070f, 0.072f), sphS, sphS)
                    addCylinder(V3(0f, -0.42f, 0f), 0.054f, 0.072f, 0.42f, seg)
                }
                MeshBuilder(boneMeshes[ft].lods[l]).apply {
                    setMaterial(shoeM)
                    addEllipsoid(V3(0f, 0f, 0f), V3(0.052f, 0.045f, 0.055f), sphS, sphS)
                    addBeveledBox(V3(0f, -0.034f, 0.055f), V3(0.096f, 0.070f, 0.23f), if (l <= 1) 0.018f else 0f)
                    if (l <= 1) {
                        setMaterial(Materials.concrete(V3(0.92f, 0.92f, 0.94f)))
                        addBeveledBox(V3(0f, -0.062f, 0.055f), V3(0.100f, 0.020f, 0.236f), 0.005f)
                    }
                }
            }

            for (h in 0 until HAIR_STYLES) {
                val mb = MeshBuilder(hairMeshes[h].lods[l])
                mb.setMaterial(hairM)
                when (h) {
                    0 -> mb.addEllipsoid(V3(0f, 0.165f, -0.005f), V3(0.098f, 0.068f, 0.106f), sphS, sphS)
                    1 -> {
                        mb.addEllipsoid(V3(0f, 0.172f, -0.004f), V3(0.104f, 0.072f, 0.110f), sphS, sphS)
                        mb.addBeveledBox(V3(0f, 0.195f, 0.032f), V3(0.125f, 0.045f, 0.095f), 0.015f)
                        if (l <= 1) {
                            mb.addBeveledBox(V3(0f, 0.125f, -0.078f), V3(0.155f, 0.095f, 0.042f), 0.014f)
                        }
                    }
                    2 -> {
                        mb.addEllipsoid(V3(0f, 0.155f, -0.01f), V3(0.108f, 0.085f, 0.115f), sphS, sphS)
                        mb.addBeveledBox(V3(-0.085f, 0.08f, -0.01f), V3(0.04f, 0.13f, 0.11f), 0.01f)
                        mb.addBeveledBox(V3(0.085f, 0.08f, -0.01f), V3(0.04f, 0.13f, 0.11f), 0.01f)
                        mb.addBeveledBox(V3(0f, 0.07f, -0.08f), V3(0.18f, 0.14f, 0.05f), 0.01f)
                    }
                    3 -> {
                        mb.addEllipsoid(V3(0f, 0.16f, -0.01f), V3(0.108f, 0.082f, 0.115f), sphS, sphS)
                        mb.addBeveledBox(V3(0f, -0.02f, -0.085f), V3(0.19f, 0.28f, 0.06f), 0.015f)
                    }
                    4 -> {
                        mb.addEllipsoid(V3(0f, 0.165f, -0.005f), V3(0.10f, 0.068f, 0.108f), sphS, sphS)
                        mb.addEllipsoid(V3(0f, 0.19f, -0.12f), V3(0.055f, 0.055f, 0.065f), sphS, sphS)
                    }
                    5 -> {
                        mb.addEllipsoid(V3(0f, 0.165f, -0.005f), V3(0.10f, 0.065f, 0.108f), sphS, sphS)
                        if (l <= 1) {
                            for (k in -1..1) {
                                mb.addBox(V3(k * 0.04f, 0.22f, 0.02f - abs(k) * 0.02f), V3(0.032f, 0.055f, 0.04f))
                            }
                        }
                    }
                    6 -> mb.addEllipsoid(V3(0f, 0.17f, -0.01f), V3(0.125f, 0.098f, 0.125f), sphS, sphS)
                    7 -> {
                        mb.setMaterial(Materials.fabric(V3(0.14f, 0.28f, 0.56f)))
                        mb.addEllipsoid(V3(0f, 0.165f, 0f), V3(0.106f, 0.072f, 0.112f), sphS, sphS)
                        mb.addBox(V3(0f, 0.14f, 0.115f), V3(0.16f, 0.016f, 0.11f))
                    }
                    8 -> {
                        mb.setMaterial(Materials.fabric(V3(0.78f, 0.68f, 0.44f)))
                        mb.addCylinder(V3(0f, 0.16f, 0f), 0.22f, 0.19f, 0.022f, seg)
                        mb.addCylinder(V3(0f, 0.18f, 0f), 0.11f, 0.08f, 0.075f, seg)
                    }
                    else -> {
                        mb.setMaterial(Materials.carPaint(V3(0.82f, 0.18f, 0.14f)))
                        mb.addEllipsoid(V3(0f, 0.12f, 0f), V3(0.125f, 0.135f, 0.135f), sphS, sphS)
                        mb.setMaterial(Materials.glass())
                        mb.addBox(V3(0f, 0.115f, 0.118f), V3(0.16f, 0.068f, 0.035f))
                    }
                }
            }

            for (t in 0 until TOP_STYLES) {
                val mb = MeshBuilder(topExtraMeshes[t].lods[l])
                when (t) {
                    0 -> Unit
                    1 -> if (l <= 1) {
                        mb.setMaterial(Materials.concrete(V3(0.92f, 0.92f, 0.94f)))
                        mb.addBox(V3(-0.04f, 0.24f, 0.08f), V3(0.055f, 0.035f, 0.06f))
                        mb.addBox(V3(0.04f, 0.24f, 0.08f), V3(0.055f, 0.035f, 0.06f))
                    }
                    2 -> if (l <= 1) {
                        // Cambodian Flag back patch on leather jacket + front badge
                        val flagBlue = Materials.fabric(V3(0.05f, 0.20f, 0.64f))
                        val flagRed = Materials.fabric(V3(0.82f, 0.11f, 0.15f))
                        val templeWhite = Materials.concrete(V3(0.96f, 0.96f, 0.98f))
                        // Back patch (directly visible behind player)
                        mb.setMaterial(flagBlue)
                        mb.addBox(V3(0f, 0.135f, -0.118f), V3(0.195f, 0.120f, 0.012f))
                        mb.setMaterial(flagRed)
                        mb.addBox(V3(0f, 0.135f, -0.121f), V3(0.195f, 0.062f, 0.010f))
                        mb.setMaterial(templeWhite)
                        mb.addBox(V3(0f, 0.124f, -0.123f), V3(0.072f, 0.016f, 0.010f))
                        mb.addBox(V3(0f, 0.144f, -0.123f), V3(0.016f, 0.028f, 0.010f))
                        mb.addBox(V3(-0.022f, 0.138f, -0.123f), V3(0.013f, 0.020f, 0.010f))
                        mb.addBox(V3(0.022f, 0.138f, -0.123f), V3(0.013f, 0.020f, 0.010f))
                        // Front chest badge
                        mb.setMaterial(flagRed)
                        mb.addBox(V3(-0.095f, 0.155f, 0.120f), V3(0.072f, 0.042f, 0.010f))
                        mb.setMaterial(flagBlue)
                        mb.addBox(V3(-0.095f, 0.155f, 0.122f), V3(0.072f, 0.020f, 0.008f))
                    }
                    3 -> {
                        mb.setMaterial(jacketM)
                        mb.addBeveledBox(V3(0f, 0.245f, -0.095f), V3(0.22f, 0.09f, 0.10f), 0.02f)
                    }
                    else -> {
                        mb.setMaterial(Materials.fabric(V3(0.18f, 0.22f, 0.28f)))
                        mb.addBeveledBox(V3(0f, 0.09f, -0.17f), V3(0.28f, 0.34f, 0.14f), 0.03f)
                        mb.setMaterial(Materials.darkTrim())
                        mb.addBox(V3(-0.11f, 0.12f, 0.115f), V3(0.035f, 0.24f, 0.02f))
                        mb.addBox(V3(0.11f, 0.12f, 0.115f), V3(0.035f, 0.24f, 0.02f))
                    }
                }
            }

            if (l <= 1) {
                MeshBuilder(glassesMesh.lods[l]).apply {
                    setMaterial(Materials.darkTrim())
                    addBox(V3(-0.038f, 0.125f, 0.118f), V3(0.052f, 0.026f, 0.014f))
                    addBox(V3(0.038f, 0.125f, 0.118f), V3(0.052f, 0.026f, 0.014f))
                    addBox(V3(0f, 0.130f, 0.118f), V3(0.032f, 0.008f, 0.012f))
                }
            }
        }

        for (b in 0 until BoneId.COUNT) {
            for (l in 0 until MeshLODLevel.LOD_COUNT) boneMeshes[b].lods[l].computeBounds()
        }
        for (h in 0 until HAIR_STYLES) {
            for (l in 0 until MeshLODLevel.LOD_COUNT) hairMeshes[h].lods[l].computeBounds()
        }
        for (t in 0 until TOP_STYLES) {
            for (l in 0 until MeshLODLevel.LOD_COUNT) topExtraMeshes[t].lods[l].computeBounds()
        }
        for (l in 0 until MeshLODLevel.LOD_COUNT) glassesMesh.lods[l].computeBounds()
    }

    private fun readRealLod(buf: ByteBuffer): RealHumanLod? {
        if (buf.remaining() < 8) return null
        val vc = buf.int
        val ic = buf.int
        if (vc < 0 || ic < 0 || buf.remaining() < vc * 36 + ic * 2) return null
        val x = FloatArray(vc); val y = FloatArray(vc); val z = FloatArray(vc)
        val nx = FloatArray(vc); val ny = FloatArray(vc); val nz = FloatArray(vc)
        val u = FloatArray(vc); val v = FloatArray(vc)
        val bone = ByteArray(vc)
        val weight = IntArray(vc)
        for (i in 0 until vc) {
            x[i] = buf.float; y[i] = buf.float; z[i] = buf.float
            nx[i] = buf.float; ny[i] = buf.float; nz[i] = buf.float
            u[i] = buf.float; v[i] = buf.float
            bone[i] = buf.get()
            weight[i] = buf.get().toInt() and 0xFF
            buf.short // 2 pad bytes
        }
        val indices = IntArray(ic)
        for (i in 0 until ic) {
            indices[i] = buf.short.toInt() and 0xFFFF
        }
        return RealHumanLod(vc, x, y, z, nx, ny, nz, u, v, bone, weight, indices)
    }

    fun loadRealMesh(data: ByteArray): Boolean {
        realLods.clear()
        if (data.size < 12) return false
        val buf = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        val magic = ByteArray(8)
        buf.get(magic)
        if (!magic.contentEquals("PPMESH01".toByteArray(Charsets.US_ASCII))) return false
        val lodCount = buf.int
        if (lodCount <= 0 || lodCount > 4) return false
        for (l in 0 until lodCount) {
            val lod = readRealLod(buf) ?: run {
                realLods.clear()
                return false
            }
            realLods.add(lod)
        }
        return true
    }

    fun loadRealPack(data: ByteArray): Boolean {
        realPack.clear()
        if (data.size < 12) return false
        val buf = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        val magic = ByteArray(8)
        buf.get(magic)
        if (!magic.contentEquals("PPPK0001".toByteArray(Charsets.US_ASCII))) return false
        val count = buf.int
        if (count <= 0 || count > 256) return false
        for (m in 0 until count) {
            if (buf.remaining() < 4) { realPack.clear(); return false }
            val lodCount = buf.int
            if (lodCount <= 0 || lodCount > 4) { realPack.clear(); return false }
            val lods = ArrayList<RealHumanLod>(lodCount)
            for (l in 0 until lodCount) {
                val lod = readRealLod(buf) ?: run {
                    realPack.clear()
                    return false
                }
                lods.add(lod)
            }
            realPack.add(lods)
        }
        return true
    }

    fun evaluatePose(
        state: CharAnimState,
        phase: Float,
        rootTransform: M4,
        outWorldMats: Array<M4>,
        heightScale: Float = 1f,
        widthScale: Float = 1f
    ) {
        val rx = FloatArray(BoneId.COUNT)
        val ry = FloatArray(BoneId.COUNT)
        val rz = FloatArray(BoneId.COUNT)
        var pelvisOffY = 0f
        val s = sin(phase)
        val c = cos(phase)

        when (state) {
            CharAnimState.WALK -> {
                pelvisOffY = abs(s) * 0.035f
                ry[BoneId.SPINE] = s * 0.08f
                rx[BoneId.L_THIGH] = s * 0.52f
                rx[BoneId.R_THIGH] = -s * 0.52f
                rx[BoneId.L_SHIN] = max(0f, -c) * 0.55f
                rx[BoneId.R_SHIN] = max(0f, c) * 0.55f
                rx[BoneId.L_UPPER_ARM] = -s * 0.44f
                rx[BoneId.R_UPPER_ARM] = s * 0.44f
                rx[BoneId.L_FOREARM] = -0.25f - max(0f, -s) * 0.25f
                rx[BoneId.R_FOREARM] = -0.25f - max(0f, s) * 0.25f
            }
            CharAnimState.RUN -> {
                pelvisOffY = abs(s) * 0.07f
                rx[BoneId.SPINE] = 0.16f
                rx[BoneId.CHEST] = 0.10f
                rx[BoneId.L_THIGH] = s * 0.92f
                rx[BoneId.R_THIGH] = -s * 0.92f
                rx[BoneId.L_SHIN] = 0.25f + max(0f, -c) * 0.95f
                rx[BoneId.R_SHIN] = 0.25f + max(0f, c) * 0.95f
                rx[BoneId.L_UPPER_ARM] = -s * 0.85f
                rx[BoneId.R_UPPER_ARM] = s * 0.85f
                rx[BoneId.L_FOREARM] = -0.95f
                rx[BoneId.R_FOREARM] = -0.95f
            }
            CharAnimState.JUMP -> {
                pelvisOffY = 0.35f * max(0f, s)
                rx[BoneId.L_THIGH] = -0.55f
                rx[BoneId.R_THIGH] = -0.35f
                rx[BoneId.L_SHIN] = 0.85f
                rx[BoneId.R_SHIN] = 0.65f
                rx[BoneId.L_UPPER_ARM] = -0.80f; rz[BoneId.L_UPPER_ARM] = -0.35f
                rx[BoneId.R_UPPER_ARM] = -0.80f; rz[BoneId.R_UPPER_ARM] = 0.35f
            }
            CharAnimState.DRIVE -> {
                pelvisOffY = -0.32f
                rx[BoneId.SPINE] = -0.10f
                rx[BoneId.L_THIGH] = -1.35f
                rx[BoneId.R_THIGH] = -1.35f
                rx[BoneId.L_SHIN] = 1.30f
                rx[BoneId.R_SHIN] = 1.30f
                rx[BoneId.L_UPPER_ARM] = -0.75f; ry[BoneId.L_UPPER_ARM] = 0.18f
                rx[BoneId.R_UPPER_ARM] = -0.75f; ry[BoneId.R_UPPER_ARM] = -0.18f
                rx[BoneId.L_FOREARM] = -0.55f
                rx[BoneId.R_FOREARM] = -0.55f
            }
            CharAnimState.SWIM -> {
                pelvisOffY = sin(phase * 2f) * 0.04f
                rx[BoneId.PELVIS] = 1.15f
                rx[BoneId.HEAD] = -0.85f
                rx[BoneId.L_THIGH] = s * 0.45f
                rx[BoneId.R_THIGH] = -s * 0.45f
                rx[BoneId.L_UPPER_ARM] = -1.4f + s * 0.7f; rz[BoneId.L_UPPER_ARM] = -0.4f
                rx[BoneId.R_UPPER_ARM] = -1.4f - s * 0.7f; rz[BoneId.R_UPPER_ARM] = 0.4f
            }
            CharAnimState.IDLE -> {
                rx[BoneId.CHEST] = sin(phase) * 0.02f
                rz[BoneId.L_UPPER_ARM] = -0.06f
                rz[BoneId.R_UPPER_ARM] = 0.06f
            }
        }

        val scaledRoot = rootTransform * M4.scale(widthScale, heightScale, widthScale)
        for (b in 0 until BoneId.COUNT) {
            val rest = bones[b].restOffset
            val oy = if (b == BoneId.PELVIS) rest.y + pelvisOffY else rest.y
            val local = M4.translate(rest.x, oy, rest.z) * rotXYZ(rx[b], ry[b], rz[b])
            val parent = bones[b].parent
            outWorldMats[b] = if (parent < 0) scaledRoot * local else outWorldMats[parent] * local
        }
    }

    fun emitPosedMesh(
        out: MeshData,
        lod: Int,
        state: CharAnimState,
        phase: Float,
        rootTransform: M4,
        variantId: Int,
        preferArticulated: Boolean = true
    ) {
        val hv = getHumanVariant(variantId)
        val useExternalPack = realPack.isNotEmpty() || (!preferArticulated && realLods.isNotEmpty())
        if (useExternalPack) {
            val packLods = if (realPack.isNotEmpty()) {
                val n = realPack.size
                realPack[((variantId % n) + n) % n]
            } else {
                realLods
            }
            val rl = min(max(lod, 0), packLods.size - 1)
            val src = packLods[rl]
            val sw = sin(phase)

            val lShX = 0.175f; val lShY = 1.40f; val lShZ = -0.02f
            val rShX = -0.175f; val rShY = 1.40f; val rShZ = -0.02f
            val lHpX = 0.095f; val lHpY = 0.88f; val lHpZ = 0f
            val rHpX = -0.095f; val rHpY = 0.88f; val rHpZ = 0f

            var lArmX = 0f; var rArmX = 0f
            var lArmZ = -0.14f; var rArmZ = 0.14f
            var lLegX = 0f; var rLegX = 0f
            var bobY = 0f
            var torsoLeanX = 0f

            when (state) {
                CharAnimState.IDLE -> {
                    lArmZ = -0.14f + sin(phase * 0.5f) * 0.02f
                    rArmZ = 0.14f - sin(phase * 0.5f) * 0.02f
                }
                CharAnimState.WALK -> {
                    lArmX = sw * 0.42f; rArmX = -sw * 0.42f
                    lLegX = -sw * 0.45f; rLegX = sw * 0.45f
                    bobY = abs(sw) * 0.03f; torsoLeanX = 0.04f
                }
                CharAnimState.RUN -> {
                    lArmX = sw * 0.78f; rArmX = -sw * 0.78f
                    lArmZ = -0.12f; rArmZ = 0.12f
                    lLegX = -sw * 0.75f; rLegX = sw * 0.75f
                    bobY = abs(sw) * 0.06f; torsoLeanX = 0.14f
                }
                CharAnimState.JUMP -> {
                    lArmX = -0.55f; rArmX = -0.55f
                    lArmZ = 0.35f; rArmZ = -0.35f
                    lLegX = -0.45f; rLegX = 0.25f
                }
                CharAnimState.DRIVE -> {
                    lArmX = -0.82f; rArmX = -0.82f
                    lArmZ = -0.10f; rArmZ = 0.10f
                    lLegX = -1.05f; rLegX = -1.05f
                    bobY = -0.24f; torsoLeanX = 0.08f
                }
                CharAnimState.SWIM -> {
                    lArmX = -1.20f + sw * 0.65f; rArmX = -1.20f - sw * 0.65f
                    lLegX = sw * 0.35f; rLegX = -sw * 0.35f
                    torsoLeanX = 1.25f; bobY = 0.55f
                }
            }

            val scaleRoot = rootTransform * (M4.translate(0f, bobY, 0f) * M4.scale(hv.widthScale, hv.heightScale, hv.widthScale))
            val m = scaleRoot.m

            val vid = ((variantId % 100) + 100) % 100
            var shR = 1f; var shG = 1f; var shB = 1f
            var paR = 1f; var paG = 1f; var paB = 1f
            if (vid != 0 && realPack.isEmpty()) {
                shR = 0.75f + hv.shirtColor.x * 0.95f
                shG = 0.75f + hv.shirtColor.y * 0.95f
                shB = 0.75f + hv.shirtColor.z * 0.95f
                paR = 0.55f + hv.pantsColor.x * 0.70f
                paG = 0.55f + hv.pantsColor.y * 0.70f
                paB = 0.55f + hv.pantsColor.z * 0.70f
            }

            val cosLAZ = cos(lArmZ); val sinLAZ = sin(lArmZ)
            val cosLAX = cos(lArmX); val sinLAX = sin(lArmX)
            val cosRAZ = cos(rArmZ); val sinRAZ = sin(rArmZ)
            val cosRAX = cos(rArmX); val sinRAX = sin(rArmX)
            val cosLLX = cos(lLegX); val sinLLX = sin(lLegX)
            val cosRLX = cos(rLegX); val sinRLX = sin(rLegX)
            val cosTX = cos(torsoLeanX); val sinTX = sin(torsoLeanX)

            val base = out.vertCount
            out.ensureVertCapacity(base + src.vertCount)
            out.ensureIndexCapacity(out.idxCount + src.indices.size)

            for (i in 0 until src.vertCount) {
                var px = src.x[i]; var py = src.y[i]; var pz = src.z[i]
                var nx = src.nx[i]; var ny = src.ny[i]; var nz = src.nz[i]
                val bId = src.bone[i].toInt()
                val w = src.weight[i].toFloat() / 255f

                if (bId in 1..4) {
                    val ox: Float; val oy: Float; val oz: Float
                    val cz: Float; val sz: Float; val cx: Float; val sx: Float
                    when (bId) {
                        1 -> { ox = lShX; oy = lShY; oz = lShZ; cz = cosLAZ; sz = sinLAZ; cx = cosLAX; sx = sinLAX }
                        2 -> { ox = rShX; oy = rShY; oz = rShZ; cz = cosRAZ; sz = sinRAZ; cx = cosRAX; sx = sinRAX }
                        3 -> { ox = lHpX; oy = lHpY; oz = lHpZ; cz = 1f; sz = 0f; cx = cosLLX; sx = sinLLX }
                        else -> { ox = rHpX; oy = rHpY; oz = rHpZ; cz = 1f; sz = 0f; cx = cosRLX; sx = sinRLX }
                    }
                    val vx = px - ox; val vy = py - oy; val vz = pz - oz
                    val x1 = vx * cz - vy * sz
                    val y1 = vx * sz + vy * cz
                    val rpx = ox + x1
                    val rpy = oy + (y1 * cx - vz * sx)
                    val rpz = oz + (y1 * sx + vz * cx)
                    px += (rpx - px) * w
                    py += (rpy - py) * w
                    pz += (rpz - pz) * w

                    val nx1 = nx * cz - ny * sz
                    val ny1 = nx * sz + ny * cz
                    val rnx = nx1
                    val rny = ny1 * cx - nz * sx
                    val rnz = ny1 * sx + nz * cx
                    nx += (rnx - nx) * w
                    ny += (rny - ny) * w
                    nz += (rnz - nz) * w
                    val nl = sqrt(nx * nx + ny * ny + nz * nz)
                    if (nl > 1e-6f) { val inv = 1f / nl; nx *= inv; ny *= inv; nz *= inv }
                }

                if (torsoLeanX != 0f) {
                    val ty = py - 0.88f; val tz = pz
                    py = 0.88f + ty * cosTX - tz * sinTX
                    pz = ty * sinTX + tz * cosTX
                    val nty = ny; val ntz = nz
                    ny = nty * cosTX - ntz * sinTX
                    nz = nty * sinTX + ntz * cosTX
                }

                var tR = 1f; var tG = 1f; var tB = 1f
                if (vid != 0 && realPack.isEmpty()) {
                    val origY = src.y[i]
                    if (origY > 0.92f && origY < 1.44f && bId == 0) {
                        tR = shR; tG = shG; tB = shB
                    } else if (origY <= 0.92f && origY > 0.12f) {
                        tR = paR; tG = paG; tB = paB
                    }
                }

                val wpx = m[0] * px + m[4] * py + m[8] * pz + m[12]
                val wpy = m[1] * px + m[5] * py + m[9] * pz + m[13]
                val wpz = m[2] * px + m[6] * py + m[10] * pz + m[14]
                var wnx = m[0] * nx + m[4] * ny + m[8] * nz
                var wny = m[1] * nx + m[5] * ny + m[9] * nz
                var wnz = m[2] * nx + m[6] * ny + m[10] * nz
                val wnl = sqrt(wnx * wnx + wny * wny + wnz * wnz)
                if (wnl > 1e-6f) { val inv = 1f / wnl; wnx *= inv; wny *= inv; wnz *= inv }

                out.addVertex(wpx, wpy, wpz, wnx, wny, wnz, src.u[i], src.v[i], tR, tG, tB, 0.68f, 0.02f, 1f, 0f)
            }
            for (idx in src.indices) out.addIndex(base + idx)
            return
        }

        val l = max(0, min(lod, MeshLODLevel.LOD_COUNT - 1))
        val worldMats = Array(BoneId.COUNT) { M4.identity() }
        evaluatePose(state, phase, rootTransform, worldMats, hv.heightScale, hv.widthScale)
        for (b in 0 until BoneId.COUNT) {
            appendRecolored(out, boneMeshes[b].lods[l], worldMats[b], hv, false)
        }
        appendRecolored(out, hairMeshes[hv.hairStyle].lods[l], worldMats[BoneId.HEAD], hv, true)
        appendRecolored(out, topExtraMeshes[hv.topStyle].lods[l], worldMats[BoneId.CHEST], hv, false)
        if (hv.hasGlasses && hv.hairStyle != 9) {
            appendRecolored(out, glassesMesh.lods[l], worldMats[BoneId.HEAD], hv, false)
        }
    }
}
