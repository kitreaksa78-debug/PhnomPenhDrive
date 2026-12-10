package com.phnompenh.drive

import com.phnompenh.drive.engine.CharacterRig
import com.phnompenh.drive.engine.EnvironmentMeshLibrary
import com.phnompenh.drive.engine.Game
import com.phnompenh.drive.engine.InputState
import com.phnompenh.drive.engine.LandmarkLibrary
import com.phnompenh.drive.engine.PropKind
import com.phnompenh.drive.engine.VehicleMeshLibrary
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

class EngineSimulationTest {

    private fun resolveAsset(relPath: String): File {
        val candidates = listOf(
            File("src/main/assets/$relPath"),
            File("app/src/main/assets/$relPath")
        )
        return candidates.first { it.exists() }
    }

    @Test
    fun loadsRealMapAndSimulatesCleanly() {
        val mapBytes = resolveAsset("map.ppmap").readBytes()
        val game = Game()
        assertTrue("MapData should load valid map.ppmap", game.init(mapBytes))
        assertTrue("Should load roads", game.map.roads.isNotEmpty())
        assertTrue("Should load buildings", game.map.buildings.isNotEmpty())
        assertTrue("Should load water polygons", game.map.waters.isNotEmpty())
        assertTrue("Should spawn traffic", game.traffic.isNotEmpty())
        assertTrue("Should spawn pedestrians", game.peds.isNotEmpty())

        val input = InputState(throttle = 1f, steer = 0.25f)
        repeat(120) {
            game.update(1f / 30f, input)
            assertFalse("Player X must stay finite", game.px.isNaN() || game.px.isInfinite())
            assertFalse("Player Z must stay finite", game.pz.isNaN() || game.pz.isInfinite())
            assertFalse("Camera Y must stay finite", game.camY.isNaN() || game.camY.isInfinite())
        }
        assertTrue("Vehicle should move under throttle", game.distanceDriven > 0f)
    }

    @Test
    fun loadsRealHumanMeshAndBuildsProceduralLibraries() {
        val mapBytes = resolveAsset("map.ppmap").readBytes()
        val game = Game()
        assertTrue(game.init(mapBytes))

        val meshBytes = resolveAsset("human_real.ppmesh").readBytes()
        val rig = CharacterRig()
        rig.build()
        assertTrue("Should parse human_real.ppmesh", rig.loadRealMesh(meshBytes))
        assertTrue("Rig should report real mesh loaded", rig.hasRealMesh())

        val playerMesh = com.phnompenh.drive.engine.MeshData()
        rig.emitPosedMesh(
            playerMesh,
            com.phnompenh.drive.engine.MeshLODLevel.LOD0,
            com.phnompenh.drive.engine.CharAnimState.IDLE,
            0f,
            com.phnompenh.drive.engine.M4.identity(),
            variantId = 0,
            preferArticulated = true
        )
        playerMesh.computeBounds()
        assertFalse("Articulated hero mesh must not be empty", playerMesh.empty())
        assertTrue("Hero height should be realistic human stature", playerMesh.boundsMax.y > 1.55f && playerMesh.boundsMax.y < 1.95f)
        for (i in 0 until playerMesh.vertCount * 15) {
            assertFalse("Character vertex floats must be finite", playerMesh.verts[i].isNaN() || playerMesh.verts[i].isInfinite())
        }

        val pedMesh = com.phnompenh.drive.engine.MeshData()
        rig.emitPosedMesh(
            pedMesh,
            com.phnompenh.drive.engine.MeshLODLevel.LOD1,
            com.phnompenh.drive.engine.CharAnimState.WALK,
            1.2f,
            com.phnompenh.drive.engine.M4.identity(),
            variantId = 5,
            preferArticulated = true
        )
        assertFalse("Articulated pedestrian mesh must not be empty", pedMesh.empty())

        val vehicles = VehicleMeshLibrary().apply { buildAll() }
        assertTrue("Should build 14 vehicle archetypes", vehicles.count() >= 14)
        val tuktuk = vehicles.get(com.phnompenh.drive.engine.VehicleModel.TUKTUK)
        assertTrue("Tuk-Tuk must have 3 wheels", tuktuk.wheels.size == 3)
        assertFalse("Tuk-Tuk LOD0 body must not be empty", tuktuk.body.lods[0].empty())

        val landmarks = LandmarkLibrary().apply { buildAll(game) }
        assertTrue("Should build 30+ Phnom Penh landmarks & skyline towers", landmarks.instances.size >= 30)
        val monument = landmarks.instances.first().lodGroup.lods[0]
        assertTrue("Independence Monument should stand tall (~28-35m)", monument.boundsMax.y > 26f)
        val tallest = landmarks.instances.maxOf { it.lodGroup.lods[0].boundsMax.y }
        assertTrue("Phnom Penh skyline should include 200m+ towers (The Peak / Morgan Tower)", tallest > 200f)

        val env = EnvironmentMeshLibrary().apply { buildAll() }
        assertTrue("Should build environmental props", env.getProp(PropKind.TREE).lods[0].indices.isNotEmpty())
        assertTrue("Should build palm tree props", env.getProp(PropKind.PALM_TREE).lods[0].indices.isNotEmpty())

        val roadPt = FloatArray(3)
        assertTrue("Preah Norodom Blvd should resolve near (15, 88)", game.map.nearestRoadPoint(15f, 88f, 40f, roadPt))
        assertTrue("Spawn point must be on drivable asphalt", game.map.isOnRoad(roadPt[0], roadPt[1], 0f))

        val roadsVec = com.phnompenh.drive.gl.WorldGeometryBuilder.buildRoadVertices(game)
        assertTrue("Road geometry should build non-empty vertices", roadsVec.vertCount8 > 10_000)
        assertTrue("Road vertex buffer must stay compact (< 7.5M floats) to avoid mobile OOM", roadsVec.size < 7_500_000)
        roadsVec.clearAndRelease()
    }

    @Test
    fun buildsAllMapBuildingChunksCleanly() {
        val mapBytes = resolveAsset("map.ppmap").readBytes()
        val game = Game()
        assertTrue(game.init(mapBytes))

        val grid = game.map.grid
        assertFalse("Spatial grid must not be empty", grid.empty)

        val scratch = com.phnompenh.drive.gl.FloatVec(16384)
        var totalBuildingsBuilt = 0
        var maxChunkFloats = 0

        for (cz in 0 until grid.cellsZ) {
            for (cx in 0 until grid.cellsX) {
                scratch.clear()
                val count = com.phnompenh.drive.gl.WorldGeometryBuilder.buildChunkVertices(game.map, cx, cz, scratch)
                totalBuildingsBuilt += count
                if (scratch.size > maxChunkFloats) maxChunkFloats = scratch.size
                assertTrue("Chunk float size must remain multiple of 8", scratch.size % 8 == 0)
                for (i in 0 until scratch.size) {
                    val v = scratch.data[i]
                    assertFalse("Chunk vertex float must be finite at ($cx,$cz)", v.isNaN() || v.isInfinite())
                }
            }
        }
        scratch.clearAndRelease()

        assertTrue("Expected > 10,000 buildings built across Phnom Penh grid, got $totalBuildingsBuilt", totalBuildingsBuilt > 10_000)
        assertTrue("Single chunk must remain well under 2 MB cap, got $maxChunkFloats floats", maxChunkFloats < 1_000_000)
    }

    @Test
    fun routesBetweenRealPhnomPenhLocationsAndAutoWalks() {
        val mapBytes = resolveAsset("map.ppmap").readBytes()
        val game = Game()
        assertTrue(game.init(mapBytes))

        val catalog = com.phnompenh.drive.engine.PlaceCatalog.buildFromMap(game.map)
        assertTrue("Catalog should expose >= 100 real Phnom Penh landmarks, buildings, and streets", catalog.size >= 100)

        val khmerResults = com.phnompenh.drive.engine.PlaceCatalog.search(catalog, "វត្តភ្នំ")
        assertTrue("Khmer search for Wat Phnom should match", khmerResults.isNotEmpty())

        val royalResults = com.phnompenh.drive.engine.PlaceCatalog.search(catalog, "Royal Palace")
        assertTrue("English search for Royal Palace should match", royalResults.isNotEmpty())

        val origin = com.phnompenh.drive.engine.PlaceCatalog.search(catalog, "Independence Monument").first()
        val dest = royalResults.first()
        val route = game.roadGraph.findRoute(
            startX = origin.wx,
            startZ = origin.wz,
            endX = dest.wx,
            endZ = dest.wz,
            originName = origin.name,
            destName = dest.name,
            mode = com.phnompenh.drive.engine.TravelMode.WALKING
        )
        assertTrue(
            "Route should contain multiple street waypoints (got ${route.waypointsX.size}, source=${route.sourceLabel}, dist=${route.totalMeters})",
            route.waypointsX.size >= 4
        )
        assertTrue("Route distance between Independence Monument and Royal Palace should be > 400m", route.totalMeters > 400f)
        assertTrue("Route should generate turn-by-turn steps", route.steps.isNotEmpty())

        val decoded = com.phnompenh.drive.engine.GoogleMapsApiClient.decodePolyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@")
        assertTrue("Google polyline decoder should decode 3 sample coordinates", decoded.size == 3)
        assertTrue("Decoded latitude should match sample point", kotlin.math.abs(decoded[0].first - 38.5) < 0.001)
        assertTrue("Decoded longitude should match sample point", kotlin.math.abs(decoded[0].second - (-120.2)) < 0.001)

        game.applyRoute(route, teleportToStart = true, startAutoWalk = true)
        assertTrue("Applying walking route should activate autoWalkEnabled", game.autoWalkEnabled)
        assertTrue("Applying WALKING route should put player on foot", game.onFoot)
        val startRemaining = game.remainingRouteMeters()
        repeat(90) {
            game.update(1f / 30f, InputState())
        }
        assertTrue("Auto-walk should move player along the route toward destination", game.remainingRouteMeters() < startRemaining - 3f)
    }

    @Test
    fun roamsCityWideAcrossIntersectionsAndMergesLiveBuildings() {
        val mapBytes = resolveAsset("map.ppmap").readBytes()
        val game = Game()
        assertTrue(game.init(mapBytes))

        // Verify optimized smooth entity counts
        assertTrue("Traffic count should be optimized (<= 65), got ${game.traffic.size}", game.traffic.size in 30..65)
        assertTrue("Pedestrian count should be optimized (<= 110), got ${game.peds.size}", game.peds.size in 50..110)

        // Track distinct road indices visited by traffic cars and pedestrians over 25 seconds
        val trafficVisited = Array(game.traffic.size) { HashSet<Int>() }
        val pedVisited = Array(game.peds.size) { HashSet<Int>() }
        for (i in game.traffic.indices) trafficVisited[i].add(game.traffic[i].road)
        for (i in game.peds.indices) pedVisited[i].add(game.peds[i].road)

        repeat(500) {
            game.update(0.05f, InputState())
            for (i in game.traffic.indices) trafficVisited[i].add(game.traffic[i].road)
            for (i in game.peds.indices) pedVisited[i].add(game.peds[i].road)
        }

        val multiRoadCars = trafficVisited.count { it.size > 1 }
        val multiRoadPeds = pedVisited.count { it.size > 1 }
        assertTrue("Traffic vehicles must turn across city intersections (got $multiRoadCars switching roads)", multiRoadCars >= 6)
        assertTrue("Pedestrians must cross intersections onto connected streets (got $multiRoadPeds switching roads)", multiRoadPeds >= 3)

        // Verify live Overpass/OSM footprint injection merges and deduplicates cleanly
        val beforeCount = game.map.buildings.size
        val sampleLat = game.map.lat0 + 0.0042
        val sampleLon = game.map.lon0 + 0.0045
        val footprint = com.phnompenh.drive.engine.LiveBuildingFootprint(
            name = "Live Test Villa",
            kind = com.phnompenh.drive.engine.BuildingKind.RESIDENTIAL,
            levels = 3,
            height = 10.5f,
            latPts = doubleArrayOf(sampleLat, sampleLat, sampleLat + 0.00018, sampleLat + 0.00018),
            lonPts = doubleArrayOf(sampleLon, sampleLon + 0.00020, sampleLon + 0.00020, sampleLon)
        )
        val added = game.map.mergeLiveBuildings(listOf(footprint, footprint))
        assertTrue("Should add new building once and deduplicate duplicate footprint (added=$added)", added == 1)
        assertTrue("Building list should grow by 1", game.map.buildings.size == beforeCount + 1)
    }
}
