package com.phnompenh.drive.gl

import android.content.Context
import android.opengl.GLES30
import android.opengl.GLSurfaceView
import android.util.Log
import android.view.MotionEvent
import com.phnompenh.drive.engine.ActiveRoute
import com.phnompenh.drive.engine.CharacterRig
import com.phnompenh.drive.engine.CharAnimState
import com.phnompenh.drive.engine.EnvironmentMeshLibrary
import com.phnompenh.drive.engine.Game
import com.phnompenh.drive.engine.InputState
import com.phnompenh.drive.engine.LandmarkLibrary
import com.phnompenh.drive.engine.LiveBuildingFootprint
import com.phnompenh.drive.engine.M4
import com.phnompenh.drive.engine.MapData
import com.phnompenh.drive.engine.MeshData
import com.phnompenh.drive.engine.MeshLODLevel
import com.phnompenh.drive.engine.PlaceCatalog
import com.phnompenh.drive.engine.PlaceEntry
import com.phnompenh.drive.engine.PropInstance
import com.phnompenh.drive.engine.PropKind
import com.phnompenh.drive.engine.TravelMode
import com.phnompenh.drive.engine.V3
import com.phnompenh.drive.engine.VehicleBodyArch
import com.phnompenh.drive.engine.VehicleMeshLibrary
import com.phnompenh.drive.engine.VehicleModel
import com.phnompenh.drive.engine.clampf
import com.phnompenh.drive.engine.generateProceduralPbrMaps
import com.phnompenh.drive.engine.getVehicleVariant
import com.phnompenh.drive.engine.normalize
import com.phnompenh.drive.engine.removeLandmarkOverlappingBuildings
import com.phnompenh.drive.engine.v3
import java.nio.ByteBuffer
import java.nio.ByteOrder
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

private const val FOG_DENSITY = 0.00075f
private const val VIEW_DISTANCE = 540.0f
private const val VERTEX_PBR_BYTES = 60

private class GpuMesh(
    var vbo: Int = 0,
    var ibo: Int = 0,
    var indexCount: Int = 0
)

private class VehicleGpuLODs {
    val body = Array(MeshLODLevel.LOD_COUNT) { GpuMesh() }
    val wheel = Array(MeshLODLevel.LOD_COUNT) { GpuMesh() }
}

class DriveInputController {
    private val lock = Any()
    private var steer = 0f
    private var moveY = 0f
    private var gas = false
    private var brake = false
    private var enterExit = false

    private var mapPanning = false
    private var mapPanLastX = 0f
    private var mapPanLastY = 0f

    var viewWidth: Int = 1
    var viewHeight: Int = 1

    // Map bounds updated after map load
    @Volatile var mapMinX = -4500f
    @Volatile var mapMaxX = 4500f
    @Volatile var mapMinZ = -4500f
    @Volatile var mapMaxZ = 4500f

    // Player snapshot mirrored from simulation for UI hit testing
    @Volatile var simOnFoot = true
    @Volatile var simNearVehicle = false
    @Volatile var simPx = 0f
    @Volatile var simPz = 0f

    var fullMap = false
        private set
    var fullMapCenterX = 0f
        private set
    var fullMapCenterZ = 0f
        private set
    var fullMapRange = 1600f
        private set
    var onFullMapChanged: ((Boolean) -> Unit)? = null

    fun closeFullMap() {
        val changed = synchronized(lock) {
            if (fullMap) {
                fullMap = false
                mapPanning = false
                true
            } else {
                false
            }
        }
        if (changed) onFullMapChanged?.invoke(false)
    }

    fun onLostFocus() {
        synchronized(lock) {
            gas = false
            brake = false
            steer = 0f
            moveY = 0f
        }
    }

    fun consumeInto(outInput: InputState, outHud: HudState) {
        synchronized(lock) {
            outInput.steer = steer
            outInput.moveY = moveY
            outInput.throttle = if (gas) 1f else 0f
            outInput.brake = if (brake) 1f else 0f
            outInput.jump = brake
            outInput.handbrake = false
            outInput.enterExit = enterExit
            enterExit = false

            outHud.gasHeld = gas
            outHud.brakeHeld = brake
            outHud.fullMap = fullMap
            outHud.fullMapCenterX = fullMapCenterX
            outHud.fullMapCenterZ = fullMapCenterZ
            outHud.fullMapRange = fullMapRange
        }
    }

    fun handleTouchEvent(event: MotionEvent): Boolean {
        val w = viewWidth.toFloat()
        val h = viewHeight.toFloat()
        if (w <= 0f || h <= 0f) return true
        val masked = event.actionMasked
        val index = event.actionIndex
        val count = event.pointerCount
        val ax = w / h
        val isDown = masked == MotionEvent.ACTION_DOWN || masked == MotionEvent.ACTION_POINTER_DOWN

        synchronized(lock) {
            if (fullMap) {
                steer = 0f
                moveY = 0f
                gas = false
                brake = false
                if (count > 0) {
                    val sx = event.getX(0)
                    val sy = event.getY(0)
                    val hx = (2f * sx / w - 1f) * ax
                    val hy = 1f - 2f * sy / h
                    if (isDown) {
                        if (hx > ax - 0.28f && hy > 0.74f) {
                            fullMap = false
                            mapPanning = false
                            onFullMapChanged?.invoke(false)
                            return true
                        }
                        if (hypot(hx - (ax - 0.14f), hy - (-0.48f)) < 0.13f) {
                            fullMapRange = max(350f, fullMapRange * 0.68f)
                            return true
                        }
                        if (hypot(hx - (ax - 0.14f), hy - (-0.74f)) < 0.13f) {
                            fullMapRange = min(3500f, fullMapRange * 1.45f)
                            return true
                        }
                        if (hx < -ax + 0.42f && hy < -0.60f) {
                            fullMapCenterX = simPx
                            fullMapCenterZ = simPz
                            return true
                        }
                        mapPanning = true
                        mapPanLastX = sx
                        mapPanLastY = sy
                    } else if (masked == MotionEvent.ACTION_MOVE && mapPanning) {
                        val dx = sx - mapPanLastX
                        val dy = sy - mapPanLastY
                        mapPanLastX = sx
                        mapPanLastY = sy
                        val mPerPx = (2f * fullMapRange) / h
                        fullMapCenterX = clampf(fullMapCenterX - dx * mPerPx, mapMinX, mapMaxX)
                        fullMapCenterZ = clampf(fullMapCenterZ - dy * mPerPx, mapMinZ, mapMaxZ)
                    } else if (masked == MotionEvent.ACTION_UP || masked == MotionEvent.ACTION_CANCEL) {
                        mapPanning = false
                    }
                }
                return true
            }

            if (isDown && index in 0 until count) {
                val sx = event.getX(index)
                val sy = event.getY(index)
                val mmPixels = min(w, h) * 0.28f
                val mmCx = 0.035f * w + mmPixels * 0.5f
                val mmCy = 0.045f * h + mmPixels * 0.5f
                if (hypot(sx - mmCx, sy - mmCy) <= mmPixels * 0.54f) {
                    steer = 0f
                    moveY = 0f
                    gas = false
                    brake = false
                    onFullMapChanged?.invoke(true)
                    return true
                }
            }

            var newSteer = 0f
            var newMoveY = 0f
            var newGas = false
            var newBrake = false
            val onFoot = simOnFoot
            val canCar = simNearVehicle
            val joyX = -ax + 0.34f; val joyY = -0.58f
            val leftSteerX = -ax + 0.23f; val rightSteerX = -ax + 0.58f; val steerY = -0.60f
            val gasX = if (onFoot) ax - 0.25f else ax - 0.23f
            val gasY = if (onFoot) -0.60f else -0.58f
            val brkX = if (onFoot) ax - 0.60f else ax - 0.59f
            val brkY = if (onFoot) -0.68f else -0.64f
            val carX = if (onFoot) ax - 0.42f else ax - 0.40f
            val carY = if (onFoot) -0.30f else -0.26f

            for (i in 0 until count) {
                if (masked == MotionEvent.ACTION_POINTER_UP && i == index) continue
                val sx = event.getX(i)
                val sy = event.getY(i)
                val hx = (2f * sx / w - 1f) * ax
                val hy = 1f - 2f * sy / h

                if (hx < 0f) {
                    if (onFoot) {
                        newSteer = clampf((hx - joyX) / 0.22f, -1f, 1f)
                        newMoveY = clampf((hy - joyY) / 0.22f, -1f, 1f)
                    } else {
                        val dL = hypot(hx - leftSteerX, hy - steerY)
                        val dR = hypot(hx - rightSteerX, hy - steerY)
                        if (dL < 0.22f) newSteer = -1f
                        else if (dR < 0.22f) newSteer = 1f
                    }
                } else {
                    val dCar = hypot(hx - carX, hy - carY)
                    val dGas = hypot(hx - gasX, hy - gasY)
                    val dBrk = hypot(hx - brkX, hy - brkY)
                    if (canCar && isDown && i == index && dCar < 0.20f) {
                        enterExit = true
                    } else if (dGas < 0.28f) {
                        newGas = true
                    } else if (dBrk < 0.24f) {
                        newBrake = true
                    }
                }
            }

            if (masked == MotionEvent.ACTION_UP || masked == MotionEvent.ACTION_CANCEL) {
                newSteer = 0f
                newMoveY = 0f
                newGas = false
                newBrake = false
            }
            steer = newSteer
            moveY = newMoveY
            gas = newGas
            brake = newBrake
        }
        return true
    }
}

data class NavSnapshot(
    val lat: Double = 11.5564,
    val lon: Double = 104.9282,
    val wx: Float = 0f,
    val wz: Float = 0f,
    val headingRad: Float = 0f,
    val onFoot: Boolean = true,
    val currentStreet: String = "",
    val hasRoute: Boolean = false,
    val originName: String = "",
    val destName: String = "",
    val nextInstruction: String = "",
    val remainingMeters: Float = 0f,
    val totalMeters: Float = 0f,
    val autoWalk: Boolean = false,
    val arrived: Boolean = false,
    val mode: TravelMode = TravelMode.WALKING,
    val routeSource: String = ""
)

class PhnomPenhRenderer(
    private val context: Context,
    val inputController: DriveInputController,
    private val onReadyChanged: (ready: Boolean, error: String?) -> Unit,
    private val onRadioChanged: (active: Boolean) -> Unit,
    private val onNavSnapshot: (NavSnapshot) -> Unit = {}
) : GLSurfaceView.Renderer {

    companion object {
        private const val TAG = "PPDriveRenderer"
    }

    private val game = Game()
    private val inputState = InputState()
    private val hudState = HudState()
    private val upload = DirectUploadScratch()

    private var width = 1
    private var height = 1
    private var frame = 0L
    private var startNs = 0L
    private var lastNs = 0L
    private var ready = false
    private var failed = false
    private var initStep = 0
    private var radioActive = false

    // Shaders & uniforms
    private var texProg = 0; private var groundProg = 0; private var waterProg = 0
    private var hudProg = 0; private var skyProg = 0; private var pbrProg = 0; private var shadowProg = 0
    private var shadowFbo = 0; private var shadowDepthTex = 0

    private var uTexMvp = -1; private var uTexTex = -1; private var uTexCam = -1
    private var uTexFog = -1; private var uTexFogColor = -1; private var uTexAlpha = -1
    private var uTexDay = -1; private var uTexNight = -1; private var uTexLightVP = -1
    private var uTexShadowTex = -1; private var uTexAsphalt = -1; private var uTexAsphaltNorm = -1
    private var uTexSurfTex = -1

    private var uGroundMvp = -1; private var uGroundCam = -1; private var uGroundFog = -1
    private var uGroundFogColor = -1; private var uGroundGrass = -1

    private var uWaterMvp = -1; private var uWaterCam = -1; private var uWaterTime = -1
    private var uWaterFog = -1; private var uWaterFogColor = -1; private var uWaterPlayer = -1

    private var uHudMvp = -1; private var uHudClip = -1
    private var uSkySun = -1; private var uSkyAspect = -1; private var uSkyNight = -1

    private var uPbrMvp = -1; private var uPbrModel = -1; private var uPbrLightVP = -1
    private var uPbrCam = -1; private var uPbrSun = -1; private var uPbrDay = -1
    private var uPbrFogColor = -1; private var uPbrFog = -1; private var uPbrNight = -1
    private var uPbrNormTex = -1; private var uPbrSurfTex = -1; private var uPbrShadowTex = -1
    private var uPbrPaint = -1; private var uPbrUsePaint = -1
    private var uPbrAlbedoTex = -1; private var uPbrAlbedoMode = -1
    private var uShadMvp = -1

    // Textures
    private var facadeTex = 0; private var carTex = 0; private var treeTex = 0; private var actorTex = 0
    private var asphaltTex = 0; private var asphaltNormTex = 0; private var grassTex = 0
    private var foliageTex = 0; private var monumentTex = 0; private var glassFacadeTex = 0
    private var humanTex = 0; private var humanPackTex = 0; private var vehPackTex = 0
    private var pbrNormTex = 0; private var pbrSurfTex = 0

    // Buffers
    private var roadVbo = 0; private var waterVbo = 0; private var groundVbo = 0; private var fullVbo = 0
    private var hudVbo = 0; private var minimapVbo = 0; private var routeVbo = 0
    private var charVbo = 0; private var charIbo = 0
    private var roadVerts = 0; private var waterVerts = 0; private var minimapVerts = 0; private var routeVerts = 0
    private var builtRouteRev = -1
    private var lastNavEmitNs = 0L
    @Volatile private var cachedPlaces: List<PlaceEntry>? = null

    private val chunks = HashMap<Long, ChunkGpu>()
    private val cellRangeTmp = IntArray(4)

    // 3D Libraries & GPU meshes
    private val vehLib = VehicleMeshLibrary()
    private val charRig = CharacterRig()
    private val landmarkLib = LandmarkLibrary()
    private val envLib = EnvironmentMeshLibrary()

    private val vehGpu = ArrayList<VehicleGpuLODs>()
    private val vehPackGpu = ArrayList<Array<GpuMesh>>()
    private val propGpu = Array(PropKind.COUNT) { Array(MeshLODLevel.LOD_COUNT) { GpuMesh() } }
    private val airplaneGpu = Array(MeshLODLevel.LOD_COUNT) { GpuMesh() }
    private val landmarkGpu = ArrayList<Array<GpuMesh>>()
    private val powerLinesGpu = GpuMesh()
    private val bridgesGpu = GpuMesh()
    private var envPopulated = false
    private val propInstances = ArrayList<PropInstance>()

    // Per-frame scratch buffers
    private val hudVerts = FloatVec(8192)
    private val charBatch = MeshData()
    private val tmpXZ = FloatArray(2)
    private val bgQuadBuf = ByteBuffer.allocateDirect(6 * 6 * 4).order(ByteOrder.nativeOrder())
    private val bgDiscBuf = ByteBuffer.allocateDirect(36 * 3 * 6 * 4).order(ByteOrder.nativeOrder())

    private fun aspect(): Float = if (height > 0) width.toFloat() / height.toFloat() else 1f

    fun isWorldReady(): Boolean = ready

    fun getMapDataOrNull(): MapData? = if (ready) game.map else null

    fun getPlacesCatalog(): List<PlaceEntry> {
        cachedPlaces?.let { return it }
        if (!ready) return emptyList()
        val built = PlaceCatalog.buildFromMap(game.map)
        cachedPlaces = built
        return built
    }

    fun findOfflineRoute(
        originLat: Double,
        originLon: Double,
        destLat: Double,
        destLon: Double,
        originName: String,
        destName: String,
        mode: TravelMode
    ): ActiveRoute {
        val xz0 = FloatArray(2)
        val xz1 = FloatArray(2)
        game.map.worldFromLatLon(originLat, originLon, xz0)
        game.map.worldFromLatLon(destLat, destLon, xz1)
        return game.roadGraph.findRoute(xz0[0], xz0[1], xz1[0], xz1[1], originName, destName, mode)
    }

    fun applyRoute(route: ActiveRoute, teleportToStart: Boolean, autoWalk: Boolean) {
        game.postAction {
            game.applyRoute(route, teleportToStart, autoWalk)
            emitNavSnapshot(force = true)
        }
    }

    fun teleportTo(lat: Double, lon: Double, onFoot: Boolean) {
        game.postAction {
            game.teleportToLatLon(lat, lon, preferOnFoot = onFoot)
            emitNavSnapshot(force = true)
        }
    }

    fun setAutoWalk(enabled: Boolean) {
        game.postAction {
            if (game.activeRoute != null && !game.routeArrived) {
                game.autoWalkEnabled = enabled
                emitNavSnapshot(force = true)
            }
        }
    }

    fun setTravelMode(walking: Boolean) {
        game.postAction {
            if (walking && !game.onFoot) {
                game.carX = game.px
                game.carZ = game.pz
                game.carHeading = game.heading
                game.px -= cos(game.carHeading) * 2.2f
                game.pz += sin(game.carHeading) * 2.2f
                game.speed = 0f
                game.onFoot = true
            } else if (!walking && game.onFoot) {
                game.px = game.carX
                game.pz = game.carZ
                game.heading = game.carHeading
                game.speed = 0f
                game.onFoot = false
            }
            emitNavSnapshot(force = true)
        }
    }

    fun clearRoute() {
        game.postAction {
            game.clearRoute()
            emitNavSnapshot(force = true)
        }
    }

    fun getCurrentRoute(): ActiveRoute? = game.activeRoute

    fun injectLiveBuildings(
        footprints: List<LiveBuildingFootprint>,
        onComplete: ((Int) -> Unit)? = null
    ) {
        if (footprints.isEmpty()) {
            onComplete?.invoke(0)
            return
        }
        game.postAction {
            val added = game.map.mergeLiveBuildings(footprints)
            if (added > 0) {
                cachedPlaces = null
                val ids = IntArray(1)
                for (entry in chunks.values) {
                    if (entry.vbo != 0) {
                        ids[0] = entry.vbo
                        GLES30.glDeleteBuffers(1, ids, 0)
                    }
                }
                chunks.clear()
            }
            onComplete?.invoke(added)
        }
    }

    private fun emitNavSnapshot(force: Boolean = false) {
        if (!ready) return
        val now = System.nanoTime()
        if (!force && now - lastNavEmitNs < 220_000_000L) return
        lastNavEmitNs = now
        val (lat, lon) = game.map.latLonFromWorld(game.px, game.pz)
        val route = game.activeRoute
        val step = game.currentRouteStep()
        onNavSnapshot(
            NavSnapshot(
                lat = lat,
                lon = lon,
                wx = game.px,
                wz = game.pz,
                headingRad = game.heading,
                onFoot = game.onFoot,
                currentStreet = game.currentStreetName,
                hasRoute = route != null,
                originName = route?.originName.orEmpty(),
                destName = route?.destName.orEmpty(),
                nextInstruction = step?.instruction.orEmpty(),
                remainingMeters = game.remainingRouteMeters(),
                totalMeters = route?.totalMeters ?: 0f,
                autoWalk = game.autoWalkEnabled,
                arrived = game.routeArrived,
                mode = route?.mode ?: if (game.onFoot) TravelMode.WALKING else TravelMode.DRIVING,
                routeSource = route?.sourceLabel.orEmpty()
            )
        )
    }

    private fun readAssetOrNull(path: String): ByteArray? = try {
        context.assets.open(path).use { it.readBytes() }
    } catch (_: Exception) {
        null
    }

    private fun loadTextureAsset(path: String, repeat: Boolean = false): Int {
        val bytes = readAssetOrNull(path) ?: return 0
        return TextureLoader.loadTextureFromBytes(bytes, repeat)
    }

    private fun deleteGpuMesh(m: GpuMesh) {
        val ids = IntArray(1)
        if (m.vbo != 0) {
            ids[0] = m.vbo
            GLES30.glDeleteBuffers(1, ids, 0)
            m.vbo = 0
        }
        if (m.ibo != 0) {
            ids[0] = m.ibo
            GLES30.glDeleteBuffers(1, ids, 0)
            m.ibo = 0
        }
        m.indexCount = 0
    }

    private fun uploadGpuMesh(src: MeshData, out: GpuMesh) {
        deleteGpuMesh(out)
        if (src.empty()) return
        val ids = IntArray(2)
        GLES30.glGenBuffers(2, ids, 0)
        out.vbo = ids[0]
        out.ibo = ids[1]
        if (out.vbo == 0 || out.ibo == 0) {
            deleteGpuMesh(out)
            return
        }

        val vFloatCount = src.vertCount * 15
        upload.uploadExistingVbo(out.vbo, src.verts, vFloatCount, GLES30.GL_STATIC_DRAW)
        upload.uploadExistingIbo(out.ibo, src.indices, src.idxCount, GLES30.GL_STATIC_DRAW)
        out.indexCount = src.idxCount
    }

    override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
        ready = false
        failed = false
        initStep = 0
        shadowFbo = 0
        shadowDepthTex = 0
        roadVbo = 0
        waterVbo = 0
        groundVbo = 0
        fullVbo = 0
        hudVbo = 0
        minimapVbo = 0
        routeVbo = 0
        charVbo = 0
        charIbo = 0
        roadVerts = 0
        waterVerts = 0
        minimapVerts = 0
        routeVerts = 0
        builtRouteRev = -1
        chunks.clear()
        envPopulated = false
        propInstances.clear()
        vehGpu.clear()
        vehPackGpu.clear()
        landmarkGpu.clear()
        powerLinesGpu.vbo = 0; powerLinesGpu.ibo = 0; powerLinesGpu.indexCount = 0
        bridgesGpu.vbo = 0; bridgesGpu.ibo = 0; bridgesGpu.indexCount = 0
        for (p in propGpu.indices) {
            for (l in propGpu[p].indices) {
                propGpu[p][l].vbo = 0; propGpu[p][l].ibo = 0; propGpu[p][l].indexCount = 0
            }
        }
        for (l in airplaneGpu.indices) {
            airplaneGpu[l].vbo = 0; airplaneGpu[l].ibo = 0; airplaneGpu[l].indexCount = 0
        }
        val glVersion = GLES30.glGetString(GLES30.GL_VERSION) ?: "unknown"
        val glRenderer = GLES30.glGetString(GLES30.GL_RENDERER) ?: "unknown"
        Log.i(TAG, "OpenGL surface created. version=$glVersion renderer=$glRenderer")
        GLES30.glClearColor(0.08f, 0.11f, 0.16f, 1f)
    }

    private fun initGameAndGl(): Boolean {
        val mapBytes = readAssetOrNull("map.ppmap")
        if (mapBytes == null) {
            onReadyChanged(false, "Cannot read assets/map.ppmap")
            return false
        }
        if (!game.init(mapBytes)) {
            onReadyChanged(false, "Map load failed: ${game.map.lastError}")
            return false
        }
        removeLandmarkOverlappingBuildings(game, game.map)
        val spawnRoad = FloatArray(3)
        val hasRoad = game.map.nearestRoadPoint(15f, 88f, 40f, spawnRoad)
        val sx = if (hasRoad) spawnRoad[0] else 16f
        val sz = if (hasRoad) spawnRoad[1] else 88f
        val lookMon = kotlin.math.atan2(-sx, -sz)
        val fwdX = sin(lookMon); val fwdZ = cos(lookMon)
        val rightX = -cos(lookMon); val rightZ = sin(lookMon)
        game.resetPlayer(sx, sz, lookMon)
        game.model = VehicleModel.TUKTUK
        game.onFoot = true
        // Place hero slightly left on Norodom Blvd and Tuk-Tuk parked neatly on the right curb facing the Monument
        game.px = sx - rightX * 1.15f
        game.pz = sz - rightZ * 1.15f
        game.carX = game.px + rightX * 2.65f + fwdX * 1.10f
        game.carZ = game.pz + rightZ * 2.65f + fwdZ * 1.10f
        game.carHeading = lookMon
        game.camYaw = lookMon
        game.camX = game.px - fwdX * 3.85f + rightX * 0.48f
        game.camZ = game.pz - fwdZ * 3.85f + rightZ * 0.48f
        game.camY = 1.92f
        game.camFov = 0.82f
        game.traffic.removeAll {
            hypot(it.x - game.px, it.z - game.pz) < 12f || hypot(it.x - game.carX, it.z - game.carZ) < 10f
        }

        inputController.mapMinX = game.map.minX
        inputController.mapMaxX = game.map.maxX
        inputController.mapMinZ = game.map.minZ
        inputController.mapMaxZ = game.map.maxZ

        texProg = Shaders.linkStandardProgram(Shaders.TEX_VS, Shaders.TEX_FS)
        groundProg = Shaders.linkStandardProgram(Shaders.GROUND_VS, Shaders.GROUND_FS)
        waterProg = Shaders.linkStandardProgram(Shaders.WATER_VS, Shaders.WATER_FS)
        hudProg = Shaders.linkStandardProgram(Shaders.HUD_VS, Shaders.HUD_FS)
        skyProg = Shaders.linkStandardProgram(Shaders.SKY_VS, Shaders.SKY_FS)
        pbrProg = Shaders.linkPbrProgram()
        shadowProg = Shaders.linkStandardProgram(Shaders.SHADOW_VS, Shaders.SHADOW_FS)
        if (texProg == 0 || groundProg == 0 || waterProg == 0 || hudProg == 0 || skyProg == 0 || pbrProg == 0 || shadowProg == 0) {
            onReadyChanged(false, "OpenGL ES 3 shader initialization failed")
            return false
        }

        uTexMvp = GLES30.glGetUniformLocation(texProg, "uMVP")
        uTexTex = GLES30.glGetUniformLocation(texProg, "uTex")
        uTexCam = GLES30.glGetUniformLocation(texProg, "uCam")
        uTexFog = GLES30.glGetUniformLocation(texProg, "uFog")
        uTexFogColor = GLES30.glGetUniformLocation(texProg, "uFogColor")
        uTexAlpha = GLES30.glGetUniformLocation(texProg, "uAlphaTest")
        uTexDay = GLES30.glGetUniformLocation(texProg, "uDayColor")
        uTexNight = GLES30.glGetUniformLocation(texProg, "uNight")
        uTexLightVP = GLES30.glGetUniformLocation(texProg, "uLightVP")
        uTexShadowTex = GLES30.glGetUniformLocation(texProg, "uShadowTex")
        uTexAsphalt = GLES30.glGetUniformLocation(texProg, "uAsphaltTex")
        uTexAsphaltNorm = GLES30.glGetUniformLocation(texProg, "uAsphaltNorm")
        uTexSurfTex = GLES30.glGetUniformLocation(texProg, "uSurfTex")

        uGroundMvp = GLES30.glGetUniformLocation(groundProg, "uMVP")
        uGroundGrass = GLES30.glGetUniformLocation(groundProg, "uGrassTex")
        uGroundCam = GLES30.glGetUniformLocation(groundProg, "uCam")
        uGroundFog = GLES30.glGetUniformLocation(groundProg, "uFog")
        uGroundFogColor = GLES30.glGetUniformLocation(groundProg, "uFogColor")

        uWaterMvp = GLES30.glGetUniformLocation(waterProg, "uMVP")
        uWaterCam = GLES30.glGetUniformLocation(waterProg, "uCam")
        uWaterTime = GLES30.glGetUniformLocation(waterProg, "uTime")
        uWaterFog = GLES30.glGetUniformLocation(waterProg, "uFog")
        uWaterFogColor = GLES30.glGetUniformLocation(waterProg, "uFogColor")
        uWaterPlayer = GLES30.glGetUniformLocation(waterProg, "uPlayer")

        uHudMvp = GLES30.glGetUniformLocation(hudProg, "uMVP")
        uHudClip = GLES30.glGetUniformLocation(hudProg, "uClip")
        uSkySun = GLES30.glGetUniformLocation(skyProg, "uSunDir")
        uSkyAspect = GLES30.glGetUniformLocation(skyProg, "uAspect")
        uSkyNight = GLES30.glGetUniformLocation(skyProg, "uNight")

        uPbrMvp = GLES30.glGetUniformLocation(pbrProg, "uMVP")
        uPbrModel = GLES30.glGetUniformLocation(pbrProg, "uModel")
        uPbrCam = GLES30.glGetUniformLocation(pbrProg, "uCam")
        uPbrSun = GLES30.glGetUniformLocation(pbrProg, "uSunDir")
        uPbrDay = GLES30.glGetUniformLocation(pbrProg, "uDayColor")
        uPbrFogColor = GLES30.glGetUniformLocation(pbrProg, "uFogColor")
        uPbrFog = GLES30.glGetUniformLocation(pbrProg, "uFog")
        uPbrNight = GLES30.glGetUniformLocation(pbrProg, "uNight")
        uPbrLightVP = GLES30.glGetUniformLocation(pbrProg, "uLightVP")
        uPbrNormTex = GLES30.glGetUniformLocation(pbrProg, "uNormTex")
        uPbrSurfTex = GLES30.glGetUniformLocation(pbrProg, "uSurfTex")
        uPbrShadowTex = GLES30.glGetUniformLocation(pbrProg, "uShadowTex")
        uPbrPaint = GLES30.glGetUniformLocation(pbrProg, "uPaint")
        uPbrUsePaint = GLES30.glGetUniformLocation(pbrProg, "uUsePaint")
        uPbrAlbedoTex = GLES30.glGetUniformLocation(pbrProg, "uAlbedoTex")
        uPbrAlbedoMode = GLES30.glGetUniformLocation(pbrProg, "uAlbedoMode")
        uShadMvp = GLES30.glGetUniformLocation(shadowProg, "uMVP")

        facadeTex = loadTextureAsset("tex/facade_atlas.pptex")
        carTex = loadTextureAsset("tex/car_atlas.pptex")
        treeTex = loadTextureAsset("tex/tree.pptex")
        actorTex = loadTextureAsset("tex/actor_atlas.pptex")
        if (facadeTex == 0 || carTex == 0 || treeTex == 0 || actorTex == 0) {
            onReadyChanged(false, "Missing required atlas textures")
            return false
        }

        asphaltTex = loadTextureAsset("tex/asphalt_albedo.png", true)
        asphaltNormTex = loadTextureAsset("tex/asphalt_normal.png", true)
        grassTex = loadTextureAsset("tex/grass_albedo.png", true)
        foliageTex = loadTextureAsset("tex/foliage_albedo.png", true)
        monumentTex = loadTextureAsset("tex/monument_stone_albedo.png", true)
        glassFacadeTex = loadTextureAsset("tex/glass_facade_albedo.png", true)
        humanTex = loadTextureAsset("tex/human_diffuse.png", true)
        readAssetOrNull("human_real.ppmesh")?.let { charRig.loadRealMesh(it) }
        humanPackTex = loadTextureAsset("tex/human_pack_atlas.png", true)
        if (humanPackTex == 0) humanPackTex = actorTex
        readAssetOrNull("human_pack.pppack")?.let { charRig.loadRealPack(it) }
        vehPackTex = loadTextureAsset("tex/vehicle_pack_atlas.png", true)
        if (vehPackTex == 0) vehPackTex = carTex
        readAssetOrNull("vehicle_pack.pppack")?.let { loadVehiclePack(it) }

        val bufs = IntArray(6)
        GLES30.glGenBuffers(6, bufs, 0)
        groundVbo = bufs[0]
        fullVbo = bufs[1]
        hudVbo = bufs[2]
        minimapVbo = bufs[3]
        charVbo = bufs[4]
        charIbo = bufs[5]

        val pbrMaps = generateProceduralPbrMaps(256)
        pbrNormTex = TextureLoader.uploadRgbaBytes(pbrMaps.normalRGBA, pbrMaps.size, pbrMaps.size, true)
        pbrSurfTex = TextureLoader.uploadRgbaBytes(pbrMaps.surfaceRGBA, pbrMaps.size, pbrMaps.size, true)
        val pbrSurfOverride = loadTextureAsset("tex/pbr_surface.png", true)
        if (pbrSurfOverride != 0) pbrSurfTex = pbrSurfOverride

        setupShadowFbo()

        vehLib.buildAll()
        charRig.build()
        envLib.buildAll()
        uploadPbrLibraries()

        val groundQuad = floatArrayOf(
            -4500f, 0f, -4500f,
            4500f, 0f, -4500f,
            4500f, 0f, 4500f,
            -4500f, 0f, 4500f
        )
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, groundVbo)
        GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, groundQuad.size * 4, upload.asFloatBuffer(groundQuad, groundQuad.size), GLES30.GL_STATIC_DRAW)

        val fullQuad = floatArrayOf(-1f, -1f, 1f, -1f, 1f, 1f, -1f, 1f)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, fullVbo)
        GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, fullQuad.size * 4, upload.asFloatBuffer(fullQuad, fullQuad.size), GLES30.GL_STATIC_DRAW)

        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthFunc(GLES30.GL_LEQUAL)
        GLES30.glDisable(GLES30.GL_CULL_FACE)
        return true
    }

    private fun setupShadowFbo() {
        val texIds = IntArray(1)
        GLES30.glGenTextures(1, texIds, 0)
        shadowDepthTex = texIds[0]
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, shadowDepthTex)
        GLES30.glTexImage2D(
            GLES30.GL_TEXTURE_2D, 0, GLES30.GL_DEPTH_COMPONENT24, 1024, 1024, 0,
            GLES30.GL_DEPTH_COMPONENT, GLES30.GL_UNSIGNED_INT, null
        )
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MIN_FILTER, GLES30.GL_NEAREST)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_MAG_FILTER, GLES30.GL_NEAREST)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_S, GLES30.GL_CLAMP_TO_EDGE)
        GLES30.glTexParameteri(GLES30.GL_TEXTURE_2D, GLES30.GL_TEXTURE_WRAP_T, GLES30.GL_CLAMP_TO_EDGE)

        val fboIds = IntArray(1)
        GLES30.glGenFramebuffers(1, fboIds, 0)
        shadowFbo = fboIds[0]
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, shadowFbo)
        GLES30.glFramebufferTexture2D(GLES30.GL_FRAMEBUFFER, GLES30.GL_DEPTH_ATTACHMENT, GLES30.GL_TEXTURE_2D, shadowDepthTex, 0)
        val none = intArrayOf(GLES30.GL_NONE)
        GLES30.glDrawBuffers(1, none, 0)
        GLES30.glReadBuffer(GLES30.GL_NONE)
        if (GLES30.glCheckFramebufferStatus(GLES30.GL_FRAMEBUFFER) != GLES30.GL_FRAMEBUFFER_COMPLETE) {
            GLES30.glDeleteFramebuffers(1, fboIds, 0)
            shadowFbo = 0
        }
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0)
    }

    private fun loadVehiclePack(bytes: ByteArray) {
        if (bytes.size < 12) return
        val hdr = "PPPK0001"
        for (i in 0 until 8) {
            if (bytes[i] != hdr[i].code.toByte()) return
        }
        val bb = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
        var off = 8
        val cnt = bb.getInt(off); off += 4
        if (cnt <= 0 || cnt > 256) return
        for (m in 0 until cnt) {
            if (off + 4 > bytes.size) { vehPackGpu.clear(); return }
            val lc = bb.getInt(off); off += 4
            val arr = Array(3) { GpuMesh() }
            for (l in 0 until lc) {
                if (off + 8 > bytes.size) { vehPackGpu.clear(); return }
                val vc = bb.getInt(off); val ic = bb.getInt(off + 4); off += 8
                val vbytes = vc * 36
                val ibytes = ic * 2
                if (off + vbytes + ibytes > bytes.size) { vehPackGpu.clear(); return }
                if (l < 3) {
                    val md = MeshData()
                    for (i in 0 until vc) {
                        val base = off + i * 36
                        val px = bb.getFloat(base)
                        val py = bb.getFloat(base + 4)
                        val pz = bb.getFloat(base + 8)
                        val nx = bb.getFloat(base + 12)
                        val ny = bb.getFloat(base + 16)
                        val nz = bb.getFloat(base + 20)
                        val u = bb.getFloat(base + 24)
                        val v = bb.getFloat(base + 28)
                        val lowTire = py < 0.34f
                        md.addVertex(
                            px, py, pz, nx, ny, nz, u, v, 1f, 1f, 1f,
                            if (lowTire) 0.62f else 0.08f,
                            if (lowTire) 0.08f else 0.42f, 1f, 0f
                        )
                    }
                    for (i in 0 until ic) {
                        md.addIndex(bb.getShort(off + vbytes + i * 2).toInt() and 0xFFFF)
                    }
                    uploadGpuMesh(md, arr[l])
                }
                off += vbytes + ibytes
            }
            vehPackGpu.add(arr)
        }
    }

    private fun uploadPbrLibraries() {
        for (i in 0 until vehLib.count()) {
            val a = vehLib.getByArch(i)
            val gpu = VehicleGpuLODs()
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                uploadGpuMesh(a.body.lods[l], gpu.body[l])
                uploadGpuMesh(a.wheel.lods[l], gpu.wheel[l])
            }
            vehGpu.add(gpu)
        }
        for (p in 0 until PropKind.COUNT) {
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                uploadGpuMesh(envLib.getProp(p).lods[l], propGpu[p][l])
            }
        }
        for (l in 0 until MeshLODLevel.LOD_COUNT) {
            uploadGpuMesh(envLib.airplane.lods[l], airplaneGpu[l])
        }
    }

    override fun onSurfaceChanged(gl: GL10?, w: Int, h: Int) {
        width = max(1, w)
        height = max(1, h)
        inputController.viewWidth = width
        inputController.viewHeight = height
        GLES30.glViewport(0, 0, width, height)
    }

    override fun onDrawFrame(gl: GL10?) {
        if (failed) return
        when (initStep) {
            0 -> {
                GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)
                initStep = 1
                return
            }
            1 -> {
                val ok = try {
                    initGameAndGl()
                } catch (t: Throwable) {
                    Log.e(TAG, "initGameAndGl failed", t)
                    onReadyChanged(false, "INIT_ERROR: ${t.javaClass.simpleName}: ${t.message ?: "no message"}")
                    false
                }
                if (!ok) {
                    failed = true
                    initStep = -1
                    return
                }
                GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)
                initStep = 2
                return
            }
            2 -> {
                try {
                    if (roadVbo == 0) {
                        val sb = WorldGeometryBuilder.buildStaticGeometry(game, upload, minimapVbo)
                        roadVbo = sb.roadVbo
                        roadVerts = sb.roadVerts
                        waterVbo = sb.waterVbo
                        waterVerts = sb.waterVerts
                        minimapVbo = sb.minimapVbo
                        minimapVerts = sb.minimapVerts
                    }
                    ensureEnvironmentBuilt()
                    initStep = 3
                    ready = true
                    startNs = System.nanoTime()
                    lastNs = startNs
                    onReadyChanged(true, null)
                } catch (t: Throwable) {
                    Log.e(TAG, "Static world build failed", t)
                    failed = true
                    initStep = -1
                    onReadyChanged(false, "WORLD_BUILD_ERROR: ${t.javaClass.simpleName}: ${t.message ?: "no message"}")
                }
                GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)
                return
            }
        }
        if (!ready) return
        val nowNs = System.nanoTime()
        var dt = ((nowNs - lastNs) / 1e9).toFloat()
        lastNs = nowNs
        if (dt > 0.1f) dt = 0.1f
        if (dt < 0f) dt = 0f

        inputController.consumeInto(inputState, hudState)
        game.update(dt, inputState)
        hudState.steer = game.steerSmooth
        hudState.throttle = inputState.throttle
        hudState.brake = inputState.brake

        inputController.simOnFoot = game.onFoot
        inputController.simNearVehicle = game.nearVehicle(6f)
        inputController.simPx = game.px
        inputController.simPz = game.pz

        val wantRadio = !game.onFoot
        if (wantRadio != radioActive) {
            radioActive = wantRadio
            onRadioChanged(wantRadio)
        }

        emitNavSnapshot(force = false)
        val timeSeconds = ((nowNs - startNs) / 1e9).toFloat()
        drawScene(timeSeconds)
    }

    private fun drawScene(timeSeconds: Float) {
        if (width <= 0 || height <= 0) return
        frame++

        if (roadVbo == 0) {
            val sb = WorldGeometryBuilder.buildStaticGeometry(game, upload, minimapVbo)
            roadVbo = sb.roadVbo
            roadVerts = sb.roadVerts
            waterVbo = sb.waterVbo
            waterVerts = sb.waterVerts
            minimapVbo = sb.minimapVbo
            minimapVerts = sb.minimapVerts
        }

        GLES30.glViewport(0, 0, width, height)

        val tod = game.timeOfDay
        val sunAngle = (tod - 6f) / 12f * PI.toFloat()
        val sunH = sin(sunAngle)
        val day = clampf(sunH * 1.8f + 0.18f, 0f, 1f)
        val night = 1f - day
        val sunDir = V3(cos(sunAngle) * 0.75f, clampf(sunH, -1f, 1f), 0.35f)
        val dayColor = V3(0.10f + 0.98f * day, 0.12f + 0.94f * day, 0.22f + 0.66f * day)
        val fogColor = V3(0.07f + 0.55f * day, 0.09f + 0.72f * day, 0.17f + 0.83f * day)

        GLES30.glClearColor(fogColor.x, fogColor.y, fogColor.z, 1f)
        GLES30.glClear(GLES30.GL_COLOR_BUFFER_BIT or GLES30.GL_DEPTH_BUFFER_BIT)

        val ax = aspect()
        val proj = M4.perspective(game.camFov, ax, 0.4f, 1600f)
        val eye = V3(game.camX, game.camY, game.camZ)
        val atY = game.map.roadSurfaceY(game.px, game.pz) + (if (game.onFoot) 1.18f else 1.25f)
        val at = V3(game.px + sin(game.camYaw) * 9f, atY, game.pz + cos(game.camYaw) * 9f)
        val view = M4.lookAt(eye, at, V3(0f, 1f, 0f))
        val vp = proj * view
        val sunPos = v3(game.px, 0f, game.pz) + normalize(v3(sunDir.x, max(0.35f, sunDir.y), sunDir.z)) * 120f
        val lightView = M4.lookAt(sunPos, v3(game.px, 0f, game.pz), v3(0f, 1f, 0f))
        val lightProj = M4.ortho(-42f, 42f, -42f, 42f, 10f, 200f)
        val lightVP = lightProj * lightView

        ensureEnvironmentBuilt()
        buildCharacterBatch(timeSeconds)
        renderShadowPass(lightVP)

        // Sky
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glDepthMask(false)
        GLES30.glUseProgram(skyProg)
        GLES30.glUniform3f(uSkySun, sunDir.x, sunDir.y, sunDir.z)
        GLES30.glUniform1f(uSkyNight, night)
        GLES30.glUniform1f(uSkyAspect, ax)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, fullVbo)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 0, 0)
        GLES30.glDrawArrays(GLES30.GL_TRIANGLE_FAN, 0, 4)
        GLES30.glDisableVertexAttribArray(0)
        GLES30.glDepthMask(true)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)

        // Ground
        GLES30.glUseProgram(groundProg)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, if (grassTex != 0) grassTex else facadeTex)
        GLES30.glUniform1i(uGroundGrass, 0)
        GLES30.glUniformMatrix4fv(uGroundMvp, 1, false, vp.m, 0)
        GLES30.glUniform3f(uGroundCam, eye.x, eye.y, eye.z)
        GLES30.glUniform3f(uGroundFogColor, fogColor.x, fogColor.y, fogColor.z)
        GLES30.glUniform1f(uGroundFog, FOG_DENSITY)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, groundVbo)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 0, 0)
        GLES30.glDrawArrays(GLES30.GL_TRIANGLE_FAN, 0, 4)
        GLES30.glDisableVertexAttribArray(0)

        // Water
        if (waterVerts > 0) {
            GLES30.glEnable(GLES30.GL_BLEND)
            GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
            GLES30.glUseProgram(waterProg)
            GLES30.glUniformMatrix4fv(uWaterMvp, 1, false, vp.m, 0)
            GLES30.glUniform3f(uWaterCam, eye.x, eye.y, eye.z)
            GLES30.glUniform3f(uWaterFogColor, fogColor.x, fogColor.y, fogColor.z)
            GLES30.glUniform1f(uWaterFog, FOG_DENSITY)
            GLES30.glUniform1f(uWaterTime, timeSeconds)
            GLES30.glUniform4f(uWaterPlayer, game.px, game.pz, game.speed, if (game.swimming) 1f else 0f)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, waterVbo)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 32, 0)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, waterVerts)
            GLES30.glDisableVertexAttribArray(0)
            GLES30.glDisable(GLES30.GL_BLEND)
        }

        // Roads & streamed building chunks
        GLES30.glUseProgram(texProg)
        GLES30.glUniformMatrix4fv(uTexMvp, 1, false, vp.m, 0)
        GLES30.glUniform3f(uTexCam, eye.x, eye.y, eye.z)
        GLES30.glUniform3f(uTexFogColor, fogColor.x, fogColor.y, fogColor.z)
        GLES30.glUniform1f(uTexFog, FOG_DENSITY)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glUniform1i(uTexTex, 0)
        GLES30.glUniform3f(uTexDay, dayColor.x, dayColor.y, dayColor.z)
        GLES30.glUniform1f(uTexNight, night)
        GLES30.glUniformMatrix4fv(uTexLightVP, 1, false, lightVP.m, 0)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE2)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, shadowDepthTex)
        GLES30.glUniform1i(uTexShadowTex, 2)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, if (asphaltTex != 0) asphaltTex else facadeTex)
        GLES30.glUniform1i(uTexAsphalt, 3)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE4)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, if (asphaltNormTex != 0) asphaltNormTex else pbrNormTex)
        GLES30.glUniform1i(uTexAsphaltNorm, 4)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE5)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, pbrSurfTex)
        GLES30.glUniform1i(uTexSurfTex, 5)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)

        GLES30.glUniform1f(uTexAlpha, 0f)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, facadeTex)
        if (roadVerts > 0) {
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, roadVbo)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 32, 0)
            GLES30.glEnableVertexAttribArray(1)
            GLES30.glVertexAttribPointer(1, 2, GLES30.GL_FLOAT, false, 32, 12)
            GLES30.glEnableVertexAttribArray(2)
            GLES30.glVertexAttribPointer(2, 3, GLES30.GL_FLOAT, false, 32, 20)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, roadVerts)
        }
        drawChunks()
        drawActiveRoute3D()
        GLES30.glUniform1f(uTexNight, 0f)
        GLES30.glUniform1f(uTexAlpha, 0f)
        GLES30.glDisableVertexAttribArray(0)
        GLES30.glDisableVertexAttribArray(1)
        GLES30.glDisableVertexAttribArray(2)

        // PBR 3D scene pass
        drawPbrScene(vp, lightVP, night, sunDir, dayColor, fogColor, timeSeconds)

        // Fullscreen interactive city map
        if (hudState.fullMap && minimapVerts > 0) {
            GLES30.glViewport(0, 0, width, height)
            GLES30.glDisable(GLES30.GL_DEPTH_TEST)
            GLES30.glUseProgram(hudProg)
            GLES30.glUniform4f(uHudClip, 0f, 0f, 0f, 0f)
            val ident = M4.identity()
            GLES30.glUniformMatrix4fv(uHudMvp, 1, false, ident.m, 0)

            bgQuadBuf.clear()
            val bgFb = bgQuadBuf.asFloatBuffer()
            val bgCoords = floatArrayOf(
                -1f, -1f, 0.07f, 0.09f, 0.12f, 0.96f,
                1f, -1f, 0.07f, 0.09f, 0.12f, 0.96f,
                1f, 1f, 0.07f, 0.09f, 0.12f, 0.96f,
                -1f, -1f, 0.07f, 0.09f, 0.12f, 0.96f,
                1f, 1f, 0.07f, 0.09f, 0.12f, 0.96f,
                -1f, 1f, 0.07f, 0.09f, 0.12f, 0.96f
            )
            bgFb.put(bgCoords)
            bgQuadBuf.position(0)

            GLES30.glEnable(GLES30.GL_BLEND)
            GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, hudVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, bgCoords.size * 4, bgQuadBuf, GLES30.GL_DYNAMIC_DRAW)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 24, 0)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 4, GLES30.GL_FLOAT, false, 24, 8)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 6)

            val rx = hudState.fullMapRange * ax
            val rz = hudState.fullMapRange
            val mm = M4.ortho(
                hudState.fullMapCenterX - rx, hudState.fullMapCenterX + rx,
                hudState.fullMapCenterZ + rz, hudState.fullMapCenterZ - rz,
                -100f, 100f
            )
            GLES30.glUniformMatrix4fv(uHudMvp, 1, false, mm.m, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, minimapVbo)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 24, 0)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 4, GLES30.GL_FLOAT, false, 24, 8)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, minimapVerts)
            GLES30.glDisable(GLES30.GL_BLEND)
            GLES30.glDisableVertexAttribArray(3)
            GLES30.glDisableVertexAttribArray(0)
            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
        }

        // Circular minimap content
        val mmPixels = (min(width, height) * 0.28f).toInt()
        val mmLeft = (0.035f * width).toInt()
        val mmBottom = height - mmPixels - (0.045f * height).toInt()
        if (!hudState.fullMap && minimapVerts > 0) {
            GLES30.glViewport(mmLeft, mmBottom, mmPixels, mmPixels)
            GLES30.glDisable(GLES30.GL_DEPTH_TEST)
            GLES30.glUseProgram(hudProg)
            GLES30.glUniform4f(uHudClip, 0f, 0f, 0.96f, 0.96f)
            val ident = M4.identity()
            GLES30.glUniformMatrix4fv(uHudMvp, 1, false, ident.m, 0)

            bgDiscBuf.clear()
            val dfb = bgDiscBuf.asFloatBuffer()
            val bgRad = 0.96f
            for (i in 0 until 36) {
                val a0 = 6.2831853f * i / 36f
                val a1 = 6.2831853f * (i + 1) / 36f
                dfb.put(0f).put(0f).put(0.11f).put(0.14f).put(0.16f).put(0.88f)
                dfb.put(cos(a0) * bgRad).put(sin(a0) * bgRad).put(0.11f).put(0.14f).put(0.16f).put(0.88f)
                dfb.put(cos(a1) * bgRad).put(sin(a1) * bgRad).put(0.11f).put(0.14f).put(0.16f).put(0.88f)
            }
            bgDiscBuf.position(0)

            GLES30.glEnable(GLES30.GL_BLEND)
            GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, hudVbo)
            GLES30.glBufferData(GLES30.GL_ARRAY_BUFFER, 36 * 3 * 6 * 4, bgDiscBuf, GLES30.GL_DYNAMIC_DRAW)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 24, 0)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 4, GLES30.GL_FLOAT, false, 24, 8)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, 36 * 3)

            val r = hudState.minimapRange
            val mm = M4.ortho(game.px - r, game.px + r, game.pz + r, game.pz - r, -100f, 100f)
            GLES30.glUniformMatrix4fv(uHudMvp, 1, false, mm.m, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, minimapVbo)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 24, 0)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 4, GLES30.GL_FLOAT, false, 24, 8)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, minimapVerts)
            GLES30.glDisable(GLES30.GL_BLEND)
            GLES30.glDisableVertexAttribArray(3)
            GLES30.glDisableVertexAttribArray(0)
            GLES30.glUniform4f(uHudClip, 0f, 0f, 0f, 0f)
            GLES30.glEnable(GLES30.GL_DEPTH_TEST)
            GLES30.glViewport(0, 0, width, height)
        }

        // HUD overlay
        HudAndMapBuilder.buildHud(game, hudState, ax, width, height, hudVerts, tmpXZ)
        GLES30.glDisable(GLES30.GL_DEPTH_TEST)
        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
        GLES30.glUseProgram(hudProg)
        GLES30.glUniform4f(uHudClip, 0f, 0f, 0f, 0f)
        val identity = M4.identity()
        GLES30.glUniformMatrix4fv(uHudMvp, 1, false, identity.m, 0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, hudVbo)
        if (hudVerts.size > 0) {
            upload.uploadExistingVbo(hudVbo, hudVerts.data, hudVerts.size, GLES30.GL_DYNAMIC_DRAW)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 2, GLES30.GL_FLOAT, false, 24, 0)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 4, GLES30.GL_FLOAT, false, 24, 8)
            GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, hudVerts.vertCount6)
            GLES30.glDisableVertexAttribArray(3)
            GLES30.glDisableVertexAttribArray(0)
        }
        GLES30.glDisable(GLES30.GL_BLEND)
        GLES30.glEnable(GLES30.GL_DEPTH_TEST)
    }

    private fun drawActiveRoute3D() {
        val rev = game.routeRevision
        val route = game.activeRoute
        if (builtRouteRev != rev) {
            builtRouteRev = rev
            if (route == null || route.waypointsX.size < 2) {
                routeVerts = 0
            } else {
                val vec = FloatVec(max(512, route.waypointsX.size * 48))
                val xs = route.waypointsX
                val zs = route.waypointsZ
                val halfW = if (route.mode == TravelMode.WALKING) 0.72f else 1.15f
                val edgeW = halfW + 0.22f
                var chevronAcc = 0f

                for (i in 0 until xs.size - 1) {
                    val ax = xs[i]; val az = zs[i]
                    val bx = xs[i + 1]; val bz = zs[i + 1]
                    var dx = bx - ax; var dz = bz - az
                    val segLen = hypot(dx, dz)
                    if (segLen < 0.25f) continue
                    dx /= segLen; dz /= segLen
                    val nx = -dz; val nz = dx
                    val yA = game.map.roadSurfaceY(ax, az) + 0.14f
                    val yB = game.map.roadSurfaceY(bx, bz) + 0.14f

                    // Outer bright cyan halo strip
                    vec.tri8(
                        ax + nx * edgeW, yA - 0.01f, az + nz * edgeW, -1f, -0.82f,
                        ax - nx * edgeW, yA - 0.01f, az - nz * edgeW, -1f, -0.82f,
                        bx - nx * edgeW, yB - 0.01f, bz - nz * edgeW, -1f, -0.82f,
                        0.42f, 0.84f, 1.00f
                    )
                    vec.tri8(
                        ax + nx * edgeW, yA - 0.01f, az + nz * edgeW, -1f, -0.82f,
                        bx - nx * edgeW, yB - 0.01f, bz - nz * edgeW, -1f, -0.82f,
                        bx + nx * edgeW, yB - 0.01f, bz + nz * edgeW, -1f, -0.82f,
                        0.42f, 0.84f, 1.00f
                    )

                    // Inner vibrant Google Maps Blue core strip (#1A73E8)
                    vec.tri8(
                        ax + nx * halfW, yA, az + nz * halfW, -1f, -0.94f,
                        ax - nx * halfW, yA, az - nz * halfW, -1f, -0.94f,
                        bx - nx * halfW, yB, bz - nz * halfW, -1f, -0.94f,
                        0.10f, 0.45f, 0.96f
                    )
                    vec.tri8(
                        ax + nx * halfW, yA, az + nz * halfW, -1f, -0.94f,
                        bx - nx * halfW, yB, bz - nz * halfW, -1f, -0.94f,
                        bx + nx * halfW, yB, bz + nz * halfW, -1f, -0.94f,
                        0.10f, 0.45f, 0.96f
                    )

                    // White forward arrow chevrons spaced every ~14m
                    chevronAcc += segLen
                    if (chevronAcc >= 14f) {
                        chevronAcc = 0f
                        val mx = (ax + bx) * 0.5f
                        val mz = (az + bz) * 0.5f
                        val my = (yA + yB) * 0.5f + 0.02f
                        val aw = halfW * 0.72f
                        val al = halfW * 1.10f
                        vec.tri8(
                            mx + dx * al, my, mz + dz * al, -1f, -0.95f,
                            mx - dx * al * 0.35f + nx * aw, my, mz - dz * al * 0.35f + nz * aw, -1f, -0.95f,
                            mx - dx * al * 0.35f - nx * aw, my, mz - dz * al * 0.35f - nz * aw, -1f, -0.95f,
                            0.98f, 0.99f, 1.00f
                        )
                    }
                }

                // Destination beacon ring + glowing vertical sky pillar
                val destX = xs.last()
                val destZ = zs.last()
                val destY = game.map.roadSurfaceY(destX, destZ) + 0.14f
                val ringR = 2.6f
                val colR = 0.75f
                val segs = 16
                for (s in 0 until segs) {
                    val a0 = 6.2831853f * s / segs
                    val a1 = 6.2831853f * (s + 1) / segs
                    val c0 = cos(a0); val s0 = sin(a0)
                    val c1 = cos(a1); val s1 = sin(a1)
                    vec.tri8(
                        destX, destY, destZ, -1f, -0.55f,
                        destX + c0 * ringR, destY, destZ + s0 * ringR, -1f, -0.55f,
                        destX + c1 * ringR, destY, destZ + s1 * ringR, -1f, -0.55f,
                        0.96f, 0.30f, 0.24f
                    )
                    vec.tri8(
                        destX + c0 * colR, destY, destZ + s0 * colR, -1f, -0.45f,
                        destX + c1 * colR, destY, destZ + s1 * colR, -1f, -0.45f,
                        destX + c1 * colR * 0.35f, destY + 26f, destZ + s1 * colR * 0.35f, -1f, -0.15f,
                        0.22f, 0.76f, 1.00f
                    )
                    vec.tri8(
                        destX + c0 * colR, destY, destZ + s0 * colR, -1f, -0.45f,
                        destX + c1 * colR * 0.35f, destY + 26f, destZ + s1 * colR * 0.35f, -1f, -0.15f,
                        destX + c0 * colR * 0.35f, destY + 26f, destZ + s0 * colR * 0.35f, -1f, -0.15f,
                        0.22f, 0.76f, 1.00f
                    )
                }

                routeVerts = vec.vertCount8
                if (routeVbo == 0) {
                    routeVbo = upload.uploadNewVbo(vec.data, vec.size, GLES30.GL_DYNAMIC_DRAW)
                } else {
                    upload.uploadExistingVbo(routeVbo, vec.data, vec.size, GLES30.GL_DYNAMIC_DRAW)
                }
                vec.clearAndRelease()
            }
        }
        if (routeVerts <= 0 || routeVbo == 0) return

        GLES30.glEnable(GLES30.GL_BLEND)
        GLES30.glBlendFunc(GLES30.GL_SRC_ALPHA, GLES30.GL_ONE_MINUS_SRC_ALPHA)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, routeVbo)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 32, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 2, GLES30.GL_FLOAT, false, 32, 12)
        GLES30.glEnableVertexAttribArray(2)
        GLES30.glVertexAttribPointer(2, 3, GLES30.GL_FLOAT, false, 32, 20)
        GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, routeVerts)
        GLES30.glDisable(GLES30.GL_BLEND)
    }

    private fun drawChunks() {
        val map = game.map
        if (map.grid.empty) return
        val cell = map.grid.cellSize
        map.grid.cellRange(game.camX, game.camZ, VIEW_DISTANCE, cellRangeTmp)
        val x0 = cellRangeTmp[0]; val z0 = cellRangeTmp[1]
        val x1 = cellRangeTmp[2]; val z1 = cellRangeTmp[3]
        if (x1 < x0 || z1 < z0) return

        val fx = sin(game.camYaw); val fz = cos(game.camYaw)
        var builtThisFrame = 0

        for (cz in z0..z1) {
            for (cx in x0..x1) {
                val wx = map.grid.originX + (cx + 0.5f) * cell
                val wz = map.grid.originZ + (cz + 0.5f) * cell
                val dx = wx - game.camX; val dz = wz - game.camZ
                val dist = hypot(dx, dz)
                if (dist > VIEW_DISTANCE) continue
                if (dist > cell * 2.0f && (dx * fx + dz * fz) < -cell * 2.2f) continue

                val key = (cx.toLong() shl 32) or (cz.toLong() and 0xFFFFFFFFL)
                var c = chunks[key]
                if (c == null) {
                    if (dist > 160f && builtThisFrame >= 8) continue
                    c = WorldGeometryBuilder.buildChunk(map, cx, cz, upload)
                    chunks[key] = c
                    if (dist > 160f) builtThisFrame++
                }
                c.lastSeen = frame
                if (c.vbo == 0 || c.vertices <= 0) continue

                GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, c.vbo)
                GLES30.glEnableVertexAttribArray(0)
                GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 32, 0)
                GLES30.glEnableVertexAttribArray(1)
                GLES30.glVertexAttribPointer(1, 2, GLES30.GL_FLOAT, false, 32, 12)
                GLES30.glEnableVertexAttribArray(2)
                GLES30.glVertexAttribPointer(2, 3, GLES30.GL_FLOAT, false, 32, 20)
                GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, c.vertices)
            }
        }

        if (chunks.size > 700) {
            val delIds = IntArray(1)
            val iter = chunks.entries.iterator()
            while (iter.hasNext()) {
                val entry = iter.next()
                if (frame - entry.value.lastSeen > 240L) {
                    if (entry.value.vbo != 0) {
                        delIds[0] = entry.value.vbo
                        GLES30.glDeleteBuffers(1, delIds, 0)
                    }
                    iter.remove()
                }
            }
        }
    }

    private fun drawGpuMesh(m: GpuMesh, model: M4, vp: M4) {
        if (m.indexCount <= 0 || m.vbo == 0 || m.ibo == 0) return
        GLES30.glUniformMatrix4fv(uPbrMvp, 1, false, vp.m, 0)
        GLES30.glUniformMatrix4fv(uPbrModel, 1, false, model.m, 0)
        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, m.vbo)
        GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, m.ibo)
        GLES30.glEnableVertexAttribArray(0)
        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 0)
        GLES30.glEnableVertexAttribArray(1)
        GLES30.glVertexAttribPointer(1, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 12)
        GLES30.glEnableVertexAttribArray(2)
        GLES30.glVertexAttribPointer(2, 2, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 24)
        GLES30.glEnableVertexAttribArray(3)
        GLES30.glVertexAttribPointer(3, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 32)
        GLES30.glEnableVertexAttribArray(4)
        GLES30.glVertexAttribPointer(4, 4, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 44)
        GLES30.glDrawElements(GLES30.GL_TRIANGLES, m.indexCount, GLES30.GL_UNSIGNED_INT, 0)
    }

    private fun ensureEnvironmentBuilt() {
        if (envPopulated) return
        landmarkLib.buildAll(game)
        for (lm in landmarkLib.instances) {
            val arr = Array(MeshLODLevel.LOD_COUNT) { GpuMesh() }
            for (l in 0 until MeshLODLevel.LOD_COUNT) {
                uploadGpuMesh(lm.lodGroup.lods[l], arr[l])
            }
            landmarkGpu.add(arr)
        }
        val powerLines = MeshData()
        val bridges = MeshData()
        envLib.populateFromMap(game.map, propInstances, powerLines, bridges)
        uploadGpuMesh(powerLines, powerLinesGpu)
        uploadGpuMesh(bridges, bridgesGpu)
        envPopulated = true
    }

    private fun buildCharacterBatch(timeSeconds: Float) {
        charBatch.clear()
        if (game.onFoot) {
            val pState = when {
                game.swimming -> CharAnimState.SWIM
                game.py > 0.05f -> CharAnimState.JUMP
                abs(game.speed) > 4.2f -> CharAnimState.RUN
                abs(game.speed) > 0.25f -> CharAnimState.WALK
                else -> CharAnimState.IDLE
            }
            val pRoot = M4.translate(game.px, game.py, game.pz) * M4.rotY(game.heading)
            charRig.emitPosedMesh(charBatch, MeshLODLevel.LOD0, pState, game.walkPhase, pRoot, game.playerVariant)
        } else {
            val drvY = game.map.roadSurfaceY(game.px, game.pz)
            if (game.model == VehicleModel.TUKTUK || game.model == VehicleModel.MOTO) {
                val fwdOff = if (game.model == VehicleModel.TUKTUK) 0.35f else -0.15f
                val drvRoot = M4.translate(
                    game.px + sin(game.heading) * fwdOff, drvY + 0.68f,
                    game.pz + cos(game.heading) * fwdOff
                ) * M4.rotY(game.heading)
                charRig.emitPosedMesh(charBatch, MeshLODLevel.LOD1, CharAnimState.DRIVE, timeSeconds, drvRoot, game.playerVariant)
            } else if (vehPackGpu.isEmpty()) {
                val drvRoot = M4.translate(
                    game.px - cos(game.heading) * 0.36f, drvY + 0.28f,
                    game.pz + sin(game.heading) * 0.36f
                ) * M4.rotY(game.heading)
                charRig.emitPosedMesh(charBatch, MeshLODLevel.LOD1, CharAnimState.DRIVE, timeSeconds, drvRoot, game.playerVariant)
            }
        }

        for (i in game.traffic.indices) {
            val c = game.traffic[i]
            if (c.model != VehicleModel.MOTO && c.model != VehicleModel.TUKTUK) continue
            val dx = c.x - game.camX; val dz = c.z - game.camZ
            if (dx * dx + dz * dz > 110f * 110f) continue
            val fwdOff = if (c.model == VehicleModel.TUKTUK) 0.35f else -0.15f
            val rY = game.map.roadSurfaceY(c.x, c.z) + 0.68f
            val rRoot = M4.translate(
                c.x + sin(c.heading) * fwdOff, rY,
                c.z + cos(c.heading) * fwdOff
            ) * M4.rotY(c.heading)
            charRig.emitPosedMesh(charBatch, MeshLODLevel.LOD2, CharAnimState.DRIVE, timeSeconds, rRoot, c.variant)
        }

        var renderedPeds = 0
        for (i in game.peds.indices) {
            if (renderedPeds >= 40) break
            val p = game.peds[i]
            val dx = p.x - game.camX; val dz = p.z - game.camZ
            val dist = sqrt(dx * dx + dz * dz)
            if (dist > 78f) continue
            renderedPeds++
            val lod = if (dist < 14f) MeshLODLevel.LOD0 else if (dist < 38f) MeshLODLevel.LOD1 else MeshLODLevel.LOD2
            val st = if (p.running || p.speed > 2.4f) CharAnimState.RUN else CharAnimState.WALK
            val pGroundY = game.map.roadSurfaceY(p.x, p.z)
            val pRoot = M4.translate(p.x, pGroundY, p.z) * M4.rotY(p.heading)
            charRig.emitPosedMesh(charBatch, lod, st, p.phase, pRoot, p.variant)
        }

        if (!charBatch.empty()) {
            val vFloatCount = charBatch.vertCount * 15
            upload.uploadExistingVbo(charVbo, charBatch.verts, vFloatCount, GLES30.GL_DYNAMIC_DRAW)
            upload.uploadExistingIbo(charIbo, charBatch.indices, charBatch.idxCount, GLES30.GL_DYNAMIC_DRAW)
        }
    }

    private fun renderShadowPass(lightVP: M4) {
        if (shadowFbo == 0 || !envPopulated) return
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, shadowFbo)
        GLES30.glViewport(0, 0, 1024, 1024)
        GLES30.glClear(GLES30.GL_DEPTH_BUFFER_BIT)
        GLES30.glEnable(GLES30.GL_POLYGON_OFFSET_FILL)
        GLES30.glPolygonOffset(1.5f, 2.5f)
        GLES30.glUseProgram(shadowProg)
        GLES30.glEnableVertexAttribArray(0)

        fun drawDepth(m: GpuMesh, model: M4) {
            if (m.indexCount <= 0 || m.vbo == 0 || m.ibo == 0) return
            val mvp = lightVP * model
            GLES30.glUniformMatrix4fv(uShadMvp, 1, false, mvp.m, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, m.vbo)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, m.ibo)
            GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 0)
            GLES30.glDrawElements(GLES30.GL_TRIANGLES, m.indexCount, GLES30.GL_UNSIGNED_INT, 0)
        }

        // Cast shadows from already-streamed nearby city building chunks
        val map = game.map
        if (!map.grid.empty) {
            GLES30.glUniformMatrix4fv(uShadMvp, 1, false, lightVP.m, 0)
            map.grid.cellRange(game.px, game.pz, 56f, cellRangeTmp)
            val x0 = cellRangeTmp[0]; val z0 = cellRangeTmp[1]
            val x1 = cellRangeTmp[2]; val z1 = cellRangeTmp[3]
            if (x1 >= x0 && z1 >= z0) {
                for (cz in z0..z1) {
                    for (cx in x0..x1) {
                        val key = (cx.toLong() shl 32) or (cz.toLong() and 0xFFFFFFFFL)
                        val c = chunks[key] ?: continue
                        c.lastSeen = frame
                        if (c.vbo == 0 || c.vertices <= 0) continue
                        GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, c.vbo)
                        GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, 32, 0)
                        GLES30.glDrawArrays(GLES30.GL_TRIANGLES, 0, c.vertices)
                    }
                }
            }
        }

        val lmList = landmarkLib.instances
        for (i in lmList.indices) {
            val lm = lmList[i]
            val dx = lm.worldPos.x - game.px; val dz = lm.worldPos.z - game.pz
            if (dx * dx + dz * dz > 115f * 115f) continue
            drawDepth(landmarkGpu[i][MeshLODLevel.LOD1], M4.translate(lm.worldPos) * M4.rotY(lm.yaw))
        }
        for (i in propInstances.indices) {
            val p = propInstances[i]
            val dx = p.pos.x - game.px; val dz = p.pos.z - game.pz
            if (dx * dx + dz * dz > 54f * 54f) continue
            drawDepth(propGpu[p.kind][MeshLODLevel.LOD1], M4.translate(p.pos) * (M4.rotY(p.yaw) * M4.scale(p.scale, p.scale, p.scale)))
        }

        fun drawVehDepth(arch: Int, packVariant: Int, x: Float, z: Float, heading: Float, steerAng: Float, spinAng: Float) {
            val dx = x - game.px; val dz = z - game.pz
            if (dx * dx + dz * dz > 50f * 50f) return
            val vy = game.map.roadSurfaceY(x, z)
            val m = M4.translate(x, vy, z) * M4.rotY(heading)
            val isOpenMotoOrTuk = arch >= VehicleBodyArch.TUKTUK
            if (!isOpenMotoOrTuk && vehPackGpu.isNotEmpty() && packVariant >= 0) {
                val idx = packVariant % vehPackGpu.size
                drawDepth(vehPackGpu[idx][1], m)
                return
            }
            val mIdx = if (arch in vehGpu.indices) arch else 0
            drawDepth(vehGpu[mIdx].body[MeshLODLevel.LOD1], m)
            val va = vehLib.getByArch(mIdx)
            for (wm in va.wheels) {
                var wMat = m * M4.translate(wm.offset)
                if (wm.steerable && abs(steerAng) > 0.001f) {
                    wMat = wMat * M4.rotY(steerAng)
                }
                wMat = wMat * M4.rotX(spinAng)
                drawDepth(vehGpu[mIdx].wheel[MeshLODLevel.LOD2], wMat)
            }
        }

        val playerArch = vehLib.archForModel(game.model)
        val pSpin = game.distanceDriven / 0.39f
        if (game.onFoot) drawVehDepth(playerArch, game.playerVariant, game.carX, game.carZ, game.carHeading, 0f, pSpin)
        else drawVehDepth(playerArch, game.playerVariant, game.px, game.pz, game.heading, hudState.steer * 0.45f, pSpin)

        for (i in game.traffic.indices) {
            val c = game.traffic[i]
            drawVehDepth(getVehicleVariant(c.variant).arch, c.variant, c.x, c.z, c.heading, 0f, (c.s * c.dir) / 0.35f)
        }
        if (!charBatch.empty() && charVbo != 0 && charIbo != 0) {
            GLES30.glUniformMatrix4fv(uShadMvp, 1, false, lightVP.m, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, charVbo)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, charIbo)
            GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 0)
            GLES30.glDrawElements(GLES30.GL_TRIANGLES, charBatch.idxCount, GLES30.GL_UNSIGNED_INT, 0)
        }

        GLES30.glDisableVertexAttribArray(0)
        GLES30.glDisable(GLES30.GL_POLYGON_OFFSET_FILL)
        GLES30.glBindFramebuffer(GLES30.GL_FRAMEBUFFER, 0)
        GLES30.glViewport(0, 0, width, height)
    }

    private fun drawPbrScene(
        vp: M4, lightVP: M4, night: Float, sunDir: V3,
        dayColor: V3, fogColor: V3, timeSeconds: Float
    ) {
        GLES30.glUseProgram(pbrProg)
        GLES30.glUniformMatrix4fv(uPbrLightVP, 1, false, lightVP.m, 0)
        GLES30.glUniform1f(uPbrUsePaint, 0f)
        GLES30.glUniform3f(uPbrPaint, 1f, 1f, 1f)
        GLES30.glUniform3f(uPbrCam, game.camX, game.camY, game.camZ)
        GLES30.glUniform3f(uPbrSun, sunDir.x, sunDir.y, sunDir.z)
        GLES30.glUniform3f(uPbrDay, dayColor.x, dayColor.y, dayColor.z)
        GLES30.glUniform3f(uPbrFogColor, fogColor.x, fogColor.y, fogColor.z)
        GLES30.glUniform1f(uPbrFog, FOG_DENSITY)
        GLES30.glUniform1f(uPbrNight, night)

        GLES30.glUniform1f(uPbrAlbedoMode, 0f)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, if (asphaltNormTex != 0) asphaltNormTex else pbrNormTex)
        GLES30.glUniform1i(uPbrNormTex, 0)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE1)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, pbrSurfTex)
        GLES30.glUniform1i(uPbrSurfTex, 1)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE2)
        GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, shadowDepthTex)
        GLES30.glUniform1i(uPbrShadowTex, 2)

        val ident = M4.identity()
        drawGpuMesh(bridgesGpu, ident, vp)
        drawGpuMesh(powerLinesGpu, ident, vp)

        for (i in landmarkLib.instances.indices) {
            val lm = landmarkLib.instances[i]
            val dx = lm.worldPos.x - game.camX; val dz = lm.worldPos.z - game.camZ
            val dist = sqrt(dx * dx + dz * dz)
            if (dist > 2200f) continue
            val lod = lm.lodGroup.selectLOD(dist)
            val model = M4.translate(lm.worldPos) * M4.rotY(lm.yaw)
            if (monumentTex != 0) {
                GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, monumentTex)
                GLES30.glUniform1i(uPbrAlbedoTex, 3)
                GLES30.glUniform1f(uPbrAlbedoMode, 1f)
            }
            drawGpuMesh(landmarkGpu[i][lod], model, vp)
        }
        GLES30.glUniform1f(uPbrAlbedoMode, 0f)

        for (i in propInstances.indices) {
            val p = propInstances[i]
            val dx = p.pos.x - game.camX; val dz = p.pos.z - game.camZ
            val dist2 = dx * dx + dz * dz
            if (dist2 > 280f * 280f) continue
            val dist = sqrt(dist2)
            val lod = envLib.getProp(p.kind).selectLOD(dist)
            val model = M4.translate(p.pos) * (M4.rotY(p.yaw) * M4.scale(p.scale, p.scale, p.scale))
            if (p.kind == PropKind.TREE && foliageTex != 0) {
                GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, foliageTex)
                GLES30.glUniform1i(uPbrAlbedoTex, 3)
                GLES30.glUniform1f(uPbrAlbedoMode, 2f)
            } else {
                GLES30.glUniform1f(uPbrAlbedoMode, 0f)
            }
            drawGpuMesh(propGpu[p.kind][lod], model, vp)
        }
        GLES30.glUniform1f(uPbrAlbedoMode, 0f)

        fun drawVehicle(arch: Int, packVariant: Int, x: Float, z: Float, heading: Float, steerAng: Float, spinAng: Float) {
            val dx = x - game.camX; val dz = z - game.camZ
            val dist = sqrt(dx * dx + dz * dz)
            if (dist > 250f) return
            val isOpenMotoOrTuk = arch >= VehicleBodyArch.TUKTUK
            if (!isOpenMotoOrTuk && vehPackGpu.isNotEmpty() && vehPackTex != 0 && packVariant >= 0) {
                val idx = packVariant % vehPackGpu.size
                val lod = if (dist < 24f) 0 else if (dist < 75f) 1 else 2
                val vy = game.map.roadSurfaceY(x, z)
                val carMat = M4.translate(x, vy, z) * M4.rotY(heading)
                GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, vehPackTex)
                GLES30.glUniform1i(uPbrAlbedoTex, 3)
                GLES30.glUniform1f(uPbrAlbedoMode, 3f)
                drawGpuMesh(vehPackGpu[idx][lod], carMat, vp)
                GLES30.glUniform1f(uPbrAlbedoMode, 0f)
                return
            }
            val mIdx = if (arch in vehGpu.indices) arch else 0
            val va = vehLib.getByArch(mIdx)
            val lod = va.body.selectLOD(dist)
            val vy = game.map.roadSurfaceY(x, z)
            val carMat = M4.translate(x, vy, z) * M4.rotY(heading)
            drawGpuMesh(vehGpu[mIdx].body[lod], carMat, vp)

            val wLod = min(lod, MeshLODLevel.LOD2)
            for (wm in va.wheels) {
                var wMat = carMat * M4.translate(wm.offset)
                if (wm.steerable && abs(steerAng) > 0.001f) {
                    wMat = wMat * M4.rotY(steerAng)
                }
                wMat = wMat * M4.rotX(spinAng)
                drawGpuMesh(vehGpu[mIdx].wheel[wLod], wMat, vp)
            }
        }

        val playerSpin = game.distanceDriven / 0.39f
        val pArch = vehLib.archForModel(game.model)
        val pUsePaint = if (vehPackGpu.isEmpty() && pArch <= VehicleBodyArch.PICKUP) 1f else 0f
        GLES30.glUniform1f(uPbrUsePaint, pUsePaint)
        GLES30.glUniform3f(uPbrPaint, 0.82f, 0.12f, 0.14f)
        if (game.onFoot) {
            drawVehicle(pArch, game.playerVariant, game.carX, game.carZ, game.carHeading, 0f, playerSpin)
        } else {
            drawVehicle(pArch, game.playerVariant, game.px, game.pz, game.heading, hudState.steer * 0.45f, playerSpin)
        }
        for (i in game.traffic.indices) {
            val c = game.traffic[i]
            val vv = getVehicleVariant(c.variant)
            val cUsePaint = if (vehPackGpu.isEmpty() && vv.arch <= VehicleBodyArch.PICKUP) 1f else 0f
            GLES30.glUniform1f(uPbrUsePaint, cUsePaint)
            GLES30.glUniform3f(uPbrPaint, vv.paintColor.x, vv.paintColor.y, vv.paintColor.z)
            val cSpin = (c.s * c.dir) / 0.35f
            drawVehicle(vv.arch, c.variant, c.x, c.z, c.heading, 0f, cSpin)
        }
        GLES30.glUniform1f(uPbrUsePaint, 0f)

        for (a in game.planes) {
            val dx = a.x - game.camX; val dz = a.z - game.camZ
            val dist = sqrt(dx * dx + dz * dz)
            if (dist > 2200f) continue
            val lod = envLib.airplane.selectLOD(dist * 0.18f)
            val planeMat = M4.translate(a.x, a.y, a.z) * (M4.rotY(a.heading) * M4.rotZ(a.bank))
            drawGpuMesh(airplaneGpu[lod], planeMat, vp)
        }

        if (!charBatch.empty()) {
            if (charRig.hasRealPack() && humanPackTex != 0) {
                GLES30.glActiveTexture(GLES30.GL_TEXTURE3)
                GLES30.glBindTexture(GLES30.GL_TEXTURE_2D, humanPackTex)
                GLES30.glUniform1i(uPbrAlbedoTex, 3)
                GLES30.glUniform1f(uPbrAlbedoMode, 3f)
            } else {
                GLES30.glUniform1f(uPbrAlbedoMode, 0f)
            }
            GLES30.glUniformMatrix4fv(uPbrMvp, 1, false, vp.m, 0)
            GLES30.glUniformMatrix4fv(uPbrModel, 1, false, ident.m, 0)
            GLES30.glBindBuffer(GLES30.GL_ARRAY_BUFFER, charVbo)
            GLES30.glBindBuffer(GLES30.GL_ELEMENT_ARRAY_BUFFER, charIbo)
            GLES30.glEnableVertexAttribArray(0)
            GLES30.glVertexAttribPointer(0, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 0)
            GLES30.glEnableVertexAttribArray(1)
            GLES30.glVertexAttribPointer(1, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 12)
            GLES30.glEnableVertexAttribArray(2)
            GLES30.glVertexAttribPointer(2, 2, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 24)
            GLES30.glEnableVertexAttribArray(3)
            GLES30.glVertexAttribPointer(3, 3, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 32)
            GLES30.glEnableVertexAttribArray(4)
            GLES30.glVertexAttribPointer(4, 4, GLES30.GL_FLOAT, false, VERTEX_PBR_BYTES, 44)
            GLES30.glDrawElements(GLES30.GL_TRIANGLES, charBatch.idxCount, GLES30.GL_UNSIGNED_INT, 0)
            GLES30.glUniform1f(uPbrAlbedoMode, 0f)
        }

        GLES30.glDisableVertexAttribArray(4)
        GLES30.glDisableVertexAttribArray(3)
        GLES30.glDisableVertexAttribArray(2)
        GLES30.glDisableVertexAttribArray(1)
        GLES30.glDisableVertexAttribArray(0)
        GLES30.glActiveTexture(GLES30.GL_TEXTURE0)
    }
}
