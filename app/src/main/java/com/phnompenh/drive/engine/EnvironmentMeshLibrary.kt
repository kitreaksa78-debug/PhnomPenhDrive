package com.phnompenh.drive.engine

import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.sqrt

object PropKind {
    const val TREE = 0
    const val STREET_LAMP = 1
    const val TRAFFIC_LIGHT = 2
    const val ROAD_SIGN = 3
    const val UTILITY_POLE = 4
    const val BARRIER = 5
    const val DRAIN_COVER = 6
    const val BENCH = 7
    const val SHOP_SIGN = 8
    const val PALM_TREE = 9
    const val COUNT = 10
}

class PropInstance(
    val kind: Int,
    val pos: V3,
    val yaw: Float,
    val scale: Float
)

class EnvironmentMeshLibrary {
    private val props = Array(PropKind.COUNT) { LODGroup() }
    val airplane = LODGroup("Airplane")

    fun getProp(kind: Int): LODGroup = props[kind]

    private fun buildTreeLODs(grp: LODGroup) {
        grp.name = "StreetTree3D"
        grp.lodDistances[0] = 40f; grp.lodDistances[1] = 100f; grp.lodDistances[2] = 220f
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            val tSeg = when (l) { 0 -> 8; 1 -> 6; else -> 4 }
            val cSl = when (l) { 0 -> 10; 1 -> 7; else -> 5 }
            val cSt = when (l) { 0 -> 7; 1 -> 5; else -> 4 }

            mb.setMaterial(Materials.bark())
            mb.addCylinder(V3(), 0.24f, 0.13f, 2.8f, tSeg)
            if (l <= MeshLODLevel.LOD1) {
                for (b in 0 until 4) {
                    val a = b * 1.5707963f + 0.4f
                    val bRot = M4.translate(0f, 2.3f, 0f) * (M4.rotY(a) * M4.rotZ(0.62f))
                    mb.addCylinder(V3(), 0.09f, 0.04f, 1.35f, 5, true, true, bRot)
                }
            }
            mb.setMaterial(Materials.foliage(V3(0.16f, 0.42f, 0.14f)))
            mb.addEllipsoid(V3(0f, 3.9f, 0f), V3(1.65f, 1.25f, 1.65f), cSl, cSt)
            if (l <= MeshLODLevel.LOD2) {
                mb.setMaterial(Materials.foliage(V3(0.20f, 0.48f, 0.16f)))
                mb.addEllipsoid(V3(-0.85f, 3.3f, 0.55f), V3(1.05f, 0.85f, 1.05f), cSl, cSt)
                mb.addEllipsoid(V3(0.85f, 3.4f, -0.50f), V3(1.10f, 0.88f, 1.10f), cSl, cSt)
            }
            if (l == MeshLODLevel.LOD0) {
                mb.setMaterial(Materials.foliage(V3(0.24f, 0.52f, 0.18f)))
                mb.addEllipsoid(V3(0.15f, 4.7f, 0.20f), V3(1f, 0.78f, 1f), cSl, cSt)
            }
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 2.2f, 0f), V3(0.35f, 2.2f, 0.35f))
    }

    private fun buildPalmTreeLODs(grp: LODGroup) {
        grp.name = "PalmTree3D"
        grp.lodDistances[0] = 55f; grp.lodDistances[1] = 125f; grp.lodDistances[2] = 260f
        val palmBark = PbrMat(V3(0.42f, 0.34f, 0.25f), 0.88f, 0f, 0.88f, 0f)
        val frondDark = Materials.foliage(V3(0.14f, 0.38f, 0.13f))
        val frondBright = Materials.foliage(V3(0.22f, 0.48f, 0.16f))
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            val seg = if (l <= 1) 7 else 5
            mb.setMaterial(palmBark)
            val trunkSegs = if (l <= 1) 4 else 2
            var bx = 0f; var by = 0f
            for (s in 0 until trunkSegs) {
                val t0 = s.toFloat() / trunkSegs
                val t1 = (s + 1).toFloat() / trunkSegs
                val h = 6.2f / trunkSegs
                val lean = (t0 + 0.3f) * 0.10f
                val xf = M4.translate(bx, by, 0f) * M4.rotZ(-lean)
                mb.addCylinder(V3(), lerpf(0.24f, 0.13f, t0), lerpf(0.24f, 0.13f, t1), h + 0.08f, seg, true, true, xf)
                bx += kotlin.math.sin(lean) * h
                by += kotlin.math.cos(lean) * h
            }
            val topPos = V3(bx, by, 0f)
            val frondCount = when (l) { 0 -> 9; 1 -> 7; 2 -> 5; else -> 4 }
            for (f in 0 until frondCount) {
                val yaw = (f.toFloat() / frondCount) * TWO_PI_F + (if (f % 2 == 0) 0f else 0.15f)
                val pitchOut = if (f % 3 == 0) 0.55f else if (f % 3 == 1) 0.82f else 1.08f
                val fLen = 2.35f + (f % 2) * 0.35f
                mb.setMaterial(if (f % 2 == 0) frondDark else frondBright)
                val baseXform = M4.translate(topPos) * (M4.rotY(yaw) * M4.rotX(pitchOut))
                mb.addBeveledBox(V3(0f, 0.04f, fLen * 0.36f), V3(0.44f, 0.05f, fLen * 0.72f), 0.015f, baseXform)
                if (l <= MeshLODLevel.LOD2) {
                    val tipXform = baseXform * (M4.translate(0f, 0.02f, fLen * 0.70f) * M4.rotX(0.38f))
                    mb.addBeveledBox(V3(0f, 0f, fLen * 0.24f), V3(0.28f, 0.04f, fLen * 0.48f), 0.012f, tipXform)
                }
            }
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 3f, 0f), V3(0.32f, 3f, 0.32f))
    }

    private fun buildStreetLampLODs(grp: LODGroup) {
        grp.name = "StreetLamp"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            val seg = if (l == 0) 8 else 5
            mb.setMaterial(Materials.steel())
            mb.addCylinder(V3(), 0.14f, 0.08f, 6.2f, seg)
            if (l <= MeshLODLevel.LOD2) {
                val arm = M4.translate(0f, 6.1f, 0f) * M4.rotZ(-1.25f)
                mb.addCylinder(V3(), 0.06f, 0.05f, 1.45f, seg, true, true, arm)
                // Vertical Cambodian flag banner mounted mid-pole (characteristic of Phnom Penh boulevards)
                mb.setMaterial(Materials.steel())
                mb.addBox(V3(0.26f, 4.10f, 0f), V3(0.52f, 0.04f, 0.04f))
                mb.addBox(V3(0.26f, 2.70f, 0f), V3(0.52f, 0.04f, 0.04f))
                mb.setMaterial(Materials.fabric(V3(0.04f, 0.20f, 0.62f)))
                mb.addBox(V3(0.28f, 3.90f, 0f), V3(0.46f, 0.36f, 0.03f))
                mb.addBox(V3(0.28f, 2.90f, 0f), V3(0.46f, 0.36f, 0.03f))
                mb.setMaterial(Materials.fabric(V3(0.84f, 0.12f, 0.15f)))
                mb.addBox(V3(0.28f, 3.40f, 0f), V3(0.46f, 0.64f, 0.03f))
                if (l <= MeshLODLevel.LOD1) {
                    mb.setMaterial(Materials.concrete(V3(0.95f, 0.96f, 0.98f)))
                    mb.addBox(V3(0.28f, 3.40f, 0f), V3(0.22f, 0.32f, 0.045f))
                }
            }
            mb.setMaterial(Materials.headlight())
            mb.addBox(V3(1.35f, 6.45f, 0f), V3(0.46f, 0.12f, 0.24f))
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 3f, 0f), V3(0.2f, 3f, 0.2f))
    }

    private fun buildTrafficLightLODs(grp: LODGroup) {
        grp.name = "TrafficLight"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            val seg = if (l == 0) 8 else 5
            mb.setMaterial(Materials.darkTrim())
            mb.addCylinder(V3(), 0.15f, 0.11f, 5.4f, seg)
            mb.addBox(V3(1.8f, 5.2f, 0f), V3(3.6f, 0.16f, 0.16f))
            mb.addBox(V3(2.8f, 4.75f, 0f), V3(0.32f, 0.92f, 0.28f))
            if (l <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.brakeLight())
                mb.addBox(V3(2.8f, 5.02f, 0.15f), V3(0.18f, 0.18f, 0.03f))
                mb.setMaterial(Materials.neonSign(V3(1f, 0.72f, 0.10f)))
                mb.addBox(V3(2.8f, 4.75f, 0.15f), V3(0.18f, 0.18f, 0.03f))
                mb.setMaterial(Materials.neonSign(V3(0.14f, 0.92f, 0.32f)))
                mb.addBox(V3(2.8f, 4.48f, 0.15f), V3(0.18f, 0.18f, 0.03f))
            }
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 2.7f, 0f), V3(0.2f, 2.7f, 0.2f))
    }

    private fun buildRoadSignLODs(grp: LODGroup) {
        grp.name = "RoadSign"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.steel())
            mb.addCylinder(V3(), 0.045f, 0.045f, 2.6f, 6)
            mb.setMaterial(Materials.carPaint(V3(0.86f, 0.14f, 0.12f)))
            mb.addBox(V3(0f, 2.45f, 0.04f), V3(0.68f, 0.68f, 0.04f))
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 1.3f, 0f), V3(0.15f, 1.3f, 0.15f))
    }

    private fun buildUtilityPoleLODs(grp: LODGroup) {
        grp.name = "UtilityPole"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.concrete(V3(0.64f, 0.63f, 0.60f)))
            mb.addCylinder(V3(), 0.18f, 0.12f, 8.2f, if (l <= 1) 8 else 5)
            mb.setMaterial(Materials.steel())
            mb.addBox(V3(0f, 7.6f, 0f), V3(1.8f, 0.10f, 0.10f))
            mb.addBox(V3(0f, 6.8f, 0f), V3(1.4f, 0.09f, 0.09f))
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 4f, 0f), V3(0.22f, 4f, 0.22f))
    }

    private fun buildBarrierLODs(grp: LODGroup) {
        grp.name = "RoadBarrier"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.concrete(V3(0.78f, 0.76f, 0.72f)))
            mb.addBox(V3(0f, 0.18f, 0f), V3(0.56f, 0.36f, 2.4f))
            mb.addBox(V3(0f, 0.56f, 0f), V3(0.30f, 0.44f, 2.4f))
            if (l <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.neonSign(V3(0.95f, 0.68f, 0.10f)))
                mb.addBox(V3(0f, 0.79f, 0f), V3(0.32f, 0.08f, 0.80f))
            }
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 0.45f, 0f), V3(0.30f, 0.45f, 1.2f))
    }

    private fun buildDrainCoverLODs(grp: LODGroup) {
        grp.name = "DrainCover"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.darkTrim())
            mb.addBox(V3(0f, 0.02f, 0f), V3(0.65f, 0.04f, 0.85f))
            if (l == MeshLODLevel.LOD0) {
                mb.setMaterial(Materials.steel())
                for (i in -2..2) mb.addBox(V3(0f, 0.045f, i * 0.15f), V3(0.56f, 0.02f, 0.05f))
            }
            grp.lods[l].computeBounds()
        }
    }

    private fun buildBenchLODs(grp: LODGroup) {
        grp.name = "StreetBench"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.steel())
            mb.addBox(V3(-0.75f, 0.22f, 0f), V3(0.08f, 0.44f, 0.48f))
            mb.addBox(V3(0.75f, 0.22f, 0f), V3(0.08f, 0.44f, 0.48f))
            mb.setMaterial(Materials.wood(V3(0.46f, 0.28f, 0.14f)))
            mb.addBox(V3(0f, 0.46f, 0.04f), V3(1.70f, 0.06f, 0.46f))
            mb.addBox(V3(0f, 0.78f, -0.18f), V3(1.70f, 0.40f, 0.06f))
            grp.lods[l].computeBounds()
        }
        grp.collision = CollisionBox(V3(0f, 0.45f, 0f), V3(0.85f, 0.45f, 0.30f))
    }

    private fun buildShopSignLODs(grp: LODGroup) {
        grp.name = "ShopSign"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            mb.setMaterial(Materials.steel())
            mb.addBox(V3(0f, 3.2f, -0.35f), V3(0.08f, 0.08f, 0.70f))
            mb.setMaterial(Materials.neonSign(V3(0.98f, 0.36f, 0.18f)))
            mb.addBeveledBox(V3(0f, 3.2f, 0.40f), V3(0.18f, 0.85f, 1.35f), 0.03f)
            grp.lods[l].computeBounds()
        }
    }

    private fun buildAirplaneLODs(grp: LODGroup) {
        grp.name = "Airplane"
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            val mb = MeshBuilder(grp.lods[l])
            val seg = when (l) { 0 -> 16; 1 -> 12; else -> 8 }
            mb.setMaterial(Materials.carPaint(V3(0.94f, 0.95f, 0.97f)))
            val rotFus = M4.translate(0f, 0f, -6.5f) * M4.rotX(1.5707963f)
            mb.addCylinder(V3(), 1.45f, 1.45f, 13.5f, seg, true, true, rotFus)
            val rotNose = M4.translate(0f, 0f, 7f) * M4.rotX(1.5707963f)
            mb.addCylinder(V3(), 1.45f, 0.28f, 3.6f, seg, true, true, rotNose)
            val rotTail = M4.translate(0f, 0.20f, -10.8f) * M4.rotX(1.5707963f)
            mb.addCylinder(V3(), 0.35f, 1.45f, 4.4f, seg, true, true, rotTail)

            if (l <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.carPaint(V3(0.08f, 0.24f, 0.56f)))
                mb.addBox(V3(0f, -1.05f, 0.2f), V3(2.20f, 0.85f, 13f))
                mb.setMaterial(Materials.carPaint(V3(0.80f, 0.14f, 0.16f)))
                mb.addBox(V3(0f, 0.05f, 0.2f), V3(2.94f, 0.22f, 13.2f))
            }
            mb.setMaterial(Materials.glass())
            mb.addBeveledBox(V3(0f, 0.72f, 8.1f), V3(1.55f, 0.58f, 1.45f), 0.08f)
            if (l <= MeshLODLevel.LOD2) {
                mb.setMaterial(Materials.neonSign(V3(0.92f, 0.96f, 1.0f)))
                mb.addBox(V3(0f, 0.38f, 0.1f), V3(2.96f, 0.20f, 11.4f))
            }

            mb.setMaterial(Materials.carPaint(V3(0.86f, 0.88f, 0.91f)))
            for (sx in floatArrayOf(-1f, 1f)) {
                val wingX = M4.translate(sx * 7.2f, -0.35f, -0.6f) * (M4.rotY(sx * -0.34f) * M4.rotZ(sx * 0.07f))
                mb.addBeveledBox(V3(), V3(13.8f, 0.28f, 3.2f), 0.04f, wingX)
                if (l <= MeshLODLevel.LOD1) {
                    val wletX = M4.translate(sx * 13.8f, 0.65f, -2.9f) * M4.rotZ(sx * -0.25f)
                    mb.setMaterial(Materials.carPaint(V3(0.08f, 0.24f, 0.56f)))
                    mb.addBeveledBox(V3(), V3(0.22f, 1.45f, 1.35f), 0.03f, wletX)
                    mb.setMaterial(Materials.alloyRim())
                    val engX = M4.translate(sx * 4.6f, -1.25f, 0.45f) * M4.rotX(1.5707963f)
                    mb.addCylinder(V3(), 0.68f, 0.62f, 2.5f, seg, true, true, engX)
                    mb.setMaterial(Materials.darkTrim())
                    mb.addCylinder(V3(0f, 0f, 0.12f), 0.54f, 0.54f, 2.55f, seg, true, true, engX)
                    mb.setMaterial(Materials.neonSign(V3(0.96f, 0.66f, 0.26f)))
                    mb.addCylinder(V3(0f, 0f, -0.18f), 0.36f, 0.28f, 0.30f, seg, true, true, engX)
                    mb.setMaterial(if (sx < 0f) Materials.brakeLight() else Materials.neonSign(V3(0.14f, 0.96f, 0.28f)))
                    mb.addBox(V3(sx * 13.7f, 0.15f, -2.8f), V3(0.35f, 0.28f, 0.35f))
                    mb.setMaterial(Materials.carPaint(V3(0.86f, 0.88f, 0.91f)))
                }
            }
            for (sx in floatArrayOf(-1f, 1f)) {
                val htailX = M4.translate(sx * 2.6f, 0.35f, -9.8f) * M4.rotY(sx * -0.35f)
                mb.addBeveledBox(V3(), V3(4.6f, 0.20f, 1.75f), 0.03f, htailX)
            }
            mb.setMaterial(Materials.carPaint(V3(0.08f, 0.24f, 0.56f)))
            val vtailX = M4.translate(0f, 2.65f, -9.5f) * M4.rotX(-0.32f)
            mb.addBeveledBox(V3(), V3(0.28f, 3.9f, 2.5f), 0.04f, vtailX)
            mb.setMaterial(Materials.gold())
            mb.addBox(V3(0f, 2.65f, -9.5f), V3(0.32f, 0.85f, 1.15f), vtailX)
            grp.lods[l].computeBounds()
        }
    }

    fun buildAll() {
        buildTreeLODs(props[PropKind.TREE])
        buildStreetLampLODs(props[PropKind.STREET_LAMP])
        buildTrafficLightLODs(props[PropKind.TRAFFIC_LIGHT])
        buildRoadSignLODs(props[PropKind.ROAD_SIGN])
        buildUtilityPoleLODs(props[PropKind.UTILITY_POLE])
        buildBarrierLODs(props[PropKind.BARRIER])
        buildDrainCoverLODs(props[PropKind.DRAIN_COVER])
        buildBenchLODs(props[PropKind.BENCH])
        buildShopSignLODs(props[PropKind.SHOP_SIGN])
        buildPalmTreeLODs(props[PropKind.PALM_TREE])
        buildAirplaneLODs(airplane)
    }

    private fun insideAnyBuilding(map: MapData, x: Float, z: Float, radius: Float, tmp: FloatArray): Boolean {
        var hit = false
        map.grid.query(x, z, radius) { bi ->
            if (!hit && pushCircleOutOfPolygon(map, map.buildings[bi], x, z, radius, tmp)) {
                hit = true
            }
        }
        return hit
    }

    fun populateFromMap(
        map: MapData,
        outProps: MutableList<PropInstance>,
        outPowerLines: MeshData,
        outBridges: MeshData
    ) {
        outProps.clear()
        outPowerLines.clear()
        outBridges.clear()
        val plBuilder = MeshBuilder(outPowerLines)
        val brBuilder = MeshBuilder(outBridges)
        val tmp = FloatArray(2)

        var rng = 0x51A7F00DL
        fun rnd(): Float {
            rng = (rng * 1664525L + 1013904223L) and 0xFFFFFFFFL
            return (rng and 0xFFFFL).toFloat() / 65535f
        }

        for (ri in map.roads.indices) {
            val r = map.roads[ri]
            if (r.ptCount < 2) continue
            val isMajor = r.cls <= RoadClass.SECONDARY
            val roadHalfW = map.roadWidth(r.cls) * 0.5f
            var prevPoleTop: V3? = null

            for (pi in 0 until r.ptCount - 1) {
                val i0 = r.firstPt + pi
                val i1 = i0 + 1
                val ax = map.roadPtsX[i0]; val az = map.roadPtsZ[i0]
                val bx = map.roadPtsX[i1]; val bz = map.roadPtsZ[i1]
                val dx = bx - ax; val dz = bz - az
                val segLen = sqrt(dx * dx + dz * dz)
                if (segLen < 4f) continue

                val yaw = atan2(dx, dz)
                val nx = -dz / segLen
                val nz = dx / segLen

                if (r.cls <= RoadClass.RESIDENTIAL) {
                    val step = if (isMajor) 28f else 42f
                    val n = (segLen / step).toInt()
                    for (k in 0 until n) {
                        val t = (k + 0.5f) / max(1, n)
                        val px = lerpf(ax, bx, t)
                        val pz = lerpf(az, bz, t)
                        val side = if (((k + ri) and 1) != 0) 1f else -1f
                        val curbOff = roadHalfW + 0.85f
                        val cx = px + nx * curbOff * side
                        val cz = pz + nz * curbOff * side

                        if (!insideAnyBuilding(map, cx, cz, 1.8f, tmp) && !map.isOnRoad(cx, cz, 0.55f)) {
                            if (isMajor && ((k + ri) % 2 == 0)) {
                                outProps.add(PropInstance(PropKind.STREET_LAMP, V3(cx, 0f, cz), yaw + (if (side > 0f) PI_F else 0f), 1f))
                            } else if (isMajor && ((k + ri) % 3 == 1)) {
                                outProps.add(PropInstance(PropKind.PALM_TREE, V3(cx, 0f, cz), rnd() * 6.28f, 0.90f + rnd() * 0.35f))
                            } else if (rnd() < 0.92f) {
                                val kind = if (rnd() < 0.25f) PropKind.PALM_TREE else PropKind.TREE
                                outProps.add(PropInstance(kind, V3(cx, 0f, cz), rnd() * 6.28f, 0.85f + rnd() * 0.45f))
                            }
                            if ((k + ri) % 4 == 0) {
                                val dp = V3(px + nx * (roadHalfW - 0.45f) * side, 0f, pz + nz * (roadHalfW - 0.45f) * side)
                                outProps.add(PropInstance(PropKind.DRAIN_COVER, dp, yaw, 1f))
                            }
                        }

                        if (r.cls >= RoadClass.SECONDARY && r.cls <= RoadClass.RESIDENTIAL && (k % 2 == 0)) {
                            val poleX = px + nx * (roadHalfW + 1.2f)
                            val poleZ = pz + nz * (roadHalfW + 1.2f)
                            if (!insideAnyBuilding(map, poleX, poleZ, 1.5f, tmp) && !map.isOnRoad(poleX, poleZ, 0.70f)) {
                                val polePos = V3(poleX, 0f, poleZ)
                                outProps.add(PropInstance(PropKind.UTILITY_POLE, polePos, yaw, 1f))
                                val poleTop = V3(poleX, 7.6f, poleZ)
                                val prev = prevPoleTop
                                if (prev != null) {
                                    val d = poleTop - prev
                                    val dist = sqrt(dot(d, d))
                                    if (dist > 4f && dist < 65f) {
                                        plBuilder.setMaterial(Materials.darkTrim())
                                        val mid = (prev + poleTop) * 0.5f - V3(0f, 0.45f, 0f)
                                        val cableYaw = atan2(d.x, d.z)
                                        val cRot = M4.translate(mid) * M4.rotY(cableYaw)
                                        plBuilder.addBox(V3(), V3(0.035f, 0.035f, dist), cRot)
                                    }
                                }
                                prevPoleTop = poleTop
                            }
                        }
                    }
                }

                if (isMajor && pi == 0) {
                    val tx = ax + nx * (roadHalfW + 0.9f)
                    val tz = az + nz * (roadHalfW + 0.9f)
                    if (!insideAnyBuilding(map, tx, tz, 1.8f, tmp) && !map.isOnRoad(tx, tz, 0.55f)) {
                        outProps.add(PropInstance(PropKind.TRAFFIC_LIGHT, V3(tx, 0f, tz), yaw, 1f))
                    }
                }
                if (r.cls == RoadClass.TRUNK && pi % 5 == 0) {
                    val bx0 = ax + nx * (roadHalfW + 0.65f)
                    val bz0 = az + nz * (roadHalfW + 0.65f)
                    if (!map.isOnRoad(bx0, bz0, 0.35f)) {
                        outProps.add(PropInstance(PropKind.BARRIER, V3(bx0, 0f, bz0), yaw, 1f))
                    }
                }
                if (r.cls <= RoadClass.TERTIARY && pi % 6 == 1) {
                    val sx0 = ax - nx * (roadHalfW + 0.8f)
                    val sz0 = az - nz * (roadHalfW + 0.8f)
                    if (!insideAnyBuilding(map, sx0, sz0, 1.5f, tmp) && !map.isOnRoad(sx0, sz0, 0.55f)) {
                        outProps.add(PropInstance(PropKind.ROAD_SIGN, V3(sx0, 0f, sz0), yaw, 1f))
                    }
                }
            }
        }

        for (bi in map.bridgeSegs.indices) {
            val seg = map.bridgeSegs[bi]
            val dx = seg.bx - seg.ax
            val dz = seg.bz - seg.az
            val segLen = hypot(dx, dz)
            if (segLen < 0.3f) continue
            val yaw = atan2(dx, dz)
            val midY = (seg.ya + seg.yb) * 0.5f
            val dy = seg.yb - seg.ya
            val len3d = hypot(segLen, dy)
            val pitch = -atan2(dy, segLen)
            val rot = M4.translate((seg.ax + seg.bx) * 0.5f, midY, (seg.az + seg.bz) * 0.5f) * (M4.rotY(yaw) * M4.rotX(pitch))
            if (seg.elevated) {
                brBuilder.setMaterial(Materials.concrete(V3(0.52f, 0.53f, 0.54f)))
                brBuilder.addBox(V3(0f, -0.275f, 0f), V3(seg.halfW * 2.10f, 0.55f, len3d + 0.4f), rot)
                if (seg.ya > 1.2f && (bi % 2 == 0)) {
                    brBuilder.setMaterial(Materials.concrete(V3(0.58f, 0.58f, 0.56f)))
                    brBuilder.addCylinder(V3(seg.ax, 0f, seg.az), 0.75f, 0.65f, seg.ya - 0.1f, 8)
                }
            }
            brBuilder.setMaterial(Materials.steel())
            brBuilder.addBox(V3(-seg.halfW, 0.42f, 0f), V3(0.18f, 0.80f, len3d), rot)
            brBuilder.addBox(V3(seg.halfW, 0.42f, 0f), V3(0.18f, 0.80f, len3d), rot)
        }

        // Landscaped royal palms, leafy trees, and park benches circling Independence Monument plaza (r = 30m..40m)
        for (i in 0 until 12) {
            val ang = i * (TWO_PI_F / 12f) + 0.22f
            val rr = 34.5f
            val pxp = kotlin.math.cos(ang) * rr
            val pzp = kotlin.math.sin(ang) * rr
            if (!map.isOnRoad(pxp, pzp, 2.2f)) {
                val pKind = if (i % 2 == 0) PropKind.PALM_TREE else PropKind.TREE
                outProps.add(PropInstance(pKind, V3(pxp, 0f, pzp), ang + 1.1f, if (pKind == PropKind.PALM_TREE) 1.05f else 0.95f))
            }
            if (i % 3 == 0) {
                val br = 28.5f
                val bxp = kotlin.math.cos(ang) * br
                val bzp = kotlin.math.sin(ang) * br
                if (!map.isOnRoad(bxp, bzp, 1.5f)) {
                    outProps.add(PropInstance(PropKind.BENCH, V3(bxp, 0f, bzp), ang + PI_F * 0.5f, 1f))
                }
            }
        }

        outPowerLines.computeBounds()
        outBridges.computeBounds()
    }
}
