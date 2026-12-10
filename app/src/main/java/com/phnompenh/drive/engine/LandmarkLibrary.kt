package com.phnompenh.drive.engine

import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.sin
import kotlin.math.sqrt

class LandmarkInstance(
    val lodGroup: LODGroup,
    val worldPos: V3,
    val yaw: Float,
    val lat: Double,
    val lon: Double
)

private data class LandmarkSpec(
    val lat: Double,
    val lon: Double,
    val yaw: Float,
    val builder: (LODGroup) -> Unit,
    val clearHalfX: Float,
    val clearHalfZ: Float,
    val clearCircular: Boolean
)

private val kLandmarkSpecs = listOf(
    // Core Heritage Axis (100% Google Maps verified coordinates)
    LandmarkSpec(11.55638, 104.92821, 0f, ::buildIndependenceMonument, 24f, 24f, true),
    LandmarkSpec(11.55635, 104.93010, 0f, ::buildSihanoukMemorial, 12f, 12f, true),
    LandmarkSpec(11.55575, 104.92732, 0.08f, ::buildWatTemple, 16f, 22f, false),      // Wat Langka
    LandmarkSpec(11.55935, 104.93244, 0.12f, ::buildWatTemple, 18f, 24f, false),      // Wat Botum
    LandmarkSpec(11.56332, 104.93118, 0.15f, ::buildRoyalPalace, 24f, 27f, false),    // Royal Palace
    LandmarkSpec(11.56546, 104.92929, 0.12f, ::buildNationalMuseum, 25f, 19f, false), // National Museum
    LandmarkSpec(11.56263, 104.93489, 0.14f, ::buildChaktomukHall, 20f, 18f, false),  // Chaktomuk Conference Hall
    LandmarkSpec(11.57610, 104.92310, 0f, ::buildWatPhnom, 34f, 34f, true),           // Wat Phnom
    LandmarkSpec(11.56960, 104.92120, 0f, ::buildCentralMarket, 38.5f, 38.5f, false), // Central Market
    LandmarkSpec(11.55860, 104.91220, 0f, ::buildOlympicStadium, 47f, 59f, false),    // Olympic Stadium
    LandmarkSpec(11.57246, 104.91604, 0.02f, ::buildRailwayStation, 26f, 14f, false), // Phnom Penh Railway Station
    LandmarkSpec(11.56785, 104.93142, 0.14f, ::buildWatTemple, 16f, 22f, false),      // Wat Ounalom (Sisowath Quay)
    LandmarkSpec(11.56850, 104.93250, 0.08f, ::buildRiversideColonial, 8.5f, 12f, false),
    LandmarkSpec(11.56370, 104.91715, 0.0f, ::buildCentralMarket, 28f, 28f, false),   // Orussey Market
    LandmarkSpec(11.54940, 104.91755, 0.0f, ::buildRiversideColonial, 14f, 18f, false),// Tuol Sleng (S-21)
    LandmarkSpec(11.54065, 104.91435, 0.0f, ::buildCentralMarket, 24f, 24f, false),   // Russian Market (TTP)
    LandmarkSpec(11.57405, 104.92865, 0.05f, ::buildTraditionalHouse, 12f, 14f, false),// Phnom Penh Night Market
    LandmarkSpec(11.55200, 104.93400, 0.45f, ::buildTraditionalHouse, 5f, 6.5f, false),
    LandmarkSpec(11.54800, 104.92000, -0.30f, ::buildTraditionalHouse, 5f, 6.5f, false),
    LandmarkSpec(11.55750, 104.93450, 0f, ::buildTraditionalHouse, 5f, 6.5f, false),

    // Distant horizon hills far outside city core
    LandmarkSpec(11.5880, 104.8975, 0f, ::buildForestMountain, 0f, 0f, false),
    LandmarkSpec(11.5902, 104.8998, 0.85f, ::buildForestMountain, 0f, 0f, false),
    LandmarkSpec(11.5862, 104.8955, 1.70f, ::buildForestMountain, 0f, 0f, false),
    LandmarkSpec(11.5895, 104.8958, 2.40f, ::buildForestMountain, 0f, 0f, false),

    // Ceremonial Cambodian Flags around Monument & Palace
    LandmarkSpec(11.5567, 104.9287, 0.20f, ::buildCambodianFlag, 0f, 0f, false),
    LandmarkSpec(11.5561, 104.9277, 0.20f, ::buildCambodianFlag, 0f, 0f, false),
    LandmarkSpec(11.5561, 104.9287, 0.20f, ::buildCambodianFlag, 0f, 0f, false),
    LandmarkSpec(11.5567, 104.9277, 0.20f, ::buildCambodianFlag, 0f, 0f, false),
    LandmarkSpec(11.5655, 104.9322, 0.10f, ::buildCambodianFlag, 0f, 0f, false),
    LandmarkSpec(11.5680, 104.9328, 0.10f, ::buildCambodianFlag, 0f, 0f, false),

    // Real Phnom Penh Skyline Towers & Commercial Hubs (Google Maps verified)
    LandmarkSpec(11.57340, 104.91890, 0.05f, ::buildVattanacCapital, 20f, 17f, false), // Vattanac Capital (187.3m)
    LandmarkSpec(11.57230, 104.91820, 0.04f, ::buildCanadiaTower, 15f, 15f, false),    // Canadia Tower (118m)
    LandmarkSpec(11.57380, 104.92083, 0.06f, ::buildModernSkyscraper, 16f, 16f, false),// Exchange Square (~88m)
    LandmarkSpec(11.57266, 104.90788, -0.05f, ::buildFlatironTower, 16f, 20f, false),  // Flatiron by Meridian (158m)
    LandmarkSpec(11.55563, 104.93723, 0.08f, ::buildNagaWorld, 30f, 18f, false),       // NagaWorld
    LandmarkSpec(11.54800, 104.93370, 0.02f, ::buildAeonMall, 31f, 22f, false),        // Aeon Mall 1
    LandmarkSpec(11.55297, 104.93824, 0.10f, ::buildThePeakTower, 25f, 21f, false),    // The Peak & Shangri-La (220m)
    LandmarkSpec(11.55307, 104.94024, 0.12f, ::buildMorganTower, 18f, 17f, false),     // Morgan Tower Koh Pich (210m)
    LandmarkSpec(11.55195, 104.93985, 0.15f, ::buildKohPichTower, 18f, 18f, false)     // Diamond Twin Tower (126m)
)

private fun buildWatTemple(grp: LODGroup) {
    grp.name = "KhmerWatPagoda"
    grp.lodDistances[0] = 80f; grp.lodDistances[1] = 190f; grp.lodDistances[2] = 360f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        // Perimeter temple courtyard wall
        mb.setMaterial(Materials.concrete(V3(0.95f, 0.92f, 0.82f)))
        mb.addBox(V3(0f, 1.3f, 20f), V3(30f, 2.6f, 0.6f))
        mb.addBox(V3(0f, 1.3f, -20f), V3(30f, 2.6f, 0.6f))
        mb.addBox(V3(-15f, 1.3f, 0f), V3(0.6f, 2.6f, 40f))
        mb.addBox(V3(15f, 1.3f, 0f), V3(0.6f, 2.6f, 40f))
        // Raised sandstone terrace
        mb.setMaterial(Materials.stone(V3(0.84f, 0.80f, 0.72f)))
        mb.addBeveledBox(V3(0f, 0.9f, 0f), V3(16f, 1.8f, 26f), 0.14f)
        // White stucco sanctuary walls & golden columns
        mb.setMaterial(Materials.concrete(V3(0.96f, 0.93f, 0.85f)))
        mb.addBox(V3(0f, 4.4f, 0f), V3(11.6f, 5.2f, 20f))
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.gold())
            for (i in -3..3) {
                val pz = i * 3.1f
                mb.addCylinder(V3(-6.8f, 1.8f, pz), 0.28f, 0.24f, 5.4f, 8)
                mb.addCylinder(V3(6.8f, 1.8f, pz), 0.28f, 0.24f, 5.4f, 8)
            }
        }
        // Multi-tiered sweeping golden Khmer temple roofs + red terracotta trim
        for (t in 0 until 3) {
            val s = 1f - t * 0.22f
            mb.setMaterial(Materials.terracotta())
            mb.addBeveledBox(V3(0f, 7.1f + t * 2.0f, 0f), V3(14.8f * s, 0.35f, 23.2f * s), 0.08f)
            mb.setMaterial(Materials.gold())
            mb.addGableRoof(V3(0f, 7.25f + t * 2.0f, 0f), 14.6f * s, 23.0f * s, 2.5f * s, 0.55f)
        }
        mb.setMaterial(Materials.gold())
        mb.addCylinder(V3(0f, 12.6f, 0f), 1.4f, 0.10f, 8.2f, if (l <= 1) 10 else 6)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 5f, 0f), V3(15f, 5f, 20f))
}

private fun buildIndependenceMonument(grp: LODGroup) {
    grp.name = "IndependenceMonument"
    grp.lodDistances[0] = 85f; grp.lodDistances[1] = 190f; grp.lodDistances[2] = 380f
    val lateriteDeep = Materials.stone(V3(0.42f, 0.17f, 0.14f))
    val lateriteMid = Materials.stone(V3(0.54f, 0.23f, 0.18f))
    val sandstoneTrim = Materials.stone(V3(0.64f, 0.32f, 0.24f))
    val plazaStone = Materials.stone(V3(0.76f, 0.72f, 0.65f))
    val plazaDark = Materials.stone(V3(0.56f, 0.52f, 0.46f))
    val archShadow = Materials.darkTrim()

    val crownProfile = listOf(
        2.35f to 0.0f, 2.48f to 0.55f, 2.22f to 1.25f,
        1.78f to 2.05f, 1.22f to 2.85f, 0.68f to 3.55f, 0.18f to 4.20f
    )

    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = when (l) { 0 -> 24; 1 -> 16; 2 -> 10; else -> 6 }

        // Outer circular landscaped stone walkway & low curb inside the 48m roundabout
        mb.setMaterial(plazaStone)
        mb.addCylinder(V3(0f, 0f, 0f), 26.0f, 25.5f, 0.22f, segs)
        // Radiating N/S/E/W ceremonial stone walkways across roundabout lawn
        if (l <= MeshLODLevel.LOD2) {
            for (k in 0 until 2) {
                mb.addBox(V3(0f, 0.08f, 0f), V3(5.6f, 0.16f, 78f), M4.rotY(k * 1.5707963f))
            }
        }

        // Two-stepped monumental circular fountain base & sandstone coping
        mb.setMaterial(plazaDark)
        mb.addCylinder(V3(0f, 0.22f, 0f), 19.2f, 18.8f, 0.55f, segs)
        mb.setMaterial(plazaStone)
        mb.addCylinder(V3(0f, 0.77f, 0f), 14.5f, 13.8f, 0.95f, segs)
        mb.setMaterial(lateriteDeep)
        mb.addCylinder(V3(0f, 1.72f, 0f), 11.2f, 10.6f, 0.95f, segs)

        // Four grand cardinal stairways & cruciform pedimented portals
        mb.setMaterial(lateriteMid)
        mb.addBeveledBox(V3(0f, 3.85f, 0f), V3(12.2f, 2.45f, 12.2f), if (l <= 1) 0.16f else 0f)
        for (k in 0 until 4) {
            val rot = M4.rotY(k * 1.5707963f)
            // Grand stepped pedestal wing & columns framing central tall doorway
            mb.setMaterial(lateriteMid)
            mb.addBeveledBox(V3(0f, 4.9f, 5.4f), V3(6.8f, 5.2f, 3.6f), 0.12f, rot)
            mb.setMaterial(sandstoneTrim)
            mb.addBeveledBox(V3(0f, 7.65f, 5.8f), V3(7.4f, 0.75f, 4.0f), 0.10f, rot)
            // Tall dark hollow arched sanctuary opening on all 4 sides
            mb.setMaterial(archShadow)
            mb.addBox(V3(0f, 4.45f, 6.2f), V3(2.85f, 4.4f, 2.4f), rot)
            if (l <= MeshLODLevel.LOD1) {
                // Carved Naga balustrade pillars & stairs on each face
                mb.setMaterial(plazaStone)
                for (st in 0 until 4) {
                    val sy = 0.75f + st * 0.48f
                    val sz = 11.6f - st * 1.15f
                    mb.addBox(V3(0f, sy, sz), V3(4.6f, 0.48f, 1.3f), rot)
                }
                mb.setMaterial(lateriteDeep)
                mb.addBox(V3(-2.55f, 2.0f, 9.6f), V3(0.45f, 1.5f, 4.2f), rot)
                mb.addBox(V3(2.55f, 2.0f, 9.6f), V3(0.45f, 1.5f, 4.2f), rot)
            }
        }

        // Tall central recessed cross core behind the 4 portals
        mb.setMaterial(archShadow)
        mb.addBox(V3(0f, 5.2f, 0f), V3(4.2f, 5.8f, 4.2f))

        // 7-tier tapered Angkorian lotus-bud prasat tower (reddish laterite & carved sandstone cornices)
        var baseY = 7.8f
        val tierHeights = floatArrayOf(3.0f, 2.85f, 2.65f, 2.45f, 2.25f, 2.05f, 1.85f)
        val tierWidths = floatArrayOf(10.2f, 9.0f, 7.8f, 6.6f, 5.5f, 4.4f, 3.35f)
        for (t in 0 until 7) {
            val th = tierHeights[t]
            val w = tierWidths[t]
            val bev = if (l <= 1) 0.14f else 0f
            // Main recessed tier shaft (cross-shaped via two intersecting wide & narrow blocks)
            mb.setMaterial(lateriteDeep)
            mb.addBeveledBox(V3(0f, baseY + th * 0.45f, 0f), V3(w * 0.90f, th * 0.76f, w * 0.90f), bev)
            mb.addBeveledBox(V3(0f, baseY + th * 0.45f, 0f), V3(w * 1.06f, th * 0.68f, w * 0.56f), bev * 0.8f)
            mb.addBeveledBox(V3(0f, baseY + th * 0.45f, 0f), V3(w * 0.56f, th * 0.68f, w * 1.06f), bev * 0.8f)
            // Carved overhanging lotus-petal cornice ledge
            mb.setMaterial(lateriteMid)
            mb.addBeveledBox(V3(0f, baseY + th * 0.88f, 0f), V3(w * 1.16f, th * 0.24f, w * 1.16f), bev * 0.7f)
            if (l <= MeshLODLevel.LOD1) {
                mb.setMaterial(sandstoneTrim)
                mb.addBeveledBox(V3(0f, baseY + th * 0.98f, 0f), V3(w * 1.02f, th * 0.14f, w * 1.02f), 0.06f)
                // Corner flame antefixes (Khmer kala/garuda corner finials)
                val off = w * 0.50f
                val antH = th * 0.42f
                for (sx in floatArrayOf(-1f, 1f)) {
                    for (sz in floatArrayOf(-1f, 1f)) {
                        mb.addCylinder(V3(sx * off, baseY + th, sz * off), 0.26f * (1f - t * 0.08f), 0.04f, antH, 5)
                    }
                }
            }
            baseY += th
        }

        // Sculpted lotus-bud stupa crown + bronze/gold pinnacle finial
        mb.setMaterial(lateriteMid)
        mb.addLathe(V3(0f, baseY - 0.1f, 0f), crownProfile, segs)
        mb.setMaterial(Materials.gold())
        mb.addCylinder(V3(0f, baseY + 3.9f, 0f), 0.42f, 0.05f, 2.8f, if (l <= 1) 10 else 6)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 12f, 0f), V3(12f, 12f, 12f))
}

private fun buildRoyalPalace(grp: LODGroup) {
    grp.name = "RoyalPalace"
    grp.lodDistances[0] = 85f; grp.lodDistances[1] = 190f; grp.lodDistances[2] = 380f
    val wallOchre = Materials.concrete(V3(0.95f, 0.87f, 0.56f))
    val wallWhite = Materials.concrete(V3(0.97f, 0.95f, 0.88f))
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        // Royal Palace perimeter wall (cream/ochre) with Khmer sima battlements
        mb.setMaterial(wallOchre)
        mb.addBox(V3(0f, 1.8f, 26f), V3(46f, 3.6f, 0.8f))
        mb.addBox(V3(0f, 1.8f, -26f), V3(46f, 3.6f, 0.8f))
        mb.addBox(V3(-23f, 1.8f, 0f), V3(0.8f, 3.6f, 52f))
        mb.addBox(V3(23f, 1.8f, 0f), V3(0.8f, 3.6f, 52f))
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(wallWhite)
            for (i in -6..6) {
                val px = i * 3.5f
                mb.addCylinder(V3(px, 3.6f, 26f), 0.34f, 0.04f, 0.95f, 4)
                mb.addCylinder(V3(px, 3.6f, -26f), 0.34f, 0.04f, 0.95f, 4)
            }
            for (i in -7..7) {
                val pz = i * 3.5f
                mb.addCylinder(V3(-23f, 3.6f, pz), 0.34f, 0.04f, 0.95f, 4)
                mb.addCylinder(V3(23f, 3.6f, pz), 0.34f, 0.04f, 0.95f, 4)
            }
        }
        // Sandstone terrace & Royal Throne Hall white colonnade walls
        mb.setMaterial(Materials.stone(V3(0.88f, 0.84f, 0.76f)))
        mb.addBeveledBox(V3(0f, 1.2f, 0f), V3(22f, 2.4f, 34f), 0.15f)
        mb.setMaterial(wallWhite)
        mb.addBox(V3(0f, 5.6f, 0f), V3(16f, 6.4f, 28f))
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.gold())
            for (i in -4..4) {
                val pz = i * 3.1f
                mb.addCylinder(V3(-9.2f, 2.4f, pz), 0.34f, 0.28f, 6.4f, 8)
                mb.addCylinder(V3(9.2f, 2.4f, pz), 0.34f, 0.28f, 6.4f, 8)
            }
        }
        for (t in 0 until 3) {
            val s = 1f - t * 0.22f
            mb.setMaterial(Materials.terracotta())
            mb.addBeveledBox(V3(0f, 8.7f + t * 2.4f, 0f), V3(18.7f * s, 0.38f, 30.2f * s), 0.08f)
            mb.setMaterial(Materials.gold())
            mb.addGableRoof(V3(0f, 8.9f + t * 2.4f, 0f), 18.5f * s, 30f * s, 3f * s, 0.6f)
        }
        mb.setMaterial(Materials.gold())
        mb.addCylinder(V3(0f, 14.5f, 0f), 2.1f, 0.12f, 11.8f, if (l <= 1) 12 else 6)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 6f, 0f), V3(23f, 6f, 26f))
}

private fun buildWatPhnom(grp: LODGroup) {
    grp.name = "WatPhnom"
    grp.lodDistances[0] = 75f; grp.lodDistances[1] = 175f; grp.lodDistances[2] = 340f
    val stupaProfile = listOf(
        6.2f to 14f, 5.6f to 16.5f, 4.4f to 18.5f,
        3.8f to 22f, 2.4f to 26.5f, 0.9f to 33f, 0.12f to 39f
    )
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = when (l) { 0 -> 16; 1 -> 12; else -> 8 }
        mb.setMaterial(Materials.foliage(V3(0.22f, 0.44f, 0.18f)))
        mb.addCylinder(V3(), 34f, 16f, 14f, segs)
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.stone(V3(0.72f, 0.68f, 0.62f)))
            val steps = if (l == MeshLODLevel.LOD0) 10 else 5
            for (step in 0 until steps) {
                val t = step.toFloat() / steps
                mb.addBox(V3(15f + (1f - t) * 16f, t * 13.5f, 0f), V3(3.4f, 1.5f, 5.2f))
            }
        }
        mb.setMaterial(Materials.stone(V3(0.88f, 0.85f, 0.78f)))
        mb.addLathe(V3(-3f, 0f, 0f), stupaProfile, segs)
        mb.setMaterial(Materials.concrete(V3(0.94f, 0.90f, 0.80f)))
        mb.addBox(V3(7f, 16.5f, 0f), V3(9f, 5f, 14f))
        mb.setMaterial(Materials.terracotta())
        mb.addGableRoof(V3(7f, 19f, 0f), 9.4f, 14.4f, 3.2f, 0.5f)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 12f, 0f), V3(34f, 12f, 34f))
}

private fun buildCentralMarket(grp: LODGroup) {
    grp.name = "CentralMarket"
    grp.lodDistances[0] = 85f; grp.lodDistances[1] = 190f; grp.lodDistances[2] = 360f
    val artDecoYellow = V3(0.92f, 0.78f, 0.36f)
    val domeProfile = listOf(
        20.5f to 10.5f, 19.2f to 13.5f, 15.5f to 17.5f,
        9.5f to 20.8f, 3.2f to 22.5f, 0.2f to 24.5f
    )
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = when (l) { 0 -> 20; 1 -> 14; else -> 8 }
        mb.setMaterial(Materials.concrete(artDecoYellow))
        mb.addCylinder(V3(), 21f, 20.5f, 10.5f, segs)
        mb.setMaterial(Materials.concrete(V3(0.95f, 0.84f, 0.44f)))
        mb.addLathe(V3(), domeProfile, segs)
        for (w in 0 until 4) {
            val rot = M4.rotY(w * 1.5707963f)
            mb.setMaterial(Materials.concrete(artDecoYellow))
            mb.addBeveledBox(V3(0f, 4.8f, 26f), V3(14f, 9.6f, 22f), 0.25f, rot)
            mb.setMaterial(Materials.terracotta())
            mb.addGableRoof(V3(0f, 9.6f, 26f), 14.2f, 22.2f, 2.8f, 0.4f, rot)
            if (l <= MeshLODLevel.LOD1) {
                mb.setMaterial(Materials.stone(V3(0.94f, 0.90f, 0.78f)))
                for (px in floatArrayOf(-5f, 0f, 5f)) {
                    mb.addBox(V3(px, 4.5f, 37.3f), V3(1.1f, 9f, 1.1f), rot)
                }
            }
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 10f, 0f), V3(38f, 10f, 38f))
}

private fun buildOlympicStadium(grp: LODGroup) {
    grp.name = "OlympicStadium"
    grp.lodDistances[0] = 100f; grp.lodDistances[1] = 220f; grp.lodDistances[2] = 420f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = when (l) { 0 -> 24; 1 -> 16; else -> 10 }
        mb.setMaterial(Materials.foliage(V3(0.18f, 0.54f, 0.20f)))
        mb.addBox(V3(0f, 0.15f, 0f), V3(52f, 0.3f, 84f))
        mb.setMaterial(Materials.concrete(V3(0.74f, 0.72f, 0.68f)))
        val tiers = if (l <= MeshLODLevel.LOD1) 3 else 1
        for (tier in 0 until tiers) {
            val h = 4f + tier * 3.8f
            val off = 32f + tier * 5f
            mb.addBox(V3(-off, h * 0.5f, 0f), V3(6.5f, h, 96f + tier * 10f))
            mb.addBox(V3(off, h * 0.5f, 0f), V3(6.5f, h, 96f + tier * 10f))
            mb.addBox(V3(0f, h * 0.5f, -50f - tier * 5f), V3(68f + tier * 10f, h, 6.5f))
            mb.addBox(V3(0f, h * 0.5f, 50f + tier * 5f), V3(68f + tier * 10f, h, 6.5f))
        }
        mb.setMaterial(Materials.steel())
        mb.addBeveledBox(V3(-40f, 18f, 0f), V3(18f, 1.2f, 86f), 0.2f)
        if (l <= MeshLODLevel.LOD2) {
            for (sx in floatArrayOf(-44f, 44f)) {
                for (sz in floatArrayOf(-54f, 54f)) {
                    mb.setMaterial(Materials.steel())
                    mb.addCylinder(V3(sx, 0f, sz), 1.1f, 0.6f, 34f, if (segs > 8) 8 else 6)
                    mb.setMaterial(Materials.headlight())
                    mb.addBox(V3(sx, 34.5f, sz), V3(4.5f, 2.2f, 1.2f))
                }
            }
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 8f, 0f), V3(46f, 8f, 58f))
}

private fun buildRiversideColonial(grp: LODGroup) {
    grp.name = "RiversideColonial"
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(Materials.concrete(V3(0.88f, 0.80f, 0.58f)))
        mb.addBeveledBox(V3(0f, 5.5f, 0f), V3(14f, 11f, 22f), 0.12f)
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.stone(V3(0.92f, 0.88f, 0.78f)))
            for (i in -2..2) mb.addBox(V3(7.6f, 1.9f, i * 4.5f), V3(0.7f, 3.8f, 0.7f))
            mb.addBeveledBox(V3(7.5f, 4f, 0f), V3(1.6f, 0.35f, 21f), 0.05f)
            mb.addBeveledBox(V3(7.5f, 7.6f, 0f), V3(1.6f, 0.35f, 21f), 0.05f)
            mb.setMaterial(Materials.wood(V3(0.18f, 0.42f, 0.24f)))
            for (f in 1..2) {
                for (i in -2..2) mb.addBox(V3(7.05f, 1.8f + f * 3.6f, i * 4.5f), V3(0.18f, 1.8f, 1.4f))
            }
        }
        mb.setMaterial(Materials.terracotta())
        mb.addGableRoof(V3(0f, 11f, 0f), 14.4f, 22.4f, 3.2f, 0.5f)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 6f, 0f), V3(7.5f, 6f, 11.2f))
}

private fun buildTraditionalHouse(grp: LODGroup) {
    grp.name = "KhmerTraditionalHouse"
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(Materials.wood(V3(0.34f, 0.20f, 0.10f)))
        for (sx in floatArrayOf(-3.6f, 0f, 3.6f)) {
            for (sz in floatArrayOf(-4.8f, 0f, 4.8f)) {
                mb.addCylinder(V3(sx, 0f, sz), 0.22f, 0.18f, 2.5f, if (l <= 1) 8 else 5)
            }
        }
        mb.addBeveledBox(V3(0f, 2.65f, 0f), V3(8.4f, 0.3f, 11.6f), 0.04f)
        mb.setMaterial(Materials.wood(V3(0.48f, 0.30f, 0.16f)))
        mb.addBeveledBox(V3(0f, 4.3f, -0.6f), V3(7.2f, 3f, 8.8f), 0.05f)
        mb.setMaterial(Materials.terracotta())
        mb.addGableRoof(V3(0f, 5.8f, -0.6f), 7.6f, 9.4f, 3.4f, 0.65f)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 3.5f, 0f), V3(4.2f, 3.5f, 5.8f))
}

private fun addArchitecturalPodium(
    mb: MeshBuilder,
    lod: Int,
    w: Float,
    h: Float,
    d: Float,
    stoneCol: V3,
    accentMat: PbrMat = Materials.steel()
) {
    val hw = w * 0.5f
    val hd = d * 0.5f
    // Stone podium core + glazed retail storefront band + upper cornice
    mb.setMaterial(Materials.stone(stoneCol))
    mb.addBeveledBox(V3(0f, 1.1f, 0f), V3(w + 0.8f, 2.2f, d + 0.8f), 0.15f)
    mb.setMaterial(Materials.glass())
    mb.addBeveledBox(V3(0f, h * 0.48f, 0f), V3(w - 0.5f, h * 0.78f, d - 0.5f), 0.18f)
    mb.setMaterial(Materials.concrete(V3(stoneCol.x * 1.18f, stoneCol.y * 1.18f, stoneCol.z * 1.16f)))
    mb.addBeveledBox(V3(0f, h - 0.9f, 0f), V3(w + 0.7f, 1.8f, d + 0.7f), 0.15f)
    if (lod <= MeshLODLevel.LOD2) {
        mb.setMaterial(accentMat)
        val floors = max(2, (h / 4.2f).toInt())
        for (f in 1 until floors) {
            val fy = f * (h / floors)
            mb.addBox(V3(0f, fy, 0f), V3(w + 0.35f, 0.48f, d + 0.35f))
        }
        if (lod <= MeshLODLevel.LOD1) {
            // Colonnade pillars along all 4 podium facades + main entrance canopy
            mb.setMaterial(Materials.stone(V3(0.84f, 0.82f, 0.78f)))
            val colsX = max(3, (w / 7.5f).toInt())
            val colsZ = max(3, (d / 7.5f).toInt())
            for (i in 0..colsX) {
                val px = -hw + 0.8f + (i.toFloat() / colsX) * (w - 1.6f)
                mb.addBox(V3(px, h * 0.5f, hd - 0.15f), V3(0.95f, h, 0.95f))
                mb.addBox(V3(px, h * 0.5f, -hd + 0.15f), V3(0.95f, h, 0.95f))
            }
            for (i in 1 until colsZ) {
                val pz = -hd + 0.8f + (i.toFloat() / colsZ) * (d - 1.6f)
                mb.addBox(V3(-hw + 0.15f, h * 0.5f, pz), V3(0.95f, h, 0.95f))
                mb.addBox(V3(hw - 0.15f, h * 0.5f, pz), V3(0.95f, h, 0.95f))
            }
            mb.setMaterial(accentMat)
            mb.addBeveledBox(V3(0f, 4.4f, hd + 1.8f), V3(min(14f, w * 0.45f), 0.45f, 3.4f), 0.08f)
        }
    }
}

private fun addTowerSpandrelRibs(
    mb: MeshBuilder,
    lod: Int,
    cx: Float,
    cz: Float,
    yStart: Float,
    yEnd: Float,
    w: Float,
    d: Float,
    bandStep: Float = 10f
) {
    if (lod > MeshLODLevel.LOD2) return
    mb.setMaterial(Materials.steel())
    var y = yStart + bandStep
    while (y < yEnd - 2f) {
        mb.addBox(V3(cx, y, cz), V3(w + 0.55f, 0.52f, d + 0.55f))
        y += bandStep
    }
    if (lod <= MeshLODLevel.LOD1) {
        val hw = w * 0.5f + 0.18f
        val hd = d * 0.5f + 0.18f
        val h = yEnd - yStart
        val cy = (yStart + yEnd) * 0.5f
        for (sx in floatArrayOf(-1f, 1f)) {
            for (sz in floatArrayOf(-1f, 1f)) {
                mb.addBox(V3(cx + sx * hw, cy, cz + sz * hd), V3(0.70f, h, 0.70f))
            }
        }
    }
}

private fun buildModernSkyscraper(grp: LODGroup) {
    grp.name = "PhnomPenhSkyscraper"
    grp.lodDistances[0] = 110f; grp.lodDistances[1] = 240f; grp.lodDistances[2] = 460f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 32f, 18f, 32f, V3(0.42f, 0.44f, 0.48f))
        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(0f, 58f, 0f), V3(22f, 82f, 22f), 0.35f)
        mb.addBeveledBox(V3(0f, 112f, 2f), V3(15f, 32f, 15f), 0.30f)
        addTowerSpandrelRibs(mb, l, 0f, 0f, 18f, 99f, 22f, 22f, 11f)
        addTowerSpandrelRibs(mb, l, 0f, 2f, 99f, 128f, 15f, 15f, 10f)
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.neonSign(V3(0.25f, 0.72f, 1f)))
            mb.addBox(V3(0f, 128.5f, 2f), V3(15.4f, 0.9f, 15.4f))
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 60f, 0f), V3(16f, 60f, 16f))
}

private fun buildVattanacCapital(grp: LODGroup) {
    grp.name = "VattanacCapital"
    grp.lodDistances[0] = 135f; grp.lodDistances[1] = 310f; grp.lodDistances[2] = 640f
    val dragonGlass = PbrMat(V3(0.46f, 0.68f, 0.86f), 0.08f, 0.38f, 1f, 0f)
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 40f, 18f, 34f, V3(0.68f, 0.70f, 0.74f))
        // Iconic curved "Dragon Back" tapered 39-story Vattanac Capital silhouette
        val tierCount = 6
        var cy = 18f
        val tierH = 26.5f
        for (t in 0 until tierCount) {
            val frac = t.toFloat() / tierCount
            val w = 28f - frac * 14f
            val d = 24f - frac * 9f
            val shiftX = frac * frac * 7.5f
            mb.setMaterial(dragonGlass)
            mb.addBeveledBox(V3(shiftX, cy + tierH * 0.5f, 0f), V3(w, tierH + 0.5f, d), 0.40f)
            addTowerSpandrelRibs(mb, l, shiftX, 0f, cy, cy + tierH, w, d, 13f)
            cy += tierH
        }
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.neonSign(V3(0.42f, 0.86f, 1f)))
            mb.addBox(V3(6.2f, cy + 0.6f, 0f), V3(14.5f, 1.1f, 15.5f))
            mb.setMaterial(Materials.steel())
            mb.addCylinder(V3(7.2f, cy + 0.8f, 0f), 0.8f, 0.18f, 12f, 8)
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 80f, 0f), V3(20f, 80f, 17f))
}

private fun buildNationalMuseum(grp: LODGroup) {
    grp.name = "NationalMuseum"
    grp.lodDistances[0] = 90f; grp.lodDistances[1] = 200f; grp.lodDistances[2] = 420f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(Materials.terracotta())
        mb.addBeveledBox(V3(0f, 4.5f, 0f), V3(46f, 9f, 34f), 0.15f)
        mb.setMaterial(Materials.stone(V3(0.78f, 0.68f, 0.54f)))
        mb.addBox(V3(0f, 0.6f, 0f), V3(48f, 1.2f, 36f))
        mb.setMaterial(Materials.terracotta())
        mb.addGableRoof(V3(0f, 9f, 0f), 47f, 35f, 5.2f, 0.9f)
        mb.setMaterial(Materials.gold())
        mb.addCylinder(V3(0f, 14f, 0f), 1.8f, 0.2f, 8.5f, if (l <= 1) 10 else 6)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 5f, 0f), V3(24f, 5f, 18f))
}

private fun buildNagaWorld(grp: LODGroup) {
    grp.name = "NagaWorld"
    grp.lodDistances[0] = 130f; grp.lodDistances[1] = 280f; grp.lodDistances[2] = 560f
    val champagneGlass = PbrMat(V3(0.76f, 0.66f, 0.44f), 0.10f, 0.35f, 1f, 0f)
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 62f, 16f, 36f, V3(0.92f, 0.84f, 0.66f), Materials.gold())
        mb.setMaterial(champagneGlass)
        mb.addBeveledBox(V3(-16f, 34f, 0f), V3(23f, 38f, 21f), 0.35f)
        mb.addBeveledBox(V3(16f, 38f, 0f), V3(23f, 46f, 21f), 0.35f)
        addTowerSpandrelRibs(mb, l, -16f, 0f, 16f, 53f, 23f, 21f, 8.5f)
        addTowerSpandrelRibs(mb, l, 16f, 0f, 16f, 61f, 23f, 21f, 8.5f)
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.gold())
            mb.addBox(V3(0f, 16.2f, 18.2f), V3(46f, 1.8f, 0.9f))
            mb.addBeveledBox(V3(0f, 6.2f, 19.6f), V3(20f, 0.9f, 5.2f), 0.10f)
            mb.addBox(V3(-16f, 53.5f, 0f), V3(23.8f, 1.6f, 21.8f))
            mb.addBox(V3(16f, 61.5f, 0f), V3(23.8f, 1.6f, 21.8f))
            mb.setMaterial(Materials.neonSign(V3(1.0f, 0.82f, 0.24f)))
            mb.addBox(V3(0f, 5.2f, 22.1f), V3(16f, 1.0f, 0.5f))
            mb.addBox(V3(-16f, 54.6f, 0f), V3(22.4f, 0.7f, 20.4f))
            mb.addBox(V3(16f, 62.6f, 0f), V3(22.4f, 0.7f, 20.4f))
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 25f, 0f), V3(31f, 25f, 18f))
}

private fun buildAeonMall(grp: LODGroup) {
    grp.name = "AeonMall"
    grp.lodDistances[0] = 130f; grp.lodDistances[1] = 280f; grp.lodDistances[2] = 520f
    val aeonWhite = Materials.concrete(V3(0.95f, 0.96f, 0.98f))
    val aeonMagenta = Materials.neonSign(V3(0.84f, 0.14f, 0.52f))
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 62f, 20f, 44f, V3(0.90f, 0.92f, 0.94f), Materials.steel())
        // Wide glazed atrium bays & horizontal louver bands
        mb.setMaterial(Materials.glass())
        mb.addBox(V3(0f, 10.5f, 22.1f), V3(46f, 15f, 0.7f))
        mb.addBox(V3(0f, 10.5f, -22.1f), V3(46f, 15f, 0.7f))
        mb.addBox(V3(-31.1f, 10.5f, 0f), V3(0.7f, 15f, 30f))
        mb.addBox(V3(31.1f, 10.5f, 0f), V3(0.7f, 15f, 30f))
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(aeonWhite)
            for (ly in floatArrayOf(5.8f, 10.5f, 15.2f, 19.8f)) {
                mb.addBox(V3(0f, ly, 0f), V3(63.2f, 0.75f, 45.2f))
            }
            mb.setMaterial(aeonMagenta)
            mb.addBox(V3(0f, 18.8f, 22.6f), V3(36f, 1.6f, 0.6f))
            mb.addBox(V3(0f, 18.8f, -22.6f), V3(36f, 1.6f, 0.6f))
            mb.addBox(V3(31.4f, 18.8f, 0f), V3(0.6f, 1.6f, 24f))
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 10f, 0f), V3(31f, 10f, 22f))
}

private fun buildKohPichTower(grp: LODGroup) {
    grp.name = "KohPichTower"
    grp.lodDistances[0] = 140f; grp.lodDistances[1] = 320f; grp.lodDistances[2] = 640f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 36f, 14f, 36f, V3(0.46f, 0.50f, 0.56f))
        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(-8.5f, 68f, 0f), V3(14f, 108f, 18f), 0.30f)
        mb.addBeveledBox(V3(8.5f, 76f, 0f), V3(14f, 124f, 18f), 0.30f)
        addTowerSpandrelRibs(mb, l, -8.5f, 0f, 14f, 122f, 14f, 18f, 10f)
        addTowerSpandrelRibs(mb, l, 8.5f, 0f, 14f, 138f, 14f, 18f, 10f)
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.steel())
            mb.addBox(V3(0f, 56f, 0f), V3(20f, 3.6f, 12f))
            mb.setMaterial(Materials.neonSign(V3(0.25f, 0.92f, 0.78f)))
            mb.addBox(V3(-8.5f, 122.5f, 0f), V3(14.4f, 1.0f, 18.4f))
            mb.addBox(V3(8.5f, 138.5f, 0f), V3(14.4f, 1.2f, 18.4f))
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 60f, 0f), V3(18f, 60f, 18f))
}

private fun buildSihanoukMemorial(grp: LODGroup) {
    grp.name = "SihanoukMemorial"
    grp.lodDistances[0] = 65f; grp.lodDistances[1] = 150f; grp.lodDistances[2] = 300f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = if (l <= 1) 16 else 8
        mb.setMaterial(Materials.stone(V3(0.84f, 0.80f, 0.72f)))
        mb.addCylinder(V3(), 11.5f, 11.0f, 0.6f, segs)
        mb.addCylinder(V3(0f, 0.6f, 0f), 7.5f, 6.8f, 1.2f, segs)
        mb.setMaterial(Materials.gold())
        for (i in 0 until 4) {
            val a = i * 1.5707963f + 0.785398f
            mb.addCylinder(V3(cos(a) * 3.8f, 1.8f, sin(a) * 3.8f), 0.36f, 0.30f, 7.2f, 8)
        }
        // Khmer tiered bronze canopy stupa + royal statue silhouette
        mb.setMaterial(Materials.stone(V3(0.28f, 0.22f, 0.18f)))
        mb.addCylinder(V3(0f, 1.8f, 0f), 0.85f, 0.55f, 4.4f, 8)
        mb.setMaterial(Materials.gold())
        mb.addBeveledBox(V3(0f, 9.1f, 0f), V3(7.6f, 0.65f, 7.6f), 0.10f)
        mb.addGableRoof(V3(0f, 9.45f, 0f), 7.8f, 7.8f, 2.2f, 0.3f)
        mb.addCylinder(V3(0f, 11.6f, 0f), 1.4f, 0.08f, 7.4f, if (l <= 1) 10 else 6)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 6f, 0f), V3(8f, 6f, 8f))
}

private fun buildChaktomukHall(grp: LODGroup) {
    grp.name = "ChaktomukHall"
    grp.lodDistances[0] = 85f; grp.lodDistances[1] = 190f; grp.lodDistances[2] = 380f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(Materials.stone(V3(0.90f, 0.88f, 0.82f)))
        mb.addBeveledBox(V3(0f, 1.0f, 0f), V3(36f, 2.0f, 32f), 0.15f)
        mb.setMaterial(Materials.terracotta())
        mb.addBeveledBox(V3(0f, 5.2f, 0f), V3(28f, 6.4f, 24f), 0.15f)
        // Iconic Khmer modernist fanned roof wings
        mb.setMaterial(Materials.concrete(V3(0.96f, 0.94f, 0.88f)))
        mb.addGableRoof(V3(0f, 8.4f, 0f), 34f, 28f, 4.4f, 0.9f)
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.terracotta())
            mb.addGableRoof(V3(0f, 11.2f, 0f), 22f, 18f, 3.2f, 0.6f)
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 6f, 0f), V3(18f, 6f, 16f))
}

private fun buildRailwayStation(grp: LODGroup) {
    grp.name = "RailwayStation"
    grp.lodDistances[0] = 80f; grp.lodDistances[1] = 180f; grp.lodDistances[2] = 360f
    val artDecoCream = Materials.concrete(V3(0.95f, 0.90f, 0.72f))
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(artDecoCream)
        mb.addBeveledBox(V3(0f, 4.5f, 0f), V3(48f, 9.0f, 18f), 0.15f)
        mb.addBeveledBox(V3(0f, 7.5f, 2f), V3(14f, 15.0f, 18f), 0.20f)
        mb.setMaterial(Materials.terracotta())
        mb.addGableRoof(V3(-17f, 9.0f, 0f), 16f, 19f, 2.8f, 0.5f)
        mb.addGableRoof(V3(17f, 9.0f, 0f), 16f, 19f, 2.8f, 0.5f)
        mb.addGableRoof(V3(0f, 15.0f, 2f), 14.5f, 19f, 3.6f, 0.4f)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 7f, 0f), V3(24f, 7f, 9f))
}

private fun buildCanadiaTower(grp: LODGroup) {
    grp.name = "CanadiaTower"
    grp.lodDistances[0] = 130f; grp.lodDistances[1] = 300f; grp.lodDistances[2] = 600f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 30f, 18f, 30f, V3(0.76f, 0.77f, 0.80f))
        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(0f, 62f, 0f), V3(22f, 88f, 22f), 0.30f)
        addTowerSpandrelRibs(mb, l, 0f, 0f, 18f, 106f, 22f, 22f, 11f)
        mb.setMaterial(Materials.steel())
        mb.addBeveledBox(V3(0f, 111f, 0f), V3(16f, 10f, 16f), 0.25f)
        mb.addCylinder(V3(0f, 116f, 0f), 0.8f, 0.2f, 12f, 8)
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 58f, 0f), V3(15f, 58f, 15f))
}

private fun buildThePeakTower(grp: LODGroup) {
    grp.name = "ThePeakPhnomPenh"
    grp.lodDistances[0] = 150f; grp.lodDistances[1] = 340f; grp.lodDistances[2] = 700f
    val bronzeGlass = PbrMat(V3(0.68f, 0.50f, 0.24f), 0.12f, 0.45f, 1f, 0f)
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 50f, 20f, 42f, V3(0.46f, 0.42f, 0.38f), Materials.gold())
        mb.setMaterial(bronzeGlass)
        mb.addBeveledBox(V3(-15f, 112f, -4f), V3(16f, 184f, 20f), 0.30f)
        mb.addBeveledBox(V3(15f, 112f, -4f), V3(16f, 184f, 20f), 0.30f)
        mb.addBeveledBox(V3(0f, 128f, 10f), V3(18f, 216f, 18f), 0.35f)
        addTowerSpandrelRibs(mb, l, -15f, -4f, 20f, 204f, 16f, 20f, 14f)
        addTowerSpandrelRibs(mb, l, 15f, -4f, 20f, 204f, 16f, 20f, 14f)
        addTowerSpandrelRibs(mb, l, 0f, 10f, 20f, 236f, 18f, 18f, 14f)
        if (l <= MeshLODLevel.LOD2) {
            mb.setMaterial(Materials.gold())
            mb.addBox(V3(0f, 236f, 10f), V3(18.6f, 2.4f, 18.6f))
            mb.setMaterial(Materials.neonSign(V3(1.0f, 0.80f, 0.28f)))
            mb.addBox(V3(-15f, 204.5f, -4f), V3(16.4f, 1.4f, 20.4f))
            mb.addBox(V3(15f, 204.5f, -4f), V3(16.4f, 1.4f, 20.4f))
        }
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 90f, 0f), V3(25f, 90f, 21f))
}

private fun buildMorganTower(grp: LODGroup) {
    grp.name = "MorganTower"
    grp.lodDistances[0] = 150f; grp.lodDistances[1] = 340f; grp.lodDistances[2] = 700f
    val blueGlass = PbrMat(V3(0.18f, 0.42f, 0.64f), 0.08f, 0.40f, 1f, 0f)
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 36f, 18f, 34f, V3(0.42f, 0.46f, 0.52f))
        mb.setMaterial(blueGlass)
        mb.addBeveledBox(V3(0f, 112f, 0f), V3(24f, 190f, 22f), 0.40f)
        addTowerSpandrelRibs(mb, l, 0f, 0f, 18f, 206f, 24f, 22f, 14f)
        mb.setMaterial(Materials.neonSign(V3(0.35f, 0.82f, 1f)))
        mb.addBox(V3(0f, 208f, 0f), V3(22f, 2.0f, 20f))
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 90f, 0f), V3(18f, 90f, 17f))
}

private fun buildFlatironTower(grp: LODGroup) {
    grp.name = "FlatironPhnomPenh"
    grp.lodDistances[0] = 140f; grp.lodDistances[1] = 300f; grp.lodDistances[2] = 620f
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        addArchitecturalPodium(mb, l, 32f, 16f, 40f, V3(0.44f, 0.46f, 0.50f))
        mb.setMaterial(Materials.glass())
        mb.addBeveledBox(V3(0f, 86f, 0f), V3(20f, 140f, 28f), 0.45f)
        addTowerSpandrelRibs(mb, l, 0f, 0f, 16f, 156f, 20f, 28f, 12f)
        mb.setMaterial(Materials.steel())
        mb.addBox(V3(0f, 157f, 0f), V3(16f, 2.0f, 24f))
        grp.lods[l].computeBounds()
    }
    grp.collision = CollisionBox(V3(0f, 70f, 0f), V3(16f, 70f, 20f))
}

private fun buildCambodianFlag(grp: LODGroup) {
    grp.name = "CambodianFlag"
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        mb.setMaterial(Materials.steel())
        mb.addCylinder(V3(), 0.12f, 0.08f, 9.5f, if (l <= 1) 8 else 5)
        mb.setMaterial(Materials.fabric(V3(0.02f, 0.18f, 0.56f)))
        mb.addBox(V3(1.1f, 8.95f, 0f), V3(2.2f, 0.35f, 0.04f))
        mb.addBox(V3(1.1f, 7.65f, 0f), V3(2.2f, 0.35f, 0.04f))
        mb.setMaterial(Materials.fabric(V3(0.82f, 0.10f, 0.14f)))
        mb.addBox(V3(1.1f, 8.30f, 0f), V3(2.2f, 0.95f, 0.04f))
        if (l <= MeshLODLevel.LOD1) {
            mb.setMaterial(Materials.concrete(V3(0.95f, 0.95f, 0.95f)))
            mb.addBox(V3(1.1f, 8.30f, 0f), V3(0.55f, 0.45f, 0.06f))
        }
        grp.lods[l].computeBounds()
    }
}

private fun mountainSurfaceY(r: Float): Float {
    val t = min(max(r / 260f, 0f), 1f)
    return 215f * (1f - t.pow(1.6f))
}

private fun buildForestMountain(grp: LODGroup) {
    grp.name = "ForestMountain"
    grp.lodDistances[0] = 700f; grp.lodDistances[1] = 1300f; grp.lodDistances[2] = 1900f
    val profile = listOf(
        260f to 0f, 222f to 40f, 168f to 110f, 96f to 168f, 44f to 200f, 0f to 215f
    )
    for (l in 0 until MeshLODLevel.LOD_COUNT) {
        val mb = MeshBuilder(grp.lods[l])
        val segs = when (l) { 0 -> 14; 1 -> 10; 2 -> 7; else -> 6 }
        mb.setMaterial(Materials.stone(V3(0.42f, 0.46f, 0.34f)))
        mb.addLathe(V3(), profile, segs)
        val treeCount = when (l) { 0 -> 90; 1 -> 45; 2 -> 20; else -> 0 }
        if (treeCount > 0) {
            val tSl = if (l == 0) 8 else 5
            val tSt = if (l == 0) 6 else 4
            mb.setMaterial(Materials.foliage(V3(0.14f, 0.36f, 0.13f)))
            for (i in 0 until treeCount) {
                val ang = i * 2.399963f
                val rr = 40f + 200f * sqrt((i + 0.5f) / treeCount)
                val y = mountainSurfaceY(rr) + 4f
                val rad = 7f + (i % 5) * 1.2f
                mb.addEllipsoid(V3(cos(ang) * rr * 0.92f, y, sin(ang) * rr * 0.92f), V3(rad * 0.9f, rad * 1.3f, rad * 0.9f), tSl, tSt)
            }
        }
        grp.lods[l].computeBounds()
    }
}

private fun pointInLandmarkFootprint(
    px: Float, pz: Float, lx: Float, lz: Float,
    yaw: Float, hx: Float, hz: Float, circular: Boolean
): Boolean {
    val dx = px - lx
    val dz = pz - lz
    if (circular) return dx * dx + dz * dz <= hx * hx
    val c = cos(-yaw)
    val s = sin(-yaw)
    val rx = dx * c - dz * s
    val rz = dx * s + dz * c
    return abs(rx) <= hx && abs(rz) <= hz
}

fun removeLandmarkOverlappingBuildings(game: Game, map: MapData): Int {
    if (map.buildings.isEmpty()) return 0
    class Zone(val x: Float, val z: Float, val yaw: Float, val hx: Float, val hz: Float, val circular: Boolean)
    val zones = ArrayList<Zone>()
    val tmp = FloatArray(2)
    for (s in kLandmarkSpecs) {
        if (s.clearHalfX <= 0f || s.clearHalfZ <= 0f) continue
        game.worldFromLatLon(s.lat, s.lon, tmp)
        zones.add(Zone(tmp[0], tmp[1], s.yaw, s.clearHalfX, s.clearHalfZ, s.clearCircular))
    }

    val kept = ArrayList<Building>(map.buildings.size)
    var removed = 0
    for (b in map.buildings) {
        val n = b.ptCount
        if (n < 3) {
            kept.add(b)
            continue
        }
        var cx = 0f; var cz = 0f
        for (k in 0 until n) {
            cx += map.buildPtsX[b.firstPt + k]
            cz += map.buildPtsZ[b.firstPt + k]
        }
        cx /= n; cz /= n

        var overlap = false
        for (z in zones) {
            if (pointInLandmarkFootprint(cx, cz, z.x, z.z, z.yaw, z.hx, z.hz, z.circular)) {
                overlap = true; break
            }
            for (k in 0 until n) {
                if (pointInLandmarkFootprint(map.buildPtsX[b.firstPt + k], map.buildPtsZ[b.firstPt + k], z.x, z.z, z.yaw, z.hx, z.hz, z.circular)) {
                    overlap = true; break
                }
            }
            if (overlap) break
            if (pointInPolygon(map.buildPtsX, map.buildPtsZ, b.firstPt, n, z.x, z.z)) {
                overlap = true; break
            }
        }
        if (overlap) removed++ else kept.add(b)
    }

    if (removed > 0) {
        map.buildings = kept
        map.grid.build(map.buildings, map.buildPtsX, map.buildPtsZ, 50f)
    }
    return removed
}

class LandmarkLibrary {
    val instances = ArrayList<LandmarkInstance>()

    fun buildAll(game: Game) {
        instances.clear()
        val xz = FloatArray(2)
        for (s in kLandmarkSpecs) {
            game.worldFromLatLon(s.lat, s.lon, xz)
            val grp = LODGroup()
            s.builder(grp)
            instances.add(LandmarkInstance(grp, V3(xz[0], 0f, xz[1]), s.yaw, s.lat, s.lon))
        }
    }
}
