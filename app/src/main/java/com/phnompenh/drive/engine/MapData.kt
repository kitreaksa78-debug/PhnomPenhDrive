package com.phnompenh.drive.engine

import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sqrt

object RoadClass {
    const val TRUNK = 0
    const val PRIMARY = 1
    const val SECONDARY = 2
    const val TERTIARY = 3
    const val RESIDENTIAL = 4
    const val SERVICE = 5
    const val FOOT = 6
}

object BuildingKind {
    const val OTHER = 0
    const val RESIDENTIAL = 1
    const val SHOP = 2
    const val APARTMENT = 3
    const val HOTEL = 4
    const val SCHOOL = 5
    const val TEMPLE = 6
    const val MARKET = 7
    const val GOVERNMENT = 8
    const val INDUSTRIAL = 9
}

class Road(
    @JvmField val nameOff: Int,
    @JvmField var cls: Int,
    @JvmField val lanes: Int,
    @JvmField val flags: Int,
    @JvmField val firstPt: Int,
    @JvmField val ptCount: Int
)

class Building(
    @JvmField val nameOff: Int,
    @JvmField val kind: Int,
    @JvmField var tile: Int,
    @JvmField val levels: Int,
    @JvmField var height: Float,
    @JvmField val firstPt: Int,
    @JvmField val ptCount: Int
)

class WaterPoly(
    @JvmField val firstPt: Int,
    @JvmField val ptCount: Int
)

class BridgeSeg(
    @JvmField val ax: Float,
    @JvmField val az: Float,
    @JvmField val bx: Float,
    @JvmField val bz: Float,
    @JvmField val halfW: Float,
    @JvmField val ya: Float,
    @JvmField val yb: Float,
    @JvmField val elevated: Boolean
)

data class LiveBuildingFootprint(
    val name: String,
    val kind: Int,
    val levels: Int,
    val height: Float,
    val latPts: DoubleArray,
    val lonPts: DoubleArray
)

class BuildingGrid {
    var cellSize: Float = 50f
        private set
    var originX: Float = 0f
        private set
    var originZ: Float = 0f
        private set
    var cellsX: Int = 0
        private set
    var cellsZ: Int = 0
        private set

    private var cellStart: IntArray = IntArray(0)
    private var items: IntArray = IntArray(0)
    private var collStart: IntArray = IntArray(0)
    private var collItems: IntArray = IntArray(0)
    private var stamp: IntArray = IntArray(0)
    private var curStamp: Int = 1

    val empty: Boolean get() = items.isEmpty()

    fun build(buildings: List<Building>, ptsX: FloatArray, ptsZ: FloatArray, cellSize: Float) {
        this.cellSize = if (cellSize > 1f) cellSize else 50f
        cellStart = IntArray(0)
        items = IntArray(0)
        collStart = IntArray(0)
        collItems = IntArray(0)
        stamp = IntArray(0)
        curStamp = 1
        if (buildings.isEmpty() || ptsX.isEmpty()) {
            cellsX = 0
            cellsZ = 0
            return
        }

        var minX = 1e30f
        var maxX = -1e30f
        var minZ = 1e30f
        var maxZ = -1e30f
        for (i in ptsX.indices) {
            val px = ptsX[i]
            val pz = ptsZ[i]
            if (px < minX) minX = px
            if (px > maxX) maxX = px
            if (pz < minZ) minZ = pz
            if (pz > maxZ) maxZ = pz
        }
        originX = minX
        originZ = minZ
        cellsX = max(1, ((maxX - minX) / this.cellSize).toInt() + 1)
        cellsZ = max(1, ((maxZ - minZ) / this.cellSize).toInt() + 1)
        if (cellsX.toLong() * cellsZ.toLong() > 4_000_000L) {
            cellsX = 0
            cellsZ = 0
            return
        }

        val cells = cellsX * cellsZ
        val counts = IntArray(cells + 1)
        val collCounts = IntArray(cells + 1)

        fun clampCx(x: Float): Int {
            var cx = ((x - originX) / this.cellSize).toInt()
            if (cx < 0) cx = 0
            if (cx >= cellsX) cx = cellsX - 1
            return cx
        }

        fun clampCz(z: Float): Int {
            var cz = ((z - originZ) / this.cellSize).toInt()
            if (cz < 0) cz = 0
            if (cz >= cellsZ) cz = cellsZ - 1
            return cz
        }

        val bCount = buildings.size
        val bcell = IntArray(bCount)
        val sx0 = IntArray(bCount)
        val sz0 = IntArray(bCount)
        val sx1 = IntArray(bCount)
        val sz1 = IntArray(bCount)
        var totalCollRefs = 0

        for (i in 0 until bCount) {
            val b = buildings[i]
            var sx = 0f
            var sz = 0f
            var bMinX = 1e30f
            var bMaxX = -1e30f
            var bMinZ = 1e30f
            var bMaxZ = -1e30f
            val n = b.ptCount
            for (k in 0 until n) {
                val vx = ptsX[b.firstPt + k]
                val vz = ptsZ[b.firstPt + k]
                sx += vx
                sz += vz
                if (vx < bMinX) bMinX = vx
                if (vx > bMaxX) bMaxX = vx
                if (vz < bMinZ) bMinZ = vz
                if (vz > bMaxZ) bMaxZ = vz
            }
            val cx = clampCx(sx / n)
            val cz = clampCz(sz / n)
            val c = cz * cellsX + cx
            bcell[i] = c
            counts[c + 1]++

            val x0 = clampCx(bMinX)
            val z0 = clampCz(bMinZ)
            val x1 = clampCx(bMaxX)
            val z1 = clampCz(bMaxZ)
            sx0[i] = x0
            sz0[i] = z0
            sx1[i] = x1
            sz1[i] = z1
            for (gz in z0..z1) {
                for (gx in x0..x1) {
                    collCounts[gz * cellsX + gx + 1]++
                    totalCollRefs++
                }
            }
        }

        for (c in 0 until cells) {
            counts[c + 1] += counts[c]
            collCounts[c + 1] += collCounts[c]
        }

        cellStart = counts
        items = IntArray(bCount)
        val cursor = counts.copyOf(cells)
        for (i in 0 until bCount) {
            items[cursor[bcell[i]]++] = i
        }

        collStart = collCounts
        collItems = IntArray(totalCollRefs)
        val collCursor = collCounts.copyOf(cells)
        for (i in 0 until bCount) {
            for (gz in sz0[i]..sz1[i]) {
                for (gx in sx0[i]..sx1[i]) {
                    collItems[collCursor[gz * cellsX + gx]++] = i
                }
            }
        }
        stamp = IntArray(bCount)
    }

    fun cellRange(x: Float, z: Float, radius: Float, out: IntArray) {
        if (cellsX <= 0 || cellsZ <= 0) {
            out[0] = 0; out[1] = 0; out[2] = -1; out[3] = -1
            return
        }
        var x0 = ((x - radius - originX) / cellSize).toInt()
        var x1 = ((x + radius - originX) / cellSize).toInt()
        var z0 = ((z - radius - originZ) / cellSize).toInt()
        var z1 = ((z + radius - originZ) / cellSize).toInt()
        if (x0 < 0) x0 = 0
        if (z0 < 0) z0 = 0
        if (x1 >= cellsX) x1 = cellsX - 1
        if (z1 >= cellsZ) z1 = cellsZ - 1
        if (x1 < x0) x1 = x0 - 1
        if (z1 < z0) z1 = z0 - 1
        out[0] = x0; out[1] = z0; out[2] = x1; out[3] = z1
    }

    inline fun query(x: Float, z: Float, radius: Float, fn: (Int) -> Unit) {
        if (collItemsEmpty() || cellsX <= 0 || cellsZ <= 0) return
        val range = queryRangeTmp
        cellRange(x, z, radius, range)
        val x0 = range[0]
        val z0 = range[1]
        val x1 = range[2]
        val z1 = range[3]
        if (x1 < x0 || z1 < z0) return
        val s = nextStamp()
        val cStart = collStartRaw()
        val cItems = collItemsRaw()
        val st = stampRaw()
        for (cz in z0..z1) {
            for (cx in x0..x1) {
                val c = cz * cellsX + cx
                for (k in cStart[c] until cStart[c + 1]) {
                    val idx = cItems[k]
                    if (st[idx] != s) {
                        st[idx] = s
                        fn(idx)
                    }
                }
            }
        }
    }

    inline fun forEachInCell(cx: Int, cz: Int, fn: (Int) -> Unit) {
        if (cx < 0 || cz < 0 || cx >= cellsX || cz >= cellsZ) return
        val c = cz * cellsX + cx
        val start = cellStartRaw()
        val it = itemsRaw()
        for (k in start[c] until start[c + 1]) {
            fn(it[k])
        }
    }

    @PublishedApi internal val queryRangeTmp = IntArray(4)
    @PublishedApi internal fun collItemsEmpty() = collItems.isEmpty()
    @PublishedApi internal fun collStartRaw() = collStart
    @PublishedApi internal fun collItemsRaw() = collItems
    @PublishedApi internal fun cellStartRaw() = cellStart
    @PublishedApi internal fun itemsRaw() = items
    @PublishedApi internal fun stampRaw() = stamp
    @PublishedApi internal fun nextStamp(): Int {
        curStamp++
        if (curStamp == 0) {
            stamp.fill(0)
            curStamp = 1
        }
        return curStamp
    }
}

class MapData {
    var lat0: Double = 0.0
    var lon0: Double = 0.0
    var minX: Float = 0f
    var maxX: Float = 0f
    var minZ: Float = 0f
    var maxZ: Float = 0f

    var names: ByteArray = ByteArray(0)
    var roads: ArrayList<Road> = ArrayList()
    var roadPtsX: FloatArray = FloatArray(0)
    var roadPtsZ: FloatArray = FloatArray(0)
    var buildings: ArrayList<Building> = ArrayList()
    var buildPtsX: FloatArray = FloatArray(0)
    var buildPtsZ: FloatArray = FloatArray(0)
    var waters: ArrayList<WaterPoly> = ArrayList()
    var waterPtsX: FloatArray = FloatArray(0)
    var waterPtsZ: FloatArray = FloatArray(0)
    var bridgeSegs: ArrayList<BridgeSeg> = ArrayList()

    val grid: BuildingGrid = BuildingGrid()
    var lastError: String = ""
        private set

    private var roadSegAx = FloatArray(0)
    private var roadSegAz = FloatArray(0)
    private var roadSegBx = FloatArray(0)
    private var roadSegBz = FloatArray(0)
    private var roadSegHalf = FloatArray(0)
    private var roadSegRoad = IntArray(0)
    private var roadGridOffsets = IntArray(0)
    private var roadGridData = IntArray(0)

    fun worldFromLatLon(lat: Double, lon: Double, outXZ: FloatArray) {
        val mPerDegLat = 110574.0
        val mPerDegLon = 111320.0 * kotlin.math.cos(lat0 * kotlin.math.PI / 180.0)
        outXZ[0] = ((lon - lon0) * mPerDegLon).toFloat()
        outXZ[1] = ((lat0 - lat) * mPerDegLat).toFloat()
    }

    fun latLonFromWorld(x: Float, z: Float): Pair<Double, Double> {
        val mPerDegLat = 110574.0
        val mPerDegLon = 111320.0 * kotlin.math.cos(lat0 * kotlin.math.PI / 180.0)
        val lat = lat0 - (z.toDouble() / mPerDegLat)
        val lon = lon0 + (x.toDouble() / mPerDegLon)
        return lat to lon
    }

    fun roadWidth(cls: Int): Float = when (cls) {
        RoadClass.TRUNK -> 18f
        RoadClass.PRIMARY -> 15f
        RoadClass.SECONDARY -> 12f
        RoadClass.TERTIARY -> 10f
        RoadClass.RESIDENTIAL -> 7.5f
        RoadClass.SERVICE -> 5f
        else -> 2.2f
    }

    fun drivable(cls: Int): Boolean = cls <= RoadClass.RESIDENTIAL

    fun name(off: Int): String {
        if (off == -1 || off < 0 || off >= names.size) return ""
        var end = off
        while (end < names.size && names[end].toInt() != 0) end++
        return String(names, off, end - off, Charsets.UTF_8)
    }

    private fun saneShape(first: Long, count: Long, total: Int, minCount: Int = 3): Boolean {
        if (count < minCount.toLong()) return false
        if (first < 0L || first > total.toLong()) return false
        return first + count <= total.toLong()
    }

    fun load(data: ByteArray): Boolean {
        roads.clear()
        buildings.clear()
        waters.clear()
        bridgeSegs.clear()
        lastError = ""

        fun fail(why: String): Boolean {
            lastError = why
            return false
        }

        if (data.size < 64) return fail("buffer too small")
        val buf = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)

        val magic = ByteArray(8)
        buf.get(magic)
        if (!magic.contentEquals("PPMAP001".toByteArray(Charsets.US_ASCII))) return fail("bad magic")
        val version = buf.int
        if (version != 1) return fail("bad version")
        /* val flags = */ buf.int
        val namesBytes = buf.int.toLong() and 0xFFFFFFFFL
        lat0 = buf.double
        lon0 = buf.double
        minX = buf.float
        maxX = buf.float
        minZ = buf.float
        maxZ = buf.float
        if (!(maxX > minX) || !(maxZ > minZ)) return fail("degenerate bounds")
        if (namesBytes > buf.remaining().toLong()) return fail("name blob larger than file")

        val nRoadsL = buf.int.toLong() and 0xFFFFFFFFL
        val nRoadPtsL = buf.int.toLong() and 0xFFFFFFFFL
        val nBuildingsL = buf.int.toLong() and 0xFFFFFFFFL
        val nBuildPtsL = buf.int.toLong() and 0xFFFFFFFFL
        val nWatersL = buf.int.toLong() and 0xFFFFFFFFL
        val nWaterPtsL = buf.int.toLong() and 0xFFFFFFFFL

        if (nRoadsL > 400_000L || nBuildingsL > 600_000L || nRoadPtsL > 8_000_000L || nBuildPtsL > 8_000_000L) {
            return fail("implausible counts")
        }

        val nRoads = nRoadsL.toInt()
        val nRoadPts = nRoadPtsL.toInt()
        val nBuildings = nBuildingsL.toInt()
        val nBuildPts = nBuildPtsL.toInt()
        val nWaters = nWatersL.toInt()
        val nWaterPts = nWaterPtsL.toInt()

        names = ByteArray(namesBytes.toInt())
        if (names.isNotEmpty()) {
            if (buf.remaining() < names.size) return fail("name blob truncated")
            buf.get(names)
            names[names.size - 1] = 0
        }

        if (buf.remaining() < nRoads * 16) return fail("road table truncated")
        roads = ArrayList(nRoads)
        for (i in 0 until nRoads) {
            val nameOff = buf.int
            val clsRaw = buf.get().toInt() and 0xFF
            val lanes = buf.get().toInt() and 0xFF
            val rFlags = buf.get().toInt() and 0xFF
            /* pad */ buf.get()
            val firstPt = buf.int.toLong() and 0xFFFFFFFFL
            val ptCount = buf.int.toLong() and 0xFFFFFFFFL
            if (!saneShape(firstPt, ptCount, nRoadPts, 2)) return fail("road shape out of range")
            val cls = if (clsRaw > RoadClass.FOOT) RoadClass.SERVICE else clsRaw
            roads.add(Road(nameOff, cls, lanes, rFlags, firstPt.toInt(), ptCount.toInt()))
        }

        if (buf.remaining() < nRoadPts * 8) return fail("road points truncated")
        roadPtsX = FloatArray(nRoadPts)
        roadPtsZ = FloatArray(nRoadPts)
        for (i in 0 until nRoadPts) {
            roadPtsX[i] = buf.float
            roadPtsZ[i] = buf.float
        }

        if (buf.remaining() < nBuildings * 20) return fail("building table truncated")
        buildings = ArrayList(nBuildings)
        for (i in 0 until nBuildings) {
            val nameOff = buf.int
            val kind = buf.get().toInt() and 0xFF
            var tile = buf.get().toInt() and 0xFF
            val levels = buf.short.toInt() and 0xFFFF
            var height = buf.float
            val firstPt = buf.int.toLong() and 0xFFFFFFFFL
            val ptCount = buf.int.toLong() and 0xFFFFFFFFL
            if (!saneShape(firstPt, ptCount, nBuildPts, 3)) return fail("building shape out of range")
            if (tile > 7) tile = 0
            if (!(height >= 2f && height <= 400f)) height = 10f
            buildings.add(Building(nameOff, kind, tile, levels, height, firstPt.toInt(), ptCount.toInt()))
        }

        if (buf.remaining() < nBuildPts * 8) return fail("building points truncated")
        buildPtsX = FloatArray(nBuildPts)
        buildPtsZ = FloatArray(nBuildPts)
        val limit = 60_000f
        for (i in 0 until nBuildPts) {
            val px = buf.float
            val pz = buf.float
            if (!(px > -limit && px < limit && pz > -limit && pz < limit)) {
                return fail("building coordinate out of range")
            }
            buildPtsX[i] = px
            buildPtsZ[i] = pz
        }

        if (buf.remaining() < nWaters * 8) return fail("water table truncated")
        waters = ArrayList(nWaters)
        for (i in 0 until nWaters) {
            val firstPt = buf.int.toLong() and 0xFFFFFFFFL
            val ptCount = buf.int.toLong() and 0xFFFFFFFFL
            if (!saneShape(firstPt, ptCount, nWaterPts, 3)) return fail("water shape out of range")
            waters.add(WaterPoly(firstPt.toInt(), ptCount.toInt()))
        }

        if (buf.remaining() < nWaterPts * 8) return fail("water points truncated")
        waterPtsX = FloatArray(nWaterPts)
        waterPtsZ = FloatArray(nWaterPts)
        for (i in 0 until nWaterPts) {
            waterPtsX[i] = buf.float
            waterPtsZ[i] = buf.float
        }

        grid.build(buildings, buildPtsX, buildPtsZ, 50f)
        buildBridgeTable()
        buildRoadGrid()
        return true
    }

    private fun buildBridgeTable() {
        bridgeSegs.clear()
        for (rd in roads) {
            if ((rd.flags and 1) == 0 || rd.ptCount < 2) continue
            var totalLen = 0f
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                totalLen += hypot(roadPtsX[i1] - roadPtsX[i0], roadPtsZ[i1] - roadPtsZ[i0])
            }
            if (totalLen < 0.5f) continue

            val elevated = totalLen >= 20f
            val ramp = if (elevated) min(totalLen * 0.30f, 18f) else 1f
            val halfW = max(2.2f, rd.lanes * 1.85f)

            fun heightAtS(s: Float): Float {
                if (!elevated) return 0.06f
                var t = 1f
                if (s < ramp) t = s / ramp
                else if (totalLen - s < ramp) t = (totalLen - s) / ramp
                t = clampf(t, 0f, 1f)
                t = t * t * (3f - 2f * t)
                return lerpf(0.06f, 3.20f, t)
            }

            var acc = 0f
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = roadPtsX[i0]
                val az = roadPtsZ[i0]
                val bx = roadPtsX[i1]
                val bz = roadPtsZ[i1]
                val segLen = hypot(bx - ax, bz - az)
                if (segLen < 0.3f) {
                    acc += segLen
                    continue
                }
                val steps = if (elevated) max(1, ceil(segLen / 12f).toInt()) else 1
                for (st in 0 until steps) {
                    val u0 = st.toFloat() / steps
                    val u1 = (st + 1).toFloat() / steps
                    bridgeSegs.add(
                        BridgeSeg(
                            ax = lerpf(ax, bx, u0),
                            az = lerpf(az, bz, u0),
                            bx = lerpf(ax, bx, u1),
                            bz = lerpf(az, bz, u1),
                            halfW = halfW,
                            ya = heightAtS(acc + segLen * u0),
                            yb = heightAtS(acc + segLen * u1),
                            elevated = elevated
                        )
                    )
                }
                acc += segLen
            }
        }
    }

    private fun buildRoadGrid() {
        val kCell = 40f
        val kGridW = 220
        val kHalf = kGridW / 2
        val totalCells = kGridW * kGridW
        val counts = IntArray(totalCells + 1)

        var segCount = 0
        for (rd in roads) {
            if (rd.ptCount < 2) continue
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                if (hypot(roadPtsX[i1] - roadPtsX[i0], roadPtsZ[i1] - roadPtsZ[i0]) >= 0.3f) {
                    segCount++
                }
            }
        }

        roadSegAx = FloatArray(segCount)
        roadSegAz = FloatArray(segCount)
        roadSegBx = FloatArray(segCount)
        roadSegBz = FloatArray(segCount)
        roadSegHalf = FloatArray(segCount)
        roadSegRoad = IntArray(segCount)

        var si = 0
        var totalRefs = 0
        for (ri in roads.indices) {
            val rd = roads[ri]
            if (rd.ptCount < 2) continue
            val hw = roadWidth(rd.cls) * 0.5f
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = roadPtsX[i0]
                val az = roadPtsZ[i0]
                val bx = roadPtsX[i1]
                val bz = roadPtsZ[i1]
                if (hypot(bx - ax, bz - az) < 0.3f) continue
                roadSegAx[si] = ax
                roadSegAz[si] = az
                roadSegBx[si] = bx
                roadSegBz[si] = bz
                roadSegHalf[si] = hw
                roadSegRoad[si] = ri

                val gx0 = max(0, min(kGridW - 1, floor((min(ax, bx) - hw - 3f) / kCell).toInt() + kHalf))
                val gx1 = max(0, min(kGridW - 1, floor((max(ax, bx) + hw + 3f) / kCell).toInt() + kHalf))
                val gz0 = max(0, min(kGridW - 1, floor((min(az, bz) - hw - 3f) / kCell).toInt() + kHalf))
                val gz1 = max(0, min(kGridW - 1, floor((max(az, bz) + hw + 3f) / kCell).toInt() + kHalf))
                for (gz in gz0..gz1) {
                    for (gx in gx0..gx1) {
                        counts[gz * kGridW + gx + 1]++
                        totalRefs++
                    }
                }
                si++
            }
        }

        for (c in 0 until totalCells) counts[c + 1] += counts[c]
        roadGridOffsets = counts
        roadGridData = IntArray(totalRefs)
        val cursor = counts.copyOf(totalCells)

        for (idx in 0 until segCount) {
            val ax = roadSegAx[idx]
            val az = roadSegAz[idx]
            val bx = roadSegBx[idx]
            val bz = roadSegBz[idx]
            val hw = roadSegHalf[idx]
            val gx0 = max(0, min(kGridW - 1, floor((min(ax, bx) - hw - 3f) / kCell).toInt() + kHalf))
            val gx1 = max(0, min(kGridW - 1, floor((max(ax, bx) + hw + 3f) / kCell).toInt() + kHalf))
            val gz0 = max(0, min(kGridW - 1, floor((min(az, bz) - hw - 3f) / kCell).toInt() + kHalf))
            val gz1 = max(0, min(kGridW - 1, floor((max(az, bz) + hw + 3f) / kCell).toInt() + kHalf))
            for (gz in gz0..gz1) {
                for (gx in gx0..gx1) {
                    roadGridData[cursor[gz * kGridW + gx]++] = idx
                }
            }
        }
    }

    fun nearestRoadName(x: Float, z: Float, maxDist: Float = 45f): String {
        if (roadGridOffsets.isEmpty()) return ""
        val kCell = 40f
        val kGridW = 220
        val kHalf = kGridW / 2
        val gxCenter = floor(x / kCell).toInt() + kHalf
        val gzCenter = floor(z / kCell).toInt() + kHalf
        var bestD2 = maxDist * maxDist
        var bestName = ""
        for (dzCell in -1..1) {
            val gz = gzCenter + dzCell
            if (gz < 0 || gz >= kGridW) continue
            for (dxCell in -1..1) {
                val gx = gxCenter + dxCell
                if (gx < 0 || gx >= kGridW) continue
                val cell = gz * kGridW + gx
                val start = roadGridOffsets[cell]
                val end = roadGridOffsets[cell + 1]
                for (k in start until end) {
                    val si = roadGridData[k]
                    val rd = roads[roadSegRoad[si]]
                    if (rd.nameOff < 0) continue
                    val ax = roadSegAx[si]
                    val az = roadSegAz[si]
                    val vx = roadSegBx[si] - ax
                    val vz = roadSegBz[si] - az
                    val l2 = vx * vx + vz * vz
                    if (l2 < 0.01f) continue
                    var t = ((x - ax) * vx + (z - az) * vz) / l2
                    if (t < 0f) t = 0f else if (t > 1f) t = 1f
                    val dx = x - (ax + vx * t)
                    val dz = z - (az + vz * t)
                    val d2 = dx * dx + dz * dz
                    if (d2 < bestD2) {
                        val candidate = name(rd.nameOff)
                        if (candidate.isNotBlank()) {
                            bestD2 = d2
                            bestName = candidate
                        }
                    }
                }
            }
        }
        return bestName
    }

    fun nearestRoadPoint(x: Float, z: Float, maxDist: Float, out3: FloatArray, drivableOnly: Boolean = true): Boolean {
        var best = maxDist * maxDist
        var found = false
        for (rd in roads) {
            if (drivableOnly && !drivable(rd.cls)) continue
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = roadPtsX[i0]
                val az = roadPtsZ[i0]
                val ex = roadPtsX[i1] - ax
                val ez = roadPtsZ[i1] - az
                val len2 = ex * ex + ez * ez
                var t = 0f
                if (len2 > 1e-6f) t = clampf(((x - ax) * ex + (z - az) * ez) / len2, 0f, 1f)
                val px = ax + ex * t
                val pz = az + ez * t
                val d2 = (px - x) * (px - x) + (pz - z) * (pz - z)
                if (d2 < best) {
                    best = d2
                    found = true
                    out3[0] = px
                    out3[1] = pz
                    out3[2] = kotlin.math.atan2(ex, ez)
                }
            }
        }
        return found
    }

    fun onBridge(x: Float, z: Float): Boolean {
        for (i in bridgeSegs.indices) {
            val seg = bridgeSegs[i]
            val ex = seg.bx - seg.ax
            val ez = seg.bz - seg.az
            val len2 = ex * ex + ez * ez
            if (len2 < 1e-4f) continue
            val t = clampf(((x - seg.ax) * ex + (z - seg.az) * ez) / len2, 0f, 1f)
            val px = seg.ax + ex * t
            val pz = seg.az + ez * t
            val r = seg.halfW + 0.8f
            if ((x - px) * (x - px) + (z - pz) * (z - pz) <= r * r) return true
        }
        return false
    }

    fun roadSurfaceY(x: Float, z: Float): Float {
        var bestY = 0.06f
        var bestD2 = 1e30f
        for (i in bridgeSegs.indices) {
            val seg = bridgeSegs[i]
            if (!seg.elevated) continue
            val ex = seg.bx - seg.ax
            val ez = seg.bz - seg.az
            val len2 = ex * ex + ez * ez
            if (len2 < 1e-4f) continue
            val t = clampf(((x - seg.ax) * ex + (z - seg.az) * ez) / len2, 0f, 1f)
            val px = seg.ax + ex * t
            val pz = seg.az + ez * t
            val d2 = (x - px) * (x - px) + (z - pz) * (z - pz)
            val r = seg.halfW + 0.8f
            if (d2 <= r * r && d2 < bestD2) {
                bestD2 = d2
                bestY = lerpf(seg.ya, seg.yb, t)
            }
        }
        return bestY
    }

    fun inWater(x: Float, z: Float): Boolean {
        if (onBridge(x, z)) return false
        for (i in waters.indices) {
            val w = waters[i]
            if (pointInPolygon(waterPtsX, waterPtsZ, w.firstPt, w.ptCount, x, z)) return true
        }
        return false
    }

    fun isOnRoad(x: Float, z: Float, pad: Float = 0f): Boolean {
        if (roadGridOffsets.isEmpty()) return false
        val kCell = 40f
        val kGridW = 220
        val kHalf = kGridW / 2
        val gx = max(0, min(kGridW - 1, floor(x / kCell).toInt() + kHalf))
        val gz = max(0, min(kGridW - 1, floor(z / kCell).toInt() + kHalf))
        val cell = gz * kGridW + gx
        val start = roadGridOffsets[cell]
        val end = roadGridOffsets[cell + 1]
        for (k in start until end) {
            val si = roadGridData[k]
            val ax = roadSegAx[si]
            val az = roadSegAz[si]
            val vx = roadSegBx[si] - ax
            val vz = roadSegBz[si] - az
            val l2 = vx * vx + vz * vz
            if (l2 < 0.01f) continue
            var t = ((x - ax) * vx + (z - az) * vz) / l2
            if (t < 0f) t = 0f
            if (t > 1f) t = 1f
            val dx = x - (ax + vx * t)
            val dz = z - (az + vz * t)
            val r = roadSegHalf[si] + pad
            if (dx * dx + dz * dz < r * r) return true
        }
        return false
    }

    fun mergeLiveBuildings(footprints: List<LiveBuildingFootprint>): Int {
        if (footprints.isEmpty()) return 0
        val xz = FloatArray(2)
        val extraPtsX = ArrayList<Float>(footprints.size * 6)
        val extraPtsZ = ArrayList<Float>(footprints.size * 6)
        val extraNames = java.io.ByteArrayOutputStream()
        val baseNameOff = if (names.isEmpty()) 0 else names.size
        val basePt = buildPtsX.size
        var added = 0

        for (fp in footprints) {
            val ptCount = min(fp.latPts.size, fp.lonPts.size)
            if (ptCount < 3) continue
            val xs = FloatArray(ptCount)
            val zs = FloatArray(ptCount)
            var cx = 0f
            var cz = 0f
            for (k in 0 until ptCount) {
                worldFromLatLon(fp.latPts[k], fp.lonPts[k], xz)
                xs[k] = xz[0]
                zs[k] = xz[1]
                cx += xz[0]
                cz += xz[1]
            }
            cx /= ptCount
            cz /= ptCount
            if (cx < -15_000f || cx > 15_000f || cz < -15_000f || cz > 15_000f) continue

            var dup = false
            grid.query(cx, cz, 4.5f) { bIdx ->
                if (!dup) {
                    val b = buildings[bIdx]
                    var bx = 0f
                    var bz = 0f
                    for (k in 0 until b.ptCount) {
                        bx += buildPtsX[b.firstPt + k]
                        bz += buildPtsZ[b.firstPt + k]
                    }
                    bx /= max(1, b.ptCount)
                    bz /= max(1, b.ptCount)
                    if (hypot(bx - cx, bz - cz) < 4.5f) {
                        dup = true
                    }
                }
            }
            if (dup) continue

            // Also check newly queued live buildings in this batch
            for (idx in (buildings.size - added) until buildings.size) {
                val b = buildings[idx]
                val localFirst = b.firstPt - basePt
                var bx = 0f
                var bz = 0f
                for (k in 0 until b.ptCount) {
                    bx += extraPtsX[localFirst + k]
                    bz += extraPtsZ[localFirst + k]
                }
                bx /= max(1, b.ptCount)
                bz /= max(1, b.ptCount)
                if (hypot(bx - cx, bz - cz) < 4.5f) {
                    dup = true
                    break
                }
            }
            if (dup) continue

            val nameOff = if (fp.name.isNotBlank()) {
                val off = baseNameOff + extraNames.size()
                extraNames.write(fp.name.trim().toByteArray(Charsets.UTF_8))
                extraNames.write(0)
                off
            } else {
                -1
            }

            val firstPt = basePt + extraPtsX.size
            for (k in 0 until ptCount) {
                extraPtsX.add(xs[k])
                extraPtsZ.add(zs[k])
                if (xs[k] < minX) minX = xs[k]
                if (xs[k] > maxX) maxX = xs[k]
                if (zs[k] < minZ) minZ = zs[k]
                if (zs[k] > maxZ) maxZ = zs[k]
            }

            val tile = ((buildings.size * 3 + fp.kind) and 7)
            val h = clampf(fp.height, 3.2f, 380f)
            val lv = fp.levels.coerceIn(1, 100)
            buildings.add(Building(nameOff, fp.kind, tile, lv, h, firstPt, ptCount))
            added++
        }

        if (added == 0) return 0

        if (extraNames.size() > 0) {
            val appended = extraNames.toByteArray()
            val newNames = ByteArray(baseNameOff + appended.size)
            if (names.isNotEmpty()) System.arraycopy(names, 0, newNames, 0, names.size)
            System.arraycopy(appended, 0, newNames, baseNameOff, appended.size)
            names = newNames
        }

        val newPtsX = buildPtsX.copyOf(basePt + extraPtsX.size)
        val newPtsZ = buildPtsZ.copyOf(basePt + extraPtsZ.size)
        for (i in extraPtsX.indices) {
            newPtsX[basePt + i] = extraPtsX[i]
            newPtsZ[basePt + i] = extraPtsZ[i]
        }
        buildPtsX = newPtsX
        buildPtsZ = newPtsZ

        grid.build(buildings, buildPtsX, buildPtsZ, 50f)
        return added
    }
}

fun pointInPolygon(
    ptsX: FloatArray,
    ptsZ: FloatArray,
    first: Int,
    count: Int,
    x: Float,
    z: Float
): Boolean {
    var inside = false
    var j = count - 1
    for (i in 0 until count) {
        val xi = ptsX[first + i]
        val zi = ptsZ[first + i]
        val xj = ptsX[first + j]
        val zj = ptsZ[first + j]
        if (((zi > z) != (zj > z)) && (x < (xj - xi) * (z - zi) / (zj - zi) + xi)) {
            inside = !inside
        }
        j = i
    }
    return inside
}

fun pushCircleOutOfPolygon(
    map: MapData,
    b: Building,
    x: Float,
    z: Float,
    radius: Float,
    outDxDz: FloatArray
): Boolean {
    val n = b.ptCount
    if (n < 3) return false
    val pxArr = map.buildPtsX
    val pzArr = map.buildPtsZ

    var minX = 1e30f
    var maxX = -1e30f
    var minZ = 1e30f
    var maxZ = -1e30f
    for (i in 0 until n) {
        val qx = pxArr[b.firstPt + i]
        val qz = pzArr[b.firstPt + i]
        if (qx < minX) minX = qx
        if (qx > maxX) maxX = qx
        if (qz < minZ) minZ = qz
        if (qz > maxZ) maxZ = qz
    }
    if (x < minX - radius || x > maxX + radius || z < minZ - radius || z > maxZ + radius) {
        return false
    }

    val inside = pointInPolygon(pxArr, pzArr, b.firstPt, n, x, z)

    var bestD2 = 1e30f
    var bestX = x
    var bestZ = z
    var bestNx = 0f
    var bestNz = 0f
    for (i in 0 until n) {
        val ax = pxArr[b.firstPt + i]
        val az = pzArr[b.firstPt + i]
        val nextIdx = if (i + 1 < n) i + 1 else 0
        val cx = pxArr[b.firstPt + nextIdx]
        val cz = pzArr[b.firstPt + nextIdx]
        val ex = cx - ax
        val ez = cz - az
        val len2 = ex * ex + ez * ez
        var t = 0f
        if (len2 > 1e-6f) t = clampf(((x - ax) * ex + (z - az) * ez) / len2, 0f, 1f)
        val px = ax + ex * t
        val pz = az + ez * t
        val d2 = (px - x) * (px - x) + (pz - z) * (pz - z)
        if (d2 < bestD2) {
            bestD2 = d2
            bestX = px
            bestZ = pz
            val l = sqrt(len2)
            bestNx = if (l > 1e-6f) -ez / l else 0f
            bestNz = if (l > 1e-6f) ex / l else 0f
        }
    }
    if (bestD2 > radius * radius && !inside) return false

    if (inside) {
        val d = sqrt(bestD2)
        val ux: Float
        val uz: Float
        if (d > 1e-3f) {
            ux = (bestX - x) / d
            uz = (bestZ - z) / d
        } else {
            ux = bestNx
            uz = bestNz
        }
        outDxDz[0] = ux * (d + radius + 0.02f)
        outDxDz[1] = uz * (d + radius + 0.02f)
    } else {
        val d = sqrt(bestD2)
        val need = radius - d
        val denom = if (d > 1e-5f) d else 1f
        outDxDz[0] = ((x - bestX) / denom) * need
        outDxDz[1] = ((z - bestZ) / denom) * need
    }
    return true
}
