package com.phnompenh.drive.engine

object VehicleBodyArch {
    const val SUV = 0
    const val SPORTS_COUPE = 1
    const val SEDAN = 2
    const val HATCHBACK = 3
    const val PICKUP = 4
    const val TAXI = 5
    const val POLICE = 6
    const val BUS = 7
    const val TRUCK = 8
    const val TUKTUK = 9
    const val SCOOTER = 10
    const val UNDERBONE = 11
    const val SPORTBIKE = 12
    const val TOURING_MOTO = 13
    const val COUNT = 14
}

data class VehicleVariant(
    val arch: Int = VehicleBodyArch.SEDAN,
    val baseModel: Int = VehicleModel.SEDAN,
    val paintColor: V3 = V3(0.76f, 0.12f, 0.14f),
    val isMoto: Boolean = false
)

private val kCarPaints = arrayOf(
    V3(0.84f, 0.14f, 0.16f), V3(0.14f, 0.32f, 0.90f), V3(0.90f, 0.91f, 0.94f),
    V3(0.12f, 0.13f, 0.16f), V3(0.58f, 0.60f, 0.65f), V3(0.12f, 0.48f, 0.30f),
    V3(0.90f, 0.68f, 0.14f), V3(0.56f, 0.16f, 0.84f), V3(0.16f, 0.56f, 0.68f),
    V3(0.74f, 0.16f, 0.52f), V3(0.84f, 0.44f, 0.14f), V3(0.22f, 0.32f, 0.56f),
    V3(0.80f, 0.76f, 0.62f), V3(0.18f, 0.24f, 0.20f), V3(0.52f, 0.14f, 0.20f),
    V3(0.10f, 0.26f, 0.52f), V3(0.70f, 0.72f, 0.76f), V3(0.32f, 0.48f, 0.24f),
    V3(0.92f, 0.80f, 0.18f), V3(0.38f, 0.18f, 0.66f)
)

private val kCarArches = intArrayOf(
    VehicleBodyArch.SEDAN, VehicleBodyArch.SUV, VehicleBodyArch.SPORTS_COUPE, VehicleBodyArch.HATCHBACK,
    VehicleBodyArch.PICKUP, VehicleBodyArch.TUKTUK, VehicleBodyArch.SEDAN, VehicleBodyArch.SUV,
    VehicleBodyArch.TAXI, VehicleBodyArch.POLICE, VehicleBodyArch.BUS, VehicleBodyArch.TRUCK
)

fun getVehicleVariant(variantId: Int): VehicleVariant {
    val id = ((variantId % 100) + 100) % 100
    var paint = kCarPaints[(id * 7 + id / 5) % 20]
    if (id >= 60) {
        val m = id - 60
        val motoArch = intArrayOf(
            VehicleBodyArch.SCOOTER, VehicleBodyArch.UNDERBONE,
            VehicleBodyArch.SPORTBIKE, VehicleBodyArch.TOURING_MOTO
        )
        return VehicleVariant(motoArch[m % 4], VehicleModel.MOTO, paint, true)
    }
    val arch = kCarArches[id % 12]
    val baseModel = when (arch) {
        VehicleBodyArch.SUV -> VehicleModel.SUV
        VehicleBodyArch.PICKUP -> VehicleModel.PICKUP
        VehicleBodyArch.TUKTUK -> { paint = V3(0.76f, 0.12f, 0.14f); VehicleModel.TUKTUK }
        VehicleBodyArch.BUS -> VehicleModel.BUS
        VehicleBodyArch.TRUCK -> VehicleModel.TRUCK
        VehicleBodyArch.TAXI -> { paint = V3(0.90f, 0.70f, 0.12f); VehicleModel.SEDAN }
        VehicleBodyArch.POLICE -> { paint = V3(0.14f, 0.20f, 0.34f); VehicleModel.SEDAN }
        else -> VehicleModel.SEDAN
    }
    return VehicleVariant(arch, baseModel, paint, false)
}

data class WheelMount(
    val offset: V3,
    val radius: Float,
    val width: Float,
    val steerable: Boolean
)

class VehicleAsset {
    val body = LODGroup()
    val wheel = LODGroup()
    var wheels: List<WheelMount> = emptyList()
    var collision = CollisionBox()
}

class VehicleMeshLibrary {
    private val assets = ArrayList<VehicleAsset>()

    fun count(): Int = assets.size

    fun getByArch(arch: Int): VehicleAsset =
        if (arch in assets.indices) assets[arch] else assets[0]

    fun archForModel(model: Int): Int = when (model) {
        VehicleModel.SUV -> VehicleBodyArch.SUV
        VehicleModel.SEDAN -> VehicleBodyArch.SPORTS_COUPE
        VehicleModel.TUKTUK -> VehicleBodyArch.TUKTUK
        VehicleModel.MOTO -> VehicleBodyArch.SPORTBIKE
        VehicleModel.PICKUP -> VehicleBodyArch.PICKUP
        VehicleModel.BUS -> VehicleBodyArch.BUS
        VehicleModel.TRUCK -> VehicleBodyArch.TRUCK
        else -> VehicleBodyArch.SPORTS_COUPE
    }

    fun get(model: Int): VehicleAsset = getByArch(archForModel(model))

    private fun addSteeringWheel(mb: MeshBuilder, center: V3, radius: Float, lod: Int) {
        if (lod >= MeshLODLevel.LOD2) return
        val tilt = M4.translate(center) * M4.rotX(-0.52f)
        mb.setMaterial(Materials.darkTrim())
        mb.addCylinder(V3(), radius * 0.14f, radius * 0.12f, 0.28f, if (lod == MeshLODLevel.LOD0) 8 else 6, true, true, tilt)
        val segs = if (lod == MeshLODLevel.LOD0) 10 else 6
        for (i in 0 until segs) {
            val a = (i.toFloat() / segs) * TWO_PI_F
            val segXform = tilt * M4.rotY(a)
            mb.addBox(V3(0f, 0.28f, radius), V3(radius * 0.65f, 0.032f, 0.032f), segXform)
        }
        mb.addBox(V3(0f, 0.28f, 0f), V3(radius * 1.8f, 0.025f, 0.04f), tilt)
    }

    private fun addSeat(mb: MeshBuilder, base: V3, width: Float, lod: Int) {
        if (lod >= MeshLODLevel.LOD2) return
        mb.setMaterial(Materials.interiorSeat())
        mb.addBeveledBox(base + V3(0f, 0.08f, 0f), V3(width, 0.14f, 0.46f), 0.025f)
        val backRot = M4.translate(base + V3(0f, 0.34f, -0.18f)) * M4.rotX(-0.18f)
        mb.addBeveledBox(V3(), V3(width * 0.94f, 0.52f, 0.12f), 0.025f, backRot)
        if (lod == MeshLODLevel.LOD0) {
            mb.addBeveledBox(base + V3(0f, 0.66f, -0.23f), V3(width * 0.50f, 0.16f, 0.09f), 0.02f)
        }
    }

    private fun buildFourWheelCarBody(
        out: MeshData, lod: Int, paintColor: V3, len: Float, wid: Float,
        bodyH: Float, cabinH: Float, hoodLen: Float, trunkLen: Float,
        isSuv: Boolean, isPickup: Boolean
    ) {
        val mb = MeshBuilder(out)
        val hw = wid * 0.5f
        val hl = len * 0.5f
        val groundClear = if (isSuv) 0.26f else 0.20f

        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(paintColor))
            mb.addBox(V3(0f, groundClear + bodyH * 0.5f, 0f), V3(wid, bodyH, len))
            val cabLen = len - hoodLen - trunkLen
            val cabZ = -hl + trunkLen + cabLen * 0.5f
            mb.setMaterial(Materials.glass())
            mb.addBox(V3(0f, groundClear + bodyH + cabinH * 0.5f, cabZ), V3(wid * 0.86f, cabinH, cabLen))
            return
        }

        val bev = if (lod == MeshLODLevel.LOD0) 0.055f else 0.03f
        val wheelFrontZ = if (isPickup) 1.68f else if (isSuv) 1.48f else 1.42f
        val wheelRearZ = if (isPickup) -1.58f else if (isSuv) -1.46f else -1.40f
        val archR = if (isPickup) 0.48f else if (isSuv) 0.45f else 0.40f

        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, groundClear + 0.08f, 0f), V3(wid * 0.68f, 0.16f, len * 0.92f))
        val midLen = (wheelFrontZ - archR) - (wheelRearZ + archR)
        val midZ = (wheelFrontZ - archR + wheelRearZ + archR) * 0.5f
        if (midLen > 0.4f) {
            mb.addBeveledBox(V3(0f, groundClear + 0.08f, midZ), V3(wid * 0.98f, 0.16f, midLen), 0.02f)
        }
        mb.addBeveledBox(V3(0f, groundClear + 0.15f, hl - 0.07f), V3(wid * 0.98f, 0.24f, 0.20f), bev)
        mb.addBeveledBox(V3(0f, groundClear + 0.16f, -hl + 0.07f), V3(wid * 0.98f, 0.24f, 0.20f), bev)

        mb.setMaterial(Materials.carPaint(paintColor))
        if (isPickup) {
            val bedLen = len * 0.38f
            val cabBodyLen = len - bedLen - 0.08f
            val cabBodyZ = hl - cabBodyLen * 0.5f
            val bedZ = -hl + bedLen * 0.5f
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.52f, cabBodyZ), V3(wid * 0.96f, bodyH * 0.96f, cabBodyLen), bev)
            mb.addBox(V3(0f, groundClear + 0.16f, bedZ), V3(wid * 0.96f, 0.14f, bedLen))
            mb.addBeveledBox(V3(-hw + 0.07f, groundClear + bodyH * 0.54f, bedZ), V3(0.14f, bodyH * 0.85f, bedLen), bev * 0.6f)
            mb.addBeveledBox(V3(hw - 0.07f, groundClear + bodyH * 0.54f, bedZ), V3(0.14f, bodyH * 0.85f, bedLen), bev * 0.6f)
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.54f, -hl + 0.07f), V3(wid * 0.96f, bodyH * 0.85f, 0.14f), bev * 0.6f)
        } else {
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.68f, 0f), V3(wid, bodyH * 0.64f, len * 0.96f), bev)
            if (midLen > 0.4f) {
                mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.32f, midZ), V3(wid, bodyH * 0.44f, midLen), bev * 0.6f)
            }
            val noseLen = (hl - 0.06f) - (wheelFrontZ + archR)
            if (noseLen > 0.12f) {
                mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.32f, wheelFrontZ + archR + noseLen * 0.5f), V3(wid * 0.96f, bodyH * 0.42f, noseLen), bev * 0.5f)
            }
            val tailLen = (wheelRearZ - archR) - (-hl + 0.06f)
            if (tailLen > 0.12f) {
                mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.32f, -hl + 0.06f + tailLen * 0.5f), V3(wid * 0.96f, bodyH * 0.42f, tailLen), bev * 0.5f)
            }
            if (lod <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.darkTrim())
                for (wz in floatArrayOf(wheelFrontZ, wheelRearZ)) {
                    for (sx in floatArrayOf(-1f, 1f)) {
                        mb.addBeveledBox(V3(sx * (hw - 0.16f), groundClear + 0.16f, wz), V3(0.32f, 0.34f, archR * 1.65f), 0.02f)
                        mb.setMaterial(Materials.carPaint(paintColor))
                        mb.addBeveledBox(V3(sx * (hw - 0.03f), groundClear + bodyH * 0.56f, wz), V3(0.12f, 0.09f, archR * 1.92f), 0.02f)
                        mb.setMaterial(Materials.darkTrim())
                    }
                }
            }
        }

        mb.setMaterial(Materials.carPaint(paintColor))
        val hoodRot = M4.translate(V3(0f, groundClear + bodyH - 0.01f, hl - hoodLen * 0.5f - 0.04f)) * M4.rotX(0.06f)
        mb.addBeveledBox(V3(), V3(wid * 0.90f, 0.10f, hoodLen * 0.92f), bev * 0.5f, hoodRot)

        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, groundClear + bodyH * 0.52f, hl - 0.01f), V3(wid * 0.48f, bodyH * 0.36f, 0.05f))
        mb.setMaterial(Materials.chrome())
        mb.addBox(V3(0f, groundClear + bodyH * 0.62f, hl + 0.005f), V3(wid * 0.46f, 0.035f, 0.04f))
        mb.addBox(V3(0f, groundClear + bodyH * 0.48f, hl + 0.005f), V3(wid * 0.42f, 0.035f, 0.04f))
        mb.addBox(V3(0f, groundClear + bodyH * 0.72f, hl + 0.008f), V3(0.11f, 0.055f, 0.03f))

        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.concrete(V3(0.94f, 0.95f, 0.97f)))
            mb.addBox(V3(0f, groundClear + 0.24f, hl + 0.02f), V3(0.42f, 0.11f, 0.02f))
            mb.addBox(V3(0f, groundClear + bodyH * 0.56f, -hl - 0.01f), V3(0.42f, 0.11f, 0.02f))
        }

        mb.setMaterial(Materials.headlight())
        mb.addBeveledBox(V3(-hw + 0.24f, groundClear + bodyH * 0.62f, hl - 0.02f), V3(0.32f, 0.14f, 0.08f), 0.02f)
        mb.addBeveledBox(V3(hw - 0.24f, groundClear + bodyH * 0.62f, hl - 0.02f), V3(0.32f, 0.14f, 0.08f), 0.02f)
        mb.setMaterial(Materials.brakeLight())
        mb.addBeveledBox(V3(-hw + 0.22f, groundClear + bodyH * 0.68f, -hl + 0.02f), V3(0.34f, 0.15f, 0.08f), 0.02f)
        mb.addBeveledBox(V3(hw - 0.22f, groundClear + bodyH * 0.68f, -hl + 0.02f), V3(0.34f, 0.15f, 0.08f), 0.02f)
        if (lod == MeshLODLevel.LOD0) {
            mb.setMaterial(Materials.concrete(V3(0.96f, 0.96f, 0.96f)))
            mb.addBox(V3(-hw + 0.22f, groundClear + bodyH * 0.63f, -hl + 0.015f), V3(0.16f, 0.045f, 0.085f))
            mb.addBox(V3(hw - 0.22f, groundClear + bodyH * 0.63f, -hl + 0.015f), V3(0.16f, 0.045f, 0.085f))
        }

        val cabLen = len - hoodLen - trunkLen
        val cabZ = -hl + trunkLen + cabLen * 0.5f
        val cabBaseY = groundClear + bodyH
        val roofY = cabBaseY + cabinH

        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.darkTrim())
            mb.addBox(V3(0f, cabBaseY - 0.08f, cabZ + cabLen * 0.36f), V3(wid * 0.82f, 0.20f, 0.36f))
            addSteeringWheel(mb, V3(-hw * 0.42f, cabBaseY - 0.04f, cabZ + cabLen * 0.24f), 0.18f, lod)
            addSeat(mb, V3(-hw * 0.42f, cabBaseY - 0.24f, cabZ + 0.05f), 0.48f, lod)
            addSeat(mb, V3(hw * 0.42f, cabBaseY - 0.24f, cabZ + 0.05f), 0.48f, lod)
            if (!isPickup && cabLen > 1.7f) {
                addSeat(mb, V3(0f, cabBaseY - 0.24f, cabZ - cabLen * 0.28f), wid * 0.72f, lod)
            }
        }

        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(0f, cabBaseY + cabinH * 0.44f, cabZ - 0.04f), V3(wid * 0.82f, cabinH * 0.84f, cabLen * 0.78f), 0.04f)
        val wsRot = M4.translate(V3(0f, cabBaseY + cabinH * 0.46f, cabZ + cabLen * 0.40f)) * M4.rotX(0.48f)
        mb.addBox(V3(), V3(wid * 0.80f, cabinH * 1.08f, 0.06f), wsRot)
        val rearSlope = if (isSuv) -0.22f else if (isPickup) -0.08f else -0.52f
        val rwRot = M4.translate(V3(0f, cabBaseY + cabinH * 0.46f, cabZ - cabLen * 0.40f)) * M4.rotX(rearSlope)
        mb.addBox(V3(), V3(wid * 0.78f, cabinH * 1.06f, 0.06f), rwRot)

        mb.setMaterial(Materials.carPaint(paintColor))
        val roofLen = if (isSuv) cabLen * 0.82f else if (isPickup) cabLen * 0.78f else cabLen * 0.66f
        mb.addBeveledBox(V3(0f, roofY - 0.04f, cabZ - (if (isSuv) 0.04f else 0.02f)), V3(wid * 0.84f, 0.08f, roofLen), 0.03f)

        val pillarW = 0.085f
        for (sx in floatArrayOf(-1f, 1f)) {
            val px = sx * (wid * 0.41f)
            val aPil = M4.translate(V3(px, cabBaseY + cabinH * 0.48f, cabZ + cabLen * 0.40f)) * M4.rotX(0.48f)
            mb.addBox(V3(), V3(pillarW, cabinH * 1.12f, 0.08f), aPil)
            mb.addBox(V3(px, cabBaseY + cabinH * 0.48f, cabZ), V3(pillarW, cabinH * 0.96f, 0.11f))
            val cPil = M4.translate(V3(px, cabBaseY + cabinH * 0.48f, cabZ - cabLen * 0.40f)) * M4.rotX(rearSlope)
            mb.addBox(V3(), V3(pillarW, cabinH * 1.10f, 0.11f), cPil)
            if (lod <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.chrome())
                mb.addBox(V3(sx * (hw + 0.01f), groundClear + bodyH * 0.78f, cabZ + 0.12f), V3(0.03f, 0.035f, 0.14f))
                mb.addBox(V3(sx * (hw + 0.01f), groundClear + bodyH * 0.78f, cabZ - 0.44f), V3(0.03f, 0.035f, 0.14f))
                if (lod == MeshLODLevel.LOD0) {
                    mb.setMaterial(Materials.carPaint(paintColor))
                    mb.addBeveledBox(V3(sx * (hw + 0.09f), cabBaseY + 0.08f, cabZ + cabLen * 0.34f), V3(0.17f, 0.10f, 0.08f), 0.02f)
                }
                mb.setMaterial(Materials.carPaint(paintColor))
            }
        }
        if (isSuv && lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.darkTrim())
            for (sx in floatArrayOf(-1f, 1f)) {
                mb.addBox(V3(sx * wid * 0.34f, roofY + 0.04f, cabZ - 0.05f), V3(0.05f, 0.05f, roofLen * 0.84f))
            }
        }
        if (lod == MeshLODLevel.LOD0) {
            mb.setMaterial(Materials.chrome())
            mb.addCylinder(V3(hw * 0.52f, groundClear + 0.06f, -hl - 0.02f), 0.04f, 0.04f, 0.14f, 8)
        }
    }

    private fun buildSportsCoupeBody(out: MeshData, lod: Int, paintColor: V3) {
        val mb = MeshBuilder(out)
        val len = 4.65f; val wid = 1.92f
        val hw = wid * 0.5f; val hl = len * 0.5f
        val groundClear = 0.16f; val bodyH = 0.50f; val cabinH = 0.50f
        val hoodLen = 1.48f; val trunkLen = 0.72f
        val cabLen = len - hoodLen - trunkLen
        val cabZ = -hl + trunkLen + cabLen * 0.5f
        val cabBaseY = groundClear + bodyH
        val roofY = cabBaseY + cabinH

        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(paintColor))
            mb.addBox(V3(0f, groundClear + bodyH * 0.5f, 0f), V3(wid, bodyH, len))
            mb.setMaterial(Materials.glass())
            mb.addBox(V3(0f, cabBaseY + cabinH * 0.45f, cabZ), V3(wid * 0.80f, cabinH * 0.90f, cabLen * 0.82f))
            return
        }

        val bev = if (lod == MeshLODLevel.LOD0) 0.055f else 0.03f
        val wheelFrontZ = 1.40f; val wheelRearZ = -1.36f; val archR = 0.40f
        val midLen = (wheelFrontZ - archR) - (wheelRearZ + archR)
        val midZ = (wheelFrontZ - archR + wheelRearZ + archR) * 0.5f

        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, groundClear + 0.06f, 0f), V3(wid * 0.68f, 0.12f, len * 0.92f))
        mb.addBeveledBox(V3(0f, groundClear + 0.04f, hl - 0.06f), V3(wid * 0.98f, 0.07f, 0.24f), 0.015f)
        mb.addBeveledBox(V3(0f, groundClear + 0.07f, midZ), V3(wid * 0.99f, 0.11f, midLen), 0.015f)
        mb.addBeveledBox(V3(0f, groundClear + 0.08f, -hl + 0.07f), V3(wid * 0.97f, 0.15f, 0.22f), 0.02f)

        mb.setMaterial(Materials.carPaint(paintColor))
        mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.66f, 0f), V3(wid, bodyH * 0.66f, len * 0.96f), bev)
        if (midLen > 0.3f) {
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.30f, midZ), V3(wid * 0.98f, bodyH * 0.40f, midLen), bev * 0.6f)
        }
        val noseLen = (hl - 0.06f) - (wheelFrontZ + archR)
        if (noseLen > 0.10f) {
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.30f, wheelFrontZ + archR + noseLen * 0.5f), V3(wid * 0.94f, bodyH * 0.38f, noseLen), bev * 0.5f)
        }
        val tailLen = (wheelRearZ - archR) - (-hl + 0.06f)
        if (tailLen > 0.10f) {
            mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.30f, -hl + 0.06f + tailLen * 0.5f), V3(wid * 0.96f, bodyH * 0.40f, tailLen), bev * 0.5f)
        }
        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.darkTrim())
            for (wz in floatArrayOf(wheelFrontZ, wheelRearZ)) {
                for (sx in floatArrayOf(-1f, 1f)) {
                    mb.addBeveledBox(V3(sx * (hw - 0.16f), groundClear + 0.16f, wz), V3(0.32f, 0.34f, archR * 1.65f), 0.02f)
                    mb.addBeveledBox(V3(sx * (hw - 0.02f), groundClear + bodyH * 0.56f, wz), V3(0.11f, 0.09f, archR * 1.92f), 0.02f)
                }
            }
        }

        mb.setMaterial(Materials.carPaint(paintColor))
        val hoodRot = M4.translate(V3(0f, groundClear + bodyH - 0.02f, hl - hoodLen * 0.5f - 0.04f)) * M4.rotX(0.085f)
        mb.addBeveledBox(V3(), V3(wid * 0.88f, 0.09f, hoodLen * 0.94f), bev * 0.5f, hoodRot)
        if (lod <= MeshLODLevel.LOD1) {
            // Two-tone GTA tuner accent & central hood scoop
            val tunerAccent = PbrMat(V3(0.16f, 0.34f, 0.92f), 0.14f, 0.50f, 1f, 0f)
            mb.setMaterial(tunerAccent)
            mb.addBeveledBox(V3(0f, 0.042f, 0.02f), V3(wid * 0.34f, 0.03f, hoodLen * 0.86f), 0.01f, hoodRot)
            mb.addBeveledBox(V3(-hw + 0.01f, groundClear + bodyH * 0.54f, midZ), V3(0.03f, 0.10f, midLen * 0.92f), 0.008f)
            mb.addBeveledBox(V3(hw - 0.01f, groundClear + bodyH * 0.54f, midZ), V3(0.03f, 0.10f, midLen * 0.92f), 0.008f)
            mb.setMaterial(Materials.darkTrim())
            mb.addBeveledBox(V3(0f, 0.068f, -0.08f), V3(0.42f, 0.055f, 0.48f), 0.015f, hoodRot)
        }
        // Raised GT rear wing spoiler (struts + endplates + airfoil)
        mb.setMaterial(Materials.darkTrim())
        for (sx in floatArrayOf(-1f, 1f)) {
            mb.addBox(V3(sx * wid * 0.31f, cabBaseY + 0.14f, -hl + 0.18f), V3(0.045f, 0.22f, 0.12f))
            mb.addBeveledBox(V3(sx * wid * 0.45f, cabBaseY + 0.25f, -hl + 0.16f), V3(0.03f, 0.12f, 0.24f), 0.008f)
        }
        mb.setMaterial(Materials.carPaint(paintColor))
        val wingRot = M4.translate(V3(0f, cabBaseY + 0.26f, -hl + 0.16f)) * M4.rotX(-0.08f)
        mb.addBeveledBox(V3(), V3(wid * 0.90f, 0.045f, 0.22f), 0.014f, wingRot)

        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, groundClear + bodyH * 0.44f, hl - 0.01f), V3(wid * 0.54f, bodyH * 0.32f, 0.05f))
        mb.setMaterial(Materials.headlight())
        mb.addBeveledBox(V3(-hw + 0.25f, groundClear + bodyH * 0.58f, hl - 0.03f), V3(0.36f, 0.11f, 0.08f), 0.02f)
        mb.addBeveledBox(V3(hw - 0.25f, groundClear + bodyH * 0.58f, hl - 0.03f), V3(0.36f, 0.11f, 0.08f), 0.02f)

        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, groundClear + bodyH * 0.66f, -hl + 0.01f), V3(wid * 0.88f, 0.14f, 0.05f))
        mb.setMaterial(Materials.brakeLight())
        mb.addBeveledBox(V3(0f, groundClear + bodyH * 0.66f, -hl + 0.005f), V3(wid * 0.84f, 0.045f, 0.05f), 0.01f)
        mb.addBeveledBox(V3(-hw + 0.23f, groundClear + bodyH * 0.66f, -hl + 0.01f), V3(0.34f, 0.11f, 0.07f), 0.02f)
        mb.addBeveledBox(V3(hw - 0.23f, groundClear + bodyH * 0.66f, -hl + 0.01f), V3(0.34f, 0.11f, 0.07f), 0.02f)

        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.concrete(V3(0.94f, 0.95f, 0.97f)))
            mb.addBox(V3(0f, groundClear + bodyH * 0.42f, -hl - 0.01f), V3(0.42f, 0.11f, 0.02f))
        }

        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(0f, cabBaseY + cabinH * 0.42f, cabZ + 0.04f), V3(wid * 0.78f, cabinH * 0.82f, cabLen * 0.62f), 0.04f)
        val wsRot = M4.translate(V3(0f, cabBaseY + cabinH * 0.44f, cabZ + cabLen * 0.36f)) * M4.rotX(0.58f)
        mb.addBox(V3(), V3(wid * 0.76f, cabinH * 1.10f, 0.06f), wsRot)
        val rearSlope = -0.78f
        val rwRot = M4.translate(V3(0f, cabBaseY + cabinH * 0.40f, cabZ - cabLen * 0.38f)) * M4.rotX(rearSlope)
        mb.addBox(V3(), V3(wid * 0.75f, cabinH * 1.28f, 0.06f), rwRot)

        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.darkTrim())
            for (lv in 0 until 5) {
                val t = (lv - 2) * 0.13f
                mb.addBox(V3(0f, t, -0.045f), V3(wid * 0.70f, 0.025f, 0.055f), rwRot)
            }
        }

        mb.setMaterial(Materials.carPaint(paintColor))
        mb.addBeveledBox(V3(0f, roofY - 0.04f, cabZ + 0.04f), V3(wid * 0.78f, 0.07f, cabLen * 0.46f), 0.03f)
        val pillarW = 0.08f
        for (sx in floatArrayOf(-1f, 1f)) {
            val px = sx * (wid * 0.39f)
            val aPil = M4.translate(V3(px, cabBaseY + cabinH * 0.46f, cabZ + cabLen * 0.36f)) * M4.rotX(0.58f)
            mb.addBox(V3(), V3(pillarW, cabinH * 1.12f, 0.075f), aPil)
            val cPil = M4.translate(V3(px, cabBaseY + cabinH * 0.42f, cabZ - cabLen * 0.38f)) * M4.rotX(rearSlope)
            mb.addBox(V3(), V3(pillarW * 1.2f, cabinH * 1.30f, 0.09f), cPil)
            if (lod <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.chrome())
                mb.addBox(V3(sx * (hw + 0.01f), groundClear + bodyH * 0.76f, cabZ + 0.04f), V3(0.025f, 0.03f, 0.13f))
                if (lod == MeshLODLevel.LOD0) {
                    mb.setMaterial(Materials.carPaint(paintColor))
                    mb.addBeveledBox(V3(sx * (hw + 0.08f), cabBaseY + 0.07f, cabZ + cabLen * 0.32f), V3(0.16f, 0.09f, 0.07f), 0.02f)
                }
                mb.setMaterial(Materials.carPaint(paintColor))
            }
        }
        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.chrome())
            for (sx in floatArrayOf(-1f, 1f)) {
                mb.addCylinder(V3(sx * hw * 0.56f, groundClear + 0.06f, -hl - 0.02f), 0.042f, 0.042f, 0.14f, 8)
            }
        }
    }

    private fun buildTukTukBody(out: MeshData, lod: Int) {
        val mb = MeshBuilder(out)
        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(V3(0.76f, 0.10f, 0.12f)))
            mb.addBox(V3(0f, 0.90f, -0.35f), V3(1.42f, 1.52f, 2.35f))
            return
        }
        val motoBlack = PbrMat(V3(0.06f, 0.06f, 0.08f), 0.18f, 0.24f, 1f, 0f)
        val maroonSeat = PbrMat(V3(0.48f, 0.07f, 0.10f), 0.58f, 0f, 1f, 0f)
        val canopyRed = Materials.fabric(V3(0.72f, 0.09f, 0.11f))
        val trimGold = Materials.gold()

        // Chassis frame & tow tongue connecting moto front to passenger carriage
        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, 0.30f, -0.22f), V3(1.18f, 0.09f, 2.18f))
        mb.addBox(V3(0f, 0.42f, 0.08f), V3(0.15f, 0.10f, 0.78f))
        // Step-board footrests inside passenger cabin
        mb.addBox(V3(0f, 0.37f, -0.52f), V3(1.26f, 0.05f, 0.56f))

        // Front motorcycle tractor unit (black underbone moto like Phnom Penh Tuk-Tuk)
        mb.setMaterial(Materials.steel())
        mb.addBox(V3(0f, 0.48f, 0.72f), V3(0.24f, 0.28f, 0.52f))
        mb.setMaterial(motoBlack)
        mb.addBeveledBox(V3(0f, 0.72f, 0.92f), V3(0.34f, 0.34f, 0.34f), 0.04f)
        mb.addBeveledBox(V3(0f, 0.64f, 0.68f), V3(0.28f, 0.24f, 0.40f), 0.03f)
        // Curved front wheel fender + side leg-shield flares
        mb.addBeveledBox(V3(0f, 0.44f, 1.07f), V3(0.17f, 0.08f, 0.36f), 0.025f)
        if (lod <= MeshLODLevel.LOD1) {
            mb.addBeveledBox(V3(-0.18f, 0.60f, 0.84f), V3(0.08f, 0.40f, 0.22f), 0.02f)
            mb.addBeveledBox(V3(0.18f, 0.60f, 0.84f), V3(0.08f, 0.40f, 0.22f), 0.02f)
        }
        // Moto saddle & handlebar fairing
        mb.setMaterial(Materials.interiorSeat())
        mb.addBeveledBox(V3(0f, 0.76f, 0.46f), V3(0.27f, 0.11f, 0.56f), 0.03f)
        mb.setMaterial(motoBlack)
        mb.addBeveledBox(V3(0f, 1.02f, 0.90f), V3(0.46f, 0.16f, 0.22f), 0.03f)
        mb.setMaterial(Materials.glass())
        val visorX = M4.translate(0f, 1.15f, 0.95f) * M4.rotX(0.42f)
        mb.addBeveledBox(V3(), V3(0.36f, 0.20f, 0.04f), 0.01f, visorX)

        mb.setMaterial(Materials.chrome())
        val forkRot = M4.translate(V3(0f, 0.64f, 0.96f)) * M4.rotX(0.32f)
        mb.addCylinder(V3(-0.075f, -0.32f, 0f), 0.024f, 0.024f, 0.68f, 6, true, true, forkRot)
        mb.addCylinder(V3(0.075f, -0.32f, 0f), 0.024f, 0.024f, 0.68f, 6, true, true, forkRot)
        mb.addBox(V3(0f, 1.02f, 0.85f), V3(0.68f, 0.038f, 0.038f))
        if (lod <= MeshLODLevel.LOD1) {
            // Grips & rearview mirrors
            mb.setMaterial(Materials.darkTrim())
            mb.addBox(V3(-0.32f, 1.02f, 0.84f), V3(0.12f, 0.045f, 0.045f))
            mb.addBox(V3(0.32f, 1.02f, 0.84f), V3(0.12f, 0.045f, 0.045f))
            mb.setMaterial(Materials.chrome())
            mb.addCylinder(V3(-0.26f, 1.04f, 0.86f), 0.01f, 0.01f, 0.14f, 5)
            mb.addCylinder(V3(0.26f, 1.04f, 0.86f), 0.01f, 0.01f, 0.14f, 5)
            mb.setMaterial(motoBlack)
            mb.addBeveledBox(V3(-0.28f, 1.18f, 0.86f), V3(0.11f, 0.07f, 0.03f), 0.01f)
            mb.addBeveledBox(V3(0.28f, 1.18f, 0.86f), V3(0.11f, 0.07f, 0.03f), 0.01f)
            // Exhaust pipe
            mb.setMaterial(Materials.chrome())
            mb.addBox(V3(0.18f, 0.32f, 0.42f), V3(0.06f, 0.07f, 0.68f))
        }

        // Carriage tub (crimson lacquered body + curved rear wheel fenders)
        mb.setMaterial(Materials.carPaint(V3(0.74f, 0.09f, 0.11f)))
        mb.addBeveledBox(V3(0f, 0.46f, -0.78f), V3(1.36f, 0.18f, 1.40f), 0.03f)
        mb.addBeveledBox(V3(-0.63f, 0.68f, -0.78f), V3(0.10f, 0.38f, 1.38f), 0.03f)
        mb.addBeveledBox(V3(0.63f, 0.68f, -0.78f), V3(0.10f, 0.38f, 1.38f), 0.03f)
        mb.addBeveledBox(V3(0f, 0.74f, -1.42f), V3(1.34f, 0.48f, 0.10f), 0.03f)
        // Curved rear fender arches over the rear wheels
        for (sx in floatArrayOf(-0.66f, 0.66f)) {
            mb.addBeveledBox(V3(sx, 0.56f, -0.92f), V3(0.19f, 0.07f, 0.52f), 0.02f)
        }

        // Ornate Khmer gold filigree trims & side rails
        mb.setMaterial(trimGold)
        mb.addBox(V3(-0.63f, 0.89f, -0.78f), V3(0.12f, 0.055f, 1.40f))
        mb.addBox(V3(0.63f, 0.89f, -0.78f), V3(0.12f, 0.055f, 1.40f))
        mb.addBox(V3(0f, 1.00f, -1.42f), V3(1.36f, 0.075f, 0.12f))
        if (lod <= MeshLODLevel.LOD1) {
            mb.addBox(V3(0f, 0.60f, -1.475f), V3(1.22f, 0.045f, 0.025f))
            mb.addBox(V3(-0.69f, 0.62f, -0.78f), V3(0.025f, 0.045f, 1.24f))
            mb.addBox(V3(0.69f, 0.62f, -0.78f), V3(0.025f, 0.045f, 1.24f))
            // Decorative filigree posts along carriage sides and front-facing backrest panel
            for (zOff in floatArrayOf(-1.24f, -0.96f, -0.68f, -0.40f)) {
                mb.addCylinder(V3(-0.685f, 0.62f, zOff), 0.018f, 0.018f, 0.26f, 5)
                mb.addCylinder(V3(0.685f, 0.62f, zOff), 0.018f, 0.018f, 0.26f, 5)
            }
            // Front-facing small jump seat panel with Khmer gold motif at front of carriage
            mb.setMaterial(Materials.carPaint(V3(0.74f, 0.09f, 0.11f)))
            mb.addBeveledBox(V3(0f, 0.66f, -0.20f), V3(1.10f, 0.34f, 0.10f), 0.02f)
            mb.setMaterial(trimGold)
            mb.addBox(V3(0f, 0.84f, -0.20f), V3(1.12f, 0.05f, 0.11f))
            mb.addBox(V3(0f, 0.66f, -0.145f), V3(0.86f, 0.16f, 0.02f))
        }

        // Tufted maroon passenger rear bench + front jump cushion
        mb.setMaterial(maroonSeat)
        mb.addBeveledBox(V3(0f, 0.58f, -1.04f), V3(1.14f, 0.15f, 0.52f), 0.03f)
        mb.addBeveledBox(V3(0f, 0.85f, -1.30f), V3(1.14f, 0.44f, 0.13f), 0.03f)
        if (lod <= MeshLODLevel.LOD1) {
            mb.addBeveledBox(V3(0f, 0.56f, -0.34f), V3(1.06f, 0.11f, 0.30f), 0.02f)
        }

        // Chrome canopy support poles
        mb.setMaterial(Materials.chrome())
        for (sx in floatArrayOf(-0.60f, 0.60f)) {
            for (sz in floatArrayOf(-0.18f, -1.38f)) {
                mb.addCylinder(V3(sx, 0.86f, sz), 0.021f, 0.021f, 0.90f, if (lod == MeshLODLevel.LOD0) 8 else 5)
            }
        }

        // Arched red cloth canopy with scalloped valance and gold trim (6 angled ribs)
        mb.setMaterial(canopyRed)
        val roofZ = -0.78f
        val roofLen = 1.62f
        val archSegs = if (lod <= MeshLODLevel.LOD1) 5 else 3
        val archHalfW = 0.72f
        for (a in 0 until archSegs) {
            val t0 = -1f + 2f * a / archSegs
            val t1 = -1f + 2f * (a + 1) / archSegs
            val tm = (t0 + t1) * 0.5f
            val x = tm * archHalfW
            val y = 1.76f + 0.14f * (1f - tm * tm)
            val tilt = -tm * 0.28f
            val segW = (archHalfW * 2f / archSegs) * 1.06f
            val xf = M4.translate(x, y, roofZ) * M4.rotZ(tilt)
            mb.addBeveledBox(V3(), V3(segW, 0.06f, roofLen), 0.02f, xf)
        }
        // Hanging awning valance skirt + golden trim stripe around all 4 edges
        mb.addBox(V3(-archHalfW, 1.70f, roofZ), V3(0.03f, 0.14f, roofLen))
        mb.addBox(V3(archHalfW, 1.70f, roofZ), V3(0.03f, 0.14f, roofLen))
        mb.addBox(V3(0f, 1.70f, roofZ + roofLen * 0.5f), V3(archHalfW * 2f, 0.14f, 0.03f))
        mb.addBox(V3(0f, 1.70f, roofZ - roofLen * 0.5f), V3(archHalfW * 2f, 0.14f, 0.03f))
        mb.setMaterial(trimGold)
        mb.addBox(V3(-archHalfW - 0.005f, 1.635f, roofZ), V3(0.035f, 0.035f, roofLen + 0.02f))
        mb.addBox(V3(archHalfW + 0.005f, 1.635f, roofZ), V3(0.035f, 0.035f, roofLen + 0.02f))
        mb.addBox(V3(0f, 1.635f, roofZ + roofLen * 0.5f + 0.005f), V3(archHalfW * 2f + 0.02f, 0.035f, 0.035f))
        mb.addBox(V3(0f, 1.635f, roofZ - roofLen * 0.5f - 0.005f), V3(archHalfW * 2f + 0.02f, 0.035f, 0.035f))

        // Lights
        mb.setMaterial(Materials.headlight())
        mb.addCylinder(V3(0f, 0.98f, 1.03f), 0.085f, 0.085f, 0.05f, 8)
        mb.setMaterial(Materials.brakeLight())
        mb.addBox(V3(-0.48f, 0.56f, -1.49f), V3(0.16f, 0.09f, 0.04f))
        mb.addBox(V3(0.48f, 0.56f, -1.49f), V3(0.16f, 0.09f, 0.04f))
    }

    private fun buildBusBody(out: MeshData, lod: Int) {
        val mb = MeshBuilder(out)
        val len = 10.6f; val wid = 2.48f; val h = 2.85f
        val hw = wid * 0.5f; val hl = len * 0.5f
        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(V3(0.16f, 0.44f, 0.78f)))
            mb.addBox(V3(0f, 0.35f + h * 0.5f, 0f), V3(wid, h, len))
            return
        }
        mb.setMaterial(Materials.carPaint(V3(0.16f, 0.44f, 0.78f)))
        mb.addBeveledBox(V3(0f, 0.36f + 0.65f, 0f), V3(wid, 1.30f, len), 0.06f)
        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, 0.42f, hl - 0.05f), V3(wid * 0.98f, 0.26f, 0.16f))
        mb.addBox(V3(0f, 0.42f, -hl + 0.05f), V3(wid * 0.98f, 0.26f, 0.16f))
        mb.setMaterial(Materials.glass())
        mb.addBox(V3(0f, 0.36f + 1.85f, 0f), V3(wid * 0.96f, 1.05f, len * 0.96f))
        mb.setMaterial(Materials.carPaint(V3(0.92f, 0.94f, 0.96f)))
        mb.addBeveledBox(V3(0f, 0.36f + h - 0.14f, 0f), V3(wid, 0.28f, len), 0.05f)
        val bays = if (lod == MeshLODLevel.LOD0) 6 else 4
        for (i in 0..bays) {
            val z = -hl + 0.4f + (i.toFloat() / bays) * (len - 0.8f)
            mb.addBox(V3(-hw + 0.03f, 0.36f + 1.85f, z), V3(0.08f, 1.08f, 0.16f))
            mb.addBox(V3(hw - 0.03f, 0.36f + 1.85f, z), V3(0.08f, 1.08f, 0.16f))
        }
        if (lod <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.concrete(V3(0.82f, 0.84f, 0.86f)))
            mb.addBeveledBox(V3(0f, 0.36f + h + 0.14f, 1.5f), V3(1.50f, 0.28f, 1.80f), 0.04f)
            mb.addBeveledBox(V3(0f, 0.36f + h + 0.14f, -2.0f), V3(1.50f, 0.28f, 1.80f), 0.04f)
            addSteeringWheel(mb, V3(-hw * 0.55f, 1.15f, hl - 0.85f), 0.22f, lod)
            for (r in 0 until 4) {
                val sz = hl - 2.0f - r * 1.9f
                addSeat(mb, V3(-hw * 0.52f, 0.85f, sz), 0.78f, lod)
                addSeat(mb, V3(hw * 0.52f, 0.85f, sz), 0.78f, lod)
            }
        }
        mb.setMaterial(Materials.headlight())
        mb.addBox(V3(-hw + 0.28f, 0.72f, hl - 0.01f), V3(0.34f, 0.18f, 0.05f))
        mb.addBox(V3(hw - 0.28f, 0.72f, hl - 0.01f), V3(0.34f, 0.18f, 0.05f))
        mb.setMaterial(Materials.brakeLight())
        mb.addBox(V3(-hw + 0.24f, 0.85f, -hl + 0.01f), V3(0.24f, 0.32f, 0.05f))
        mb.addBox(V3(hw - 0.24f, 0.85f, -hl + 0.01f), V3(0.24f, 0.32f, 0.05f))
    }

    private fun buildTruckBody(out: MeshData, lod: Int) {
        val mb = MeshBuilder(out)
        val len = 7.8f; val wid = 2.42f; val hw = wid * 0.5f; val hl = len * 0.5f
        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(V3(0.84f, 0.84f, 0.82f)))
            mb.addBox(V3(0f, 1.55f, -0.9f), V3(wid, 2.40f, 5.2f))
            mb.setMaterial(Materials.carPaint(V3(0.72f, 0.22f, 0.16f)))
            mb.addBox(V3(0f, 1.35f, 2.5f), V3(wid * 0.94f, 2.00f, 2.1f))
            return
        }
        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(0f, 0.58f, 0f), V3(wid * 0.65f, 0.24f, len * 0.94f))
        mb.setMaterial(Materials.carPaint(V3(0.74f, 0.22f, 0.16f)))
        mb.addBeveledBox(V3(0f, 1.48f, hl - 1.15f), V3(wid * 0.94f, 1.78f, 2.15f), 0.07f)
        mb.setMaterial(Materials.glass())
        mb.addBox(V3(0f, 1.88f, hl - 0.58f), V3(wid * 0.86f, 0.76f, 1.12f))
        mb.setMaterial(Materials.chrome())
        mb.addBox(V3(0f, 1.06f, hl - 0.04f), V3(wid * 0.64f, 0.54f, 0.08f))
        if (lod <= MeshLODLevel.LOD1) {
            addSteeringWheel(mb, V3(-hw * 0.45f, 1.46f, hl - 0.95f), 0.24f, lod)
            addSeat(mb, V3(-hw * 0.45f, 1.18f, hl - 1.25f), 0.54f, lod)
            addSeat(mb, V3(hw * 0.45f, 1.18f, hl - 1.25f), 0.54f, lod)
        }
        mb.setMaterial(Materials.concrete(V3(0.86f, 0.86f, 0.84f)))
        mb.addBeveledBox(V3(0f, 1.96f, -1.15f), V3(wid, 2.48f, 5.10f), 0.05f)
        mb.setMaterial(Materials.headlight())
        mb.addBox(V3(-hw + 0.26f, 0.78f, hl - 0.02f), V3(0.30f, 0.16f, 0.05f))
        mb.addBox(V3(hw - 0.26f, 0.78f, hl - 0.02f), V3(0.30f, 0.16f, 0.05f))
        mb.setMaterial(Materials.brakeLight())
        mb.addBox(V3(-hw + 0.26f, 0.72f, -hl + 0.02f), V3(0.28f, 0.14f, 0.05f))
        mb.addBox(V3(hw - 0.26f, 0.72f, -hl + 0.02f), V3(0.28f, 0.14f, 0.05f))
    }

    private fun buildTaxiOrPoliceAddon(out: MeshData, lod: Int, isPolice: Boolean) {
        if (lod == MeshLODLevel.LOD3) return
        val mb = MeshBuilder(out)
        if (isPolice) {
            mb.setMaterial(Materials.carPaint(V3(0.90f, 0.92f, 0.96f)))
            mb.addBeveledBox(V3(0f, 1.49f, -0.05f), V3(0.40f, 0.08f, 0.22f), 0.02f)
            mb.setMaterial(Materials.brakeLight())
            mb.addBox(V3(-0.36f, 1.50f, -0.05f), V3(0.32f, 0.09f, 0.20f))
            mb.setMaterial(Materials.neonSign(V3(0.14f, 0.42f, 1.0f)))
            mb.addBox(V3(0.36f, 1.50f, -0.05f), V3(0.32f, 0.09f, 0.20f))
        } else {
            mb.setMaterial(Materials.neonSign(V3(1.0f, 0.84f, 0.16f)))
            mb.addBeveledBox(V3(0f, 1.49f, 0.10f), V3(0.42f, 0.11f, 0.18f), 0.02f)
        }
    }

    private fun buildSuvRoofRack(out: MeshData, lod: Int) {
        if (lod >= MeshLODLevel.LOD2) return
        val mb = MeshBuilder(out)
        mb.setMaterial(Materials.darkTrim())
        mb.addBox(V3(-0.58f, 1.72f, -0.25f), V3(0.06f, 0.06f, 1.75f))
        mb.addBox(V3(0.58f, 1.72f, -0.25f), V3(0.06f, 0.06f, 1.75f))
        mb.addBox(V3(0f, 1.73f, 0.45f), V3(1.16f, 0.04f, 0.06f))
        mb.addBox(V3(0f, 1.73f, -0.85f), V3(1.16f, 0.04f, 0.06f))
    }

    private fun buildMotoArchBody(out: MeshData, lod: Int, motoKind: Int) {
        val mb = MeshBuilder(out)
        val paint = when (motoKind) {
            0 -> V3(0.86f, 0.86f, 0.88f)
            1 -> V3(0.14f, 0.24f, 0.48f)
            2 -> V3(0.76f, 0.12f, 0.14f)
            else -> V3(0.24f, 0.34f, 0.26f)
        }
        if (lod == MeshLODLevel.LOD3) {
            mb.setMaterial(Materials.carPaint(paint))
            mb.addBox(V3(0f, 0.68f, 0f), V3(0.46f, 0.85f, 1.85f))
            return
        }
        mb.setMaterial(Materials.steel())
        mb.addBox(V3(0f, 0.46f, 0f), V3(0.24f, 0.30f, 0.88f))
        when (motoKind) {
            0 -> {
                mb.setMaterial(Materials.darkTrim())
                mb.addBox(V3(0f, 0.30f, 0.10f), V3(0.36f, 0.07f, 0.56f))
                mb.setMaterial(Materials.carPaint(paint))
                mb.addBeveledBox(V3(0f, 0.72f, 0.54f), V3(0.40f, 0.58f, 0.28f), 0.05f)
                mb.addBeveledBox(V3(0f, 0.56f, -0.36f), V3(0.42f, 0.34f, 0.68f), 0.05f)
                mb.setMaterial(Materials.interiorSeat())
                mb.addBeveledBox(V3(0f, 0.76f, -0.28f), V3(0.30f, 0.12f, 0.66f), 0.04f)
            }
            1 -> {
                mb.setMaterial(Materials.carPaint(paint))
                mb.addBeveledBox(V3(0f, 0.66f, 0.36f), V3(0.36f, 0.48f, 0.24f), 0.04f)
                mb.addBeveledBox(V3(0f, 0.60f, -0.26f), V3(0.28f, 0.25f, 0.74f), 0.04f)
                mb.setMaterial(Materials.interiorSeat())
                mb.addBeveledBox(V3(0f, 0.76f, -0.24f), V3(0.27f, 0.11f, 0.66f), 0.03f)
                if (lod <= MeshLODLevel.LOD1) {
                    mb.setMaterial(Materials.chrome())
                    mb.addBox(V3(0f, 0.75f, -0.70f), V3(0.24f, 0.04f, 0.22f))
                    mb.setMaterial(Materials.darkTrim())
                    mb.addBox(V3(0f, 0.94f, 0.66f), V3(0.24f, 0.16f, 0.18f))
                    mb.setMaterial(Materials.neonSign(V3(1.0f, 0.66f, 0.12f)))
                    mb.addBox(V3(-0.15f, 0.90f, 0.60f), V3(0.055f, 0.055f, 0.06f))
                    mb.addBox(V3(0.15f, 0.90f, 0.60f), V3(0.055f, 0.055f, 0.06f))
                }
            }
            2 -> {
                mb.setMaterial(Materials.carPaint(paint))
                mb.addBeveledBox(V3(0f, 0.80f, 0.22f), V3(0.34f, 0.24f, 0.52f), 0.05f)
                mb.addBeveledBox(V3(0f, 0.76f, 0.62f), V3(0.42f, 0.42f, 0.34f), 0.05f)
                mb.addBeveledBox(V3(0f, 0.82f, -0.58f), V3(0.26f, 0.16f, 0.48f), 0.04f)
                mb.setMaterial(Materials.glass())
                mb.addBox(V3(0f, 1.02f, 0.66f), V3(0.32f, 0.18f, 0.14f))
                mb.setMaterial(Materials.interiorSeat())
                mb.addBeveledBox(V3(0f, 0.76f, -0.24f), V3(0.28f, 0.10f, 0.54f), 0.03f)
            }
            else -> {
                mb.setMaterial(Materials.carPaint(paint))
                mb.addBeveledBox(V3(0f, 0.84f, 0.24f), V3(0.38f, 0.28f, 0.54f), 0.05f)
                mb.addBeveledBox(V3(0f, 0.84f, 0.60f), V3(0.44f, 0.40f, 0.30f), 0.05f)
                mb.setMaterial(Materials.glass())
                mb.addBox(V3(0f, 1.16f, 0.64f), V3(0.36f, 0.28f, 0.06f))
                mb.setMaterial(Materials.interiorSeat())
                mb.addBeveledBox(V3(0f, 0.80f, -0.26f), V3(0.32f, 0.12f, 0.66f), 0.04f)
                mb.setMaterial(Materials.darkTrim())
                mb.addBeveledBox(V3(-0.30f, 0.64f, -0.48f), V3(0.18f, 0.28f, 0.42f), 0.03f)
                mb.addBeveledBox(V3(0.30f, 0.64f, -0.48f), V3(0.18f, 0.28f, 0.42f), 0.03f)
            }
        }
        mb.setMaterial(Materials.chrome())
        val forkRot = M4.translate(V3(0f, 0.72f, 0.62f)) * M4.rotX(0.35f)
        mb.addCylinder(V3(-0.08f, -0.35f, 0f), 0.025f, 0.025f, 0.72f, 6, true, true, forkRot)
        mb.addCylinder(V3(0.08f, -0.35f, 0f), 0.025f, 0.025f, 0.72f, 6, true, true, forkRot)
        mb.setMaterial(Materials.carPaint(paint))
        mb.addBeveledBox(V3(0f, 0.44f, 0.68f), V3(0.15f, 0.06f, 0.34f), 0.02f)
        mb.setMaterial(Materials.chrome())
        mb.addBox(V3(0f, 1.04f, 0.50f), V3(if (motoKind == 3) 0.74f else 0.64f, 0.04f, 0.04f))
        if (lod <= MeshLODLevel.LOD1) {
            mb.addBox(V3(0.20f, 0.34f, -0.45f), V3(0.07f, 0.08f, 0.85f))
            if (motoKind == 2) mb.addBox(V3(-0.20f, 0.34f, -0.45f), V3(0.07f, 0.08f, 0.85f))
            mb.setMaterial(Materials.darkTrim())
            val mx = if (motoKind == 3) 0.30f else 0.25f
            mb.addBox(V3(-mx, 1.15f, 0.52f), V3(0.10f, 0.065f, 0.025f))
            mb.addBox(V3(mx, 1.15f, 0.52f), V3(0.10f, 0.065f, 0.025f))
        }
        mb.setMaterial(Materials.headlight())
        mb.addBox(V3(0f, 0.90f, 0.78f), V3(0.18f, 0.12f, 0.05f))
        mb.setMaterial(Materials.brakeLight())
        mb.addBox(V3(0f, 0.76f, -0.82f), V3(0.14f, 0.08f, 0.04f))
    }

    private fun buildWheelLODs(wheelGroup: LODGroup, radius: Float, width: Float) {
        wheelGroup.name = "wheel"
        val segs = intArrayOf(24, 16, 10, 6)
        val spokes = intArrayOf(5, 5, 3, 0)
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(wheelGroup.lods[l])
            mb.addWheel(V3(), radius, width, segs[l], 0.58f, spokes[l])
            wheelGroup.lods[l].computeBounds()
        }
    }

    private fun set4Wheels(a: VehicleAsset, r: Float, w: Float, wx: Float, fz: Float, rz: Float) {
        buildWheelLODs(a.wheel, r, w)
        a.wheels = listOf(
            WheelMount(V3(-wx, r, fz), r, w, true),
            WheelMount(V3(wx, r, fz), r, w, true),
            WheelMount(V3(-wx, r, rz), r, w, false),
            WheelMount(V3(wx, r, rz), r, w, false)
        )
    }

    fun buildAll() {
        assets.clear()
        repeat(VehicleBodyArch.COUNT) { assets.add(VehicleAsset()) }

        assets[VehicleBodyArch.SUV].apply {
            body.name = "SUV"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.84f, 0.85f, 0.88f), 4.85f, 1.90f, 0.68f, 0.74f, 1.25f, 0.48f, true, false)
                buildSuvRoofRack(body.lods[l], l)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.39f, 0.26f, 0.86f, 1.48f, -1.46f)
            collision = CollisionBox(V3(0f, 0.86f, 0f), V3(0.95f, 0.86f, 2.45f))
        }

        assets[VehicleBodyArch.SPORTS_COUPE].apply {
            body.name = "SportsCoupe"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildSportsCoupeBody(body.lods[l], l, V3(0.76f, 0.12f, 0.14f))
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.35f, 0.25f, 0.86f, 1.40f, -1.36f)
            collision = CollisionBox(V3(0f, 0.65f, 0f), V3(0.96f, 0.65f, 2.33f))
        }

        assets[VehicleBodyArch.SEDAN].apply {
            body.name = "Sedan"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.72f, 0.74f, 0.78f), 4.58f, 1.82f, 0.56f, 0.62f, 1.24f, 0.92f, false, false)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.34f, 0.23f, 0.82f, 1.42f, -1.40f)
            collision = CollisionBox(V3(0f, 0.70f, 0f), V3(0.91f, 0.70f, 2.29f))
        }

        assets[VehicleBodyArch.HATCHBACK].apply {
            body.name = "Hatchback"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.22f, 0.52f, 0.76f), 4.10f, 1.78f, 0.56f, 0.66f, 1.05f, 0.38f, false, false)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.33f, 0.22f, 0.80f, 1.32f, -1.28f)
            collision = CollisionBox(V3(0f, 0.72f, 0f), V3(0.89f, 0.72f, 2.05f))
        }

        assets[VehicleBodyArch.PICKUP].apply {
            body.name = "Pickup"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.22f, 0.34f, 0.28f), 5.30f, 1.92f, 0.74f, 0.74f, 1.32f, 1.85f, false, true)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.42f, 0.28f, 0.88f, 1.68f, -1.58f)
            collision = CollisionBox(V3(0f, 0.93f, 0f), V3(0.96f, 0.93f, 2.68f))
        }

        assets[VehicleBodyArch.TAXI].apply {
            body.name = "Taxi"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.90f, 0.70f, 0.12f), 4.58f, 1.82f, 0.56f, 0.62f, 1.24f, 0.92f, false, false)
                buildTaxiOrPoliceAddon(body.lods[l], l, false)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.34f, 0.23f, 0.82f, 1.42f, -1.40f)
            collision = CollisionBox(V3(0f, 0.74f, 0f), V3(0.91f, 0.74f, 2.29f))
        }

        assets[VehicleBodyArch.POLICE].apply {
            body.name = "Police"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildFourWheelCarBody(body.lods[l], l, V3(0.14f, 0.20f, 0.34f), 4.66f, 1.84f, 0.56f, 0.62f, 1.26f, 0.92f, false, false)
                buildTaxiOrPoliceAddon(body.lods[l], l, true)
                body.lods[l].computeBounds()
            }
            set4Wheels(this, 0.35f, 0.24f, 0.83f, 1.42f, -1.40f)
            collision = CollisionBox(V3(0f, 0.76f, 0f), V3(0.92f, 0.76f, 2.33f))
        }

        assets[VehicleBodyArch.BUS].apply {
            body.name = "Bus"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildBusBody(body.lods[l], l)
                body.lods[l].computeBounds()
            }
            buildWheelLODs(wheel, 0.50f, 0.30f)
            wheels = listOf(
                WheelMount(V3(-1.10f, 0.50f, 3.30f), 0.50f, 0.30f, true),
                WheelMount(V3(1.10f, 0.50f, 3.30f), 0.50f, 0.30f, true),
                WheelMount(V3(-1.10f, 0.50f, -2.50f), 0.50f, 0.30f, false),
                WheelMount(V3(1.10f, 0.50f, -2.50f), 0.50f, 0.30f, false),
                WheelMount(V3(-1.10f, 0.50f, -3.65f), 0.50f, 0.30f, false),
                WheelMount(V3(1.10f, 0.50f, -3.65f), 0.50f, 0.30f, false)
            )
            collision = CollisionBox(V3(0f, 1.60f, 0f), V3(1.24f, 1.60f, 5.30f))
        }

        assets[VehicleBodyArch.TRUCK].apply {
            body.name = "Truck"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildTruckBody(body.lods[l], l)
                body.lods[l].computeBounds()
            }
            buildWheelLODs(wheel, 0.50f, 0.30f)
            wheels = listOf(
                WheelMount(V3(-1.06f, 0.50f, 2.65f), 0.50f, 0.30f, true),
                WheelMount(V3(1.06f, 0.50f, 2.65f), 0.50f, 0.30f, true),
                WheelMount(V3(-1.06f, 0.50f, -1.65f), 0.50f, 0.30f, false),
                WheelMount(V3(1.06f, 0.50f, -1.65f), 0.50f, 0.30f, false),
                WheelMount(V3(-1.06f, 0.50f, -2.85f), 0.50f, 0.30f, false),
                WheelMount(V3(1.06f, 0.50f, -2.85f), 0.50f, 0.30f, false)
            )
            collision = CollisionBox(V3(0f, 1.65f, 0f), V3(1.21f, 1.65f, 3.90f))
        }

        assets[VehicleBodyArch.TUKTUK].apply {
            body.name = "TukTuk"
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                buildTukTukBody(body.lods[l], l)
                body.lods[l].computeBounds()
            }
            buildWheelLODs(wheel, 0.25f, 0.14f)
            wheels = listOf(
                WheelMount(V3(0f, 0.25f, 1.06f), 0.25f, 0.14f, true),
                WheelMount(V3(-0.64f, 0.25f, -0.92f), 0.25f, 0.14f, false),
                WheelMount(V3(0.64f, 0.25f, -0.92f), 0.25f, 0.14f, false)
            )
            collision = CollisionBox(V3(0f, 0.92f, 0f), V3(0.72f, 0.92f, 1.55f))
        }

        val motoNames = arrayOf("Scooter", "Underbone", "Sportbike", "TouringMoto")
        for (m in 0 until 4) {
            assets[VehicleBodyArch.SCOOTER + m].apply {
                body.name = motoNames[m]
                for (l in 0 until MeshLODLevel.LOD_COUNT) {
                    buildMotoArchBody(body.lods[l], l, m)
                    body.lods[l].computeBounds()
                }
                val wr = if (m == 0) 0.24f else 0.30f
                buildWheelLODs(wheel, wr, 0.11f)
                wheels = listOf(
                    WheelMount(V3(0f, wr, 0.66f), wr, 0.11f, true),
                    WheelMount(V3(0f, wr, -0.64f), wr, 0.11f, false)
                )
                collision = CollisionBox(V3(0f, 0.72f, 0f), V3(0.39f, 0.72f, 1.00f))
            }
        }
    }
}
