package com.phnompenh.drive.engine

import org.json.JSONArray
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import java.util.PriorityQueue
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

enum class TravelMode {
    WALKING,
    DRIVING
}

enum class PlaceCategory {
    LANDMARK,
    PAGODA,
    MARKET,
    TOWER,
    STREET,
    CUSTOM
}

data class PlaceEntry(
    val id: String,
    val name: String,
    val subtitle: String,
    val lat: Double,
    val lon: Double,
    val wx: Float,
    val wz: Float,
    val category: PlaceCategory
)

data class RouteStep(
    val instruction: String,
    val streetName: String,
    val distanceMeters: Float,
    val startWaypointIdx: Int
)

class ActiveRoute(
    val originName: String,
    val destName: String,
    val originLat: Double,
    val originLon: Double,
    val destLat: Double,
    val destLon: Double,
    val mode: TravelMode,
    val waypointsX: FloatArray,
    val waypointsZ: FloatArray,
    val waypointsLat: DoubleArray,
    val waypointsLon: DoubleArray,
    val steps: List<RouteStep>,
    val totalMeters: Float,
    val sourceLabel: String
)

private data class CuratedPlaceSpec(
    val name: String,
    val subtitle: String,
    val lat: Double,
    val lon: Double,
    val category: PlaceCategory
)

object PlaceCatalog {
    private val curatedSpecs = listOf(
        CuratedPlaceSpec("វិមានឯករាជ្យ • Independence Monument", "Norodom Blvd Roundabout", 11.55638, 104.92821, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("ព្រះបរមរាជវាំង • Royal Palace", "Samdech Sothearos Blvd", 11.56332, 104.93118, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("សារមន្ទីរជាតិ • National Museum", "St 13 & St 178, Daun Penh", 11.56546, 104.92929, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("វត្តភ្នំ • Wat Phnom", "Norodom Blvd, Daun Penh", 11.57610, 104.92310, PlaceCategory.PAGODA),
        CuratedPlaceSpec("ផ្សារធំថ្មី • Central Market (Phsar Thmey)", "Calmette & St 126", 11.56960, 104.92120, PlaceCategory.MARKET),
        CuratedPlaceSpec("វត្តបទុមវតី • Wat Botum Park", "Samdech Pan Ave & Sothearos", 11.55935, 104.93244, PlaceCategory.PAGODA),
        CuratedPlaceSpec("វត្តលង្កា • Wat Langka", "Preah Sihanouk Blvd & St 51", 11.55575, 104.92732, PlaceCategory.PAGODA),
        CuratedPlaceSpec("វត្តឧណ្ណាលោម • Wat Ounalom", "Sisowath Quay, Riverside", 11.56785, 104.93142, PlaceCategory.PAGODA),
        CuratedPlaceSpec("មាត់ទន្លេ • Sisowath Quay Riverside", "Tonle Sap Promenade", 11.56850, 104.93250, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("សាលសន្និសីទចតុមុខ • Chaktomuk Hall", "Sisowath Quay", 11.56263, 104.93489, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("ព្រះរាជបូជនីយដ្ឋាន • Sihanouk Statue", "Preah Sihanouk Blvd Park", 11.55635, 104.93010, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("អគារវឌ្ឍនៈ • Vattanac Capital", "Monivong Blvd, CBD", 11.57340, 104.91890, PlaceCategory.TOWER),
        CuratedPlaceSpec("កាណាឌីយ៉ា • Canadia Tower", "Monivong & Kramuon Sar", 11.57230, 104.91820, PlaceCategory.TOWER),
        CuratedPlaceSpec("Exchange Square", "St 106 & St 61, CBD", 11.57380, 104.92083, PlaceCategory.TOWER),
        CuratedPlaceSpec("Flatiron by Meridian", "Phnom Penh City Center", 11.57266, 104.90788, PlaceCategory.TOWER),
        CuratedPlaceSpec("The Peak & Shangri-La", "Tonle Bassac, 220m", 11.55297, 104.93824, PlaceCategory.TOWER),
        CuratedPlaceSpec("Morgan Tower • Koh Pich", "Diamond Island", 11.55307, 104.94024, PlaceCategory.TOWER),
        CuratedPlaceSpec("Diamond Twin Tower", "Koh Pich (Diamond Island)", 11.55195, 104.93985, PlaceCategory.TOWER),
        CuratedPlaceSpec("ណាហ្គាវើល • NagaWorld", "Samdech Hun Sen Park", 11.55563, 104.93723, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("ផ្សារអ៊ីអន ១ • Aeon Mall Phnom Penh", "Sothearos Blvd, Tonle Bassac", 11.54800, 104.93370, PlaceCategory.MARKET),
        CuratedPlaceSpec("ស្ថានីយ៍រថភ្លើង • Railway Station", "Russian Confed Blvd", 11.57246, 104.91604, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("ពហុកីឡដ្ឋានជាតិ • Olympic Stadium", "Charles de Gaulle & St 163", 11.55860, 104.91220, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("សារមន្ទីរទួលស្លែង • Tuol Sleng (S-21)", "St 113, Boeung Keng Kang 3", 11.54940, 104.91755, PlaceCategory.LANDMARK),
        CuratedPlaceSpec("ផ្សារទួលទំពូង • Russian Market", "St 163 & St 440, TTP", 11.54065, 104.91435, PlaceCategory.MARKET),
        CuratedPlaceSpec("ផ្សាររាត្រី • Phnom Penh Night Market", "Sisowath Quay & St 106", 11.57405, 104.92865, PlaceCategory.MARKET),
        CuratedPlaceSpec("ផ្សារអូរឫស្សី • Orussey Market", "St 182 & St 141", 11.56370, 104.91715, PlaceCategory.MARKET)
    )

    fun buildFromMap(map: MapData): List<PlaceEntry> {
        val out = ArrayList<PlaceEntry>(512)
        val seen = HashSet<String>()
        val xz = FloatArray(2)

        for (i in curatedSpecs.indices) {
            val c = curatedSpecs[i]
            map.worldFromLatLon(c.lat, c.lon, xz)
            out.add(
                PlaceEntry(
                    id = "cur_$i",
                    name = c.name,
                    subtitle = c.subtitle,
                    lat = c.lat,
                    lon = c.lon,
                    wx = xz[0],
                    wz = xz[1],
                    category = c.category
                )
            )
            seen.add(c.name.lowercase())
        }

        // Named OSM buildings from map.ppmap
        for (i in map.buildings.indices) {
            val b = map.buildings[i]
            if (b.nameOff < 0 || b.ptCount < 3) continue
            val rawName = map.name(b.nameOff).trim()
            if (rawName.length < 3) continue
            val key = rawName.lowercase()
            if (seen.contains(key)) continue
            seen.add(key)

            var cx = 0f
            var cz = 0f
            for (k in 0 until b.ptCount) {
                cx += map.buildPtsX[b.firstPt + k]
                cz += map.buildPtsZ[b.firstPt + k]
            }
            cx /= b.ptCount
            cz /= b.ptCount
            val (lat, lon) = map.latLonFromWorld(cx, cz)
            val cat = when (b.kind) {
                BuildingKind.TEMPLE -> PlaceCategory.PAGODA
                BuildingKind.MARKET, BuildingKind.SHOP -> PlaceCategory.MARKET
                else -> PlaceCategory.LANDMARK
            }
            val street = map.nearestRoadName(cx, cz, 60f)
            out.add(
                PlaceEntry(
                    id = "bld_$i",
                    name = rawName,
                    subtitle = if (street.isNotBlank()) street else "Phnom Penh",
                    lat = lat,
                    lon = lon,
                    wx = cx,
                    wz = cz,
                    category = cat
                )
            )
        }

        // Named OSM streets from map.ppmap
        for (i in map.roads.indices) {
            val rd = map.roads[i]
            if (rd.nameOff < 0 || rd.ptCount < 2) continue
            val rawName = map.name(rd.nameOff).trim()
            if (rawName.length < 3) continue
            val key = "st:${rawName.lowercase()}"
            if (seen.contains(key)) continue
            seen.add(key)

            val midPt = rd.firstPt + rd.ptCount / 2
            val cx = map.roadPtsX[midPt]
            val cz = map.roadPtsZ[midPt]
            val (lat, lon) = map.latLonFromWorld(cx, cz)
            out.add(
                PlaceEntry(
                    id = "rd_$i",
                    name = rawName,
                    subtitle = "Street • Phnom Penh",
                    lat = lat,
                    lon = lon,
                    wx = cx,
                    wz = cz,
                    category = PlaceCategory.STREET
                )
            )
        }
        return out
    }

    fun search(catalog: List<PlaceEntry>, query: String, limit: Int = 28): List<PlaceEntry> {
        val q = query.trim().lowercase()
        if (q.isEmpty()) return catalog.take(limit)
        val starts = ArrayList<PlaceEntry>()
        val contains = ArrayList<PlaceEntry>()
        for (p in catalog) {
            val nLow = p.name.lowercase()
            val sLow = p.subtitle.lowercase()
            if (nLow.startsWith(q)) {
                starts.add(p)
            } else if (nLow.contains(q) || sLow.contains(q)) {
                contains.add(p)
            }
            if (starts.size >= limit) break
        }
        if (starts.size < limit) {
            for (p in contains) {
                starts.add(p)
                if (starts.size >= limit) break
            }
        }
        return starts
    }
}

class RoadGraph(private val map: MapData) {
    private class Edge(
        val to: Int,
        val len: Float,
        val cls: Int,
        val roadIdx: Int
    )

    private var nodeX = FloatArray(0)
    private var nodeZ = FloatArray(0)
    private var nodeCount = 0
    private var adj = ArrayList<ArrayList<Edge>>()
    private var built = false

    @Synchronized
    fun ensureBuilt() {
        if (built) return
        built = true
        val roadCount = map.roads.size
        if (roadCount <= 0 || map.roadPtsX.isEmpty()) return

        // 1. Extract raw segments from all roads
        var rawCap = 0
        for (ri in 0 until roadCount) {
            val c = map.roads[ri].ptCount
            if (c >= 2) rawCap += (c - 1)
        }
        if (rawCap <= 0) return

        val segAx = FloatArray(rawCap)
        val segAz = FloatArray(rawCap)
        val segBx = FloatArray(rawCap)
        val segBz = FloatArray(rawCap)
        val segRoad = IntArray(rawCap)
        val segCls = IntArray(rawCap)
        var segCount = 0

        for (ri in 0 until roadCount) {
            val rd = map.roads[ri]
            if (rd.ptCount < 2) continue
            for (k in 0 until rd.ptCount - 1) {
                val i0 = rd.firstPt + k
                val i1 = i0 + 1
                val ax = map.roadPtsX[i0]
                val az = map.roadPtsZ[i0]
                val bx = map.roadPtsX[i1]
                val bz = map.roadPtsZ[i1]
                if (hypot(bx - ax, bz - az) >= 0.3f) {
                    segAx[segCount] = ax
                    segAz[segCount] = az
                    segBx[segCount] = bx
                    segBz[segCount] = bz
                    segRoad[segCount] = ri
                    segCls[segCount] = rd.cls
                    segCount++
                }
            }
        }
        if (segCount == 0) return

        // 2. Spatial hash grid of segments to detect mid-segment crossings & T-junctions
        val gridCell = 24f
        val segGrid = HashMap<Long, ArrayList<Int>>(segCount * 2)
        for (si in 0 until segCount) {
            val gx0 = kotlin.math.floor(min(segAx[si], segBx[si]) / gridCell).toInt()
            val gx1 = kotlin.math.floor(max(segAx[si], segBx[si]) / gridCell).toInt()
            val gz0 = kotlin.math.floor(min(segAz[si], segBz[si]) / gridCell).toInt()
            val gz1 = kotlin.math.floor(max(segAz[si], segBz[si]) / gridCell).toInt()
            for (gz in gz0..gz1) {
                for (gx in gx0..gx1) {
                    val key = (gx.toLong() shl 32) or (gz.toLong() and 0xFFFFFFFFL)
                    segGrid.getOrPut(key) { ArrayList(4) }.add(si)
                }
            }
        }

        val splits = HashMap<Int, ArrayList<Float>>(segCount / 2)
        var totalSplits = 0
        fun addSplit(si: Int, t: Float) {
            if (t <= 0.015f || t >= 0.985f) return
            val list = splits.getOrPut(si) { ArrayList(3) }
            if (list.size < 16) {
                list.add(t)
                totalSplits++
            }
        }

        // 2a. Segment-to-segment intersection splits
        val checkedPairs = HashSet<Long>(segCount * 2)
        for ((_, bucket) in segGrid) {
            val bSize = bucket.size
            for (i in 0 until bSize) {
                val s1 = bucket[i]
                val r1 = segRoad[s1]
                val ax = segAx[s1]; val az = segAz[s1]
                val bx = segBx[s1]; val bz = segBz[s1]
                val minX1 = min(ax, bx); val maxX1 = max(ax, bx)
                val minZ1 = min(az, bz); val maxZ1 = max(az, bz)
                val rdx = bx - ax; val rdz = bz - az

                for (j in i + 1 until bSize) {
                    val s2 = bucket[j]
                    if (segRoad[s2] == r1) continue
                    val lo = min(s1, s2).toLong()
                    val hi = max(s1, s2).toLong()
                    val pairKey = (lo shl 32) or hi
                    if (!checkedPairs.add(pairKey)) continue

                    val cx = segAx[s2]; val cz = segAz[s2]
                    val dx = segBx[s2]; val dz = segBz[s2]
                    if (maxX1 < min(cx, dx) - 0.1f || minX1 > max(cx, dx) + 0.1f) continue
                    if (maxZ1 < min(cz, dz) - 0.1f || minZ1 > max(cz, dz) + 0.1f) continue

                    val sdx = dx - cx; val sdz = dz - cz
                    val denom = rdx * sdz - rdz * sdx
                    if (abs(denom) < 1e-4f) continue
                    val qpx = cx - ax; val qpz = cz - az
                    val t = (qpx * sdz - qpz * sdx) / denom
                    val u = (qpx * rdz - qpz * rdx) / denom
                    if (t in 0.01f..0.99f && u in 0.01f..0.99f) {
                        addSplit(s1, t)
                        addSplit(s2, u)
                    }
                }
            }
        }

        // 2b. T-junction / endpoint-to-segment snap within 6.5m
        val tSnapR2 = 6.5f * 6.5f
        for (ri in 0 until roadCount) {
            val rd = map.roads[ri]
            if (rd.ptCount < 2) continue
            val endpoints = intArrayOf(rd.firstPt, rd.firstPt + rd.ptCount - 1)
            for (ptIdx in endpoints) {
                val px = map.roadPtsX[ptIdx]
                val pz = map.roadPtsZ[ptIdx]
                val gx = kotlin.math.floor(px / gridCell).toInt()
                val gz = kotlin.math.floor(pz / gridCell).toInt()
                for (dzCell in -1..1) {
                    for (dxCell in -1..1) {
                        val key = ((gx + dxCell).toLong() shl 32) or ((gz + dzCell).toLong() and 0xFFFFFFFFL)
                        val bucket = segGrid[key] ?: continue
                        for (bi in bucket.indices) {
                            val si = bucket[bi]
                            if (segRoad[si] == ri) continue
                            val ax = segAx[si]; val az = segAz[si]
                            val vx = segBx[si] - ax; val vz = segBz[si] - az
                            val l2 = vx * vx + vz * vz
                            if (l2 < 1f) continue
                            val t = ((px - ax) * vx + (pz - az) * vz) / l2
                            if (t in 0.02f..0.98f) {
                                val projX = ax + vx * t
                                val projZ = az + vz * t
                                val d2 = (px - projX) * (px - projX) + (pz - projZ) * (pz - projZ)
                                if (d2 <= tSnapR2) {
                                    addSplit(si, t)
                                }
                            }
                        }
                    }
                }
            }
        }

        // 3. Build welded graph nodes & edges from split segments
        val maxNodes = segCount * 2 + totalSplits + 64
        val tmpX = FloatArray(maxNodes)
        val tmpZ = FloatArray(maxNodes)
        val nodeGrid = HashMap<Long, ArrayList<Int>>(maxNodes)
        val snapEps = 3.2f
        val nodeCell = 4.0f

        fun findOrAddNode(x: Float, z: Float): Int {
            val gx = kotlin.math.floor(x / nodeCell).toInt()
            val gz = kotlin.math.floor(z / nodeCell).toInt()
            var bestId = -1
            var bestD2 = snapEps * snapEps
            for (dz in -1..1) {
                for (dx in -1..1) {
                    val key = ((gx + dx).toLong() shl 32) or ((gz + dz).toLong() and 0xFFFFFFFFL)
                    val list = nodeGrid[key] ?: continue
                    for (k in list.indices) {
                        val id = list[k]
                        val ddx = tmpX[id] - x
                        val ddz = tmpZ[id] - z
                        val d2 = ddx * ddx + ddz * ddz
                        if (d2 < bestD2) {
                            bestD2 = d2
                            bestId = id
                        }
                    }
                }
            }
            if (bestId >= 0) return bestId
            val id = nodeCount++
            tmpX[id] = x
            tmpZ[id] = z
            val key = (gx.toLong() shl 32) or (gz.toLong() and 0xFFFFFFFFL)
            nodeGrid.getOrPut(key) { ArrayList(2) }.add(id)
            adj.add(ArrayList(4))
            return id
        }

        fun connectNodes(u: Int, v: Int, cls: Int, roadIdx: Int) {
            if (u == v) return
            val existing = adj[u]
            for (ei in existing.indices) {
                if (existing[ei].to == v) return
            }
            val dist = hypot(tmpX[v] - tmpX[u], tmpZ[v] - tmpZ[u])
            if (dist < 0.2f) return
            adj[u].add(Edge(v, dist, cls, roadIdx))
            adj[v].add(Edge(u, dist, cls, roadIdx))
        }

        for (si in 0 until segCount) {
            val ax = segAx[si]; val az = segAz[si]
            val bx = segBx[si]; val bz = segBz[si]
            val sp = splits[si]
            if (sp == null || sp.isEmpty()) {
                val u = findOrAddNode(ax, az)
                val v = findOrAddNode(bx, bz)
                connectNodes(u, v, segCls[si], segRoad[si])
            } else {
                sp.sort()
                var prevNode = findOrAddNode(ax, az)
                for (ti in sp.indices) {
                    val t = sp[ti]
                    val sx = ax + (bx - ax) * t
                    val sz = az + (bz - az) * t
                    val curNode = findOrAddNode(sx, sz)
                    connectNodes(prevNode, curNode, segCls[si], segRoad[si])
                    prevNode = curNode
                }
                val endNode = findOrAddNode(bx, bz)
                connectNodes(prevNode, endNode, segCls[si], segRoad[si])
            }
        }

        // 4. Bridge remaining nearby disconnected components (crosswalks, dual-carriageway medians, walkways)
        val ufParent = IntArray(nodeCount) { it }
        fun ufFind(a: Int): Int {
            var x = a
            while (ufParent[x] != x) {
                ufParent[x] = ufParent[ufParent[x]]
                x = ufParent[x]
            }
            return x
        }
        fun ufUnion(a: Int, b: Int) {
            val ra = ufFind(a)
            val rb = ufFind(b)
            if (ra != rb) ufParent[rb] = ra
        }
        for (u in 0 until nodeCount) {
            val edges = adj[u]
            for (ei in edges.indices) {
                ufUnion(u, edges[ei].to)
            }
        }

        val bridgeCell = 22.0f
        val bridgeGrid = HashMap<Long, ArrayList<Int>>(nodeCount)
        for (id in 0 until nodeCount) {
            val gx = kotlin.math.floor(tmpX[id] / bridgeCell).toInt()
            val gz = kotlin.math.floor(tmpZ[id] / bridgeCell).toInt()
            val key = (gx.toLong() shl 32) or (gz.toLong() and 0xFFFFFFFFL)
            bridgeGrid.getOrPut(key) { ArrayList(4) }.add(id)
        }
        val bridgeMaxR2 = 22.0f * 22.0f
        for (id in 0 until nodeCount) {
            val x = tmpX[id]
            val z = tmpZ[id]
            val gx = kotlin.math.floor(x / bridgeCell).toInt()
            val gz = kotlin.math.floor(z / bridgeCell).toInt()
            val myRoot = ufFind(id)
            var bestPeer = -1
            var bestD2 = bridgeMaxR2
            for (dz in -1..1) {
                for (dx in -1..1) {
                    val key = ((gx + dx).toLong() shl 32) or ((gz + dz).toLong() and 0xFFFFFFFFL)
                    val list = bridgeGrid[key] ?: continue
                    for (k in list.indices) {
                        val peer = list[k]
                        if (peer == id) continue
                        if (ufFind(peer) == myRoot) continue
                        val ddx = tmpX[peer] - x
                        val ddz = tmpZ[peer] - z
                        val d2 = ddx * ddx + ddz * ddz
                        if (d2 < bestD2) {
                            bestD2 = d2
                            bestPeer = peer
                        }
                    }
                }
            }
            if (bestPeer >= 0) {
                val d = kotlin.math.sqrt(bestD2)
                adj[id].add(Edge(bestPeer, d, RoadClass.FOOT, -1))
                adj[bestPeer].add(Edge(id, d, RoadClass.FOOT, -1))
                ufUnion(id, bestPeer)
            }
        }

        nodeX = tmpX.copyOf(nodeCount)
        nodeZ = tmpZ.copyOf(nodeCount)
    }

    private fun nearestNode(x: Float, z: Float, preferDrivable: Boolean): Int {
        var best = -1
        var bestD2 = Float.MAX_VALUE
        for (i in 0 until nodeCount) {
            val edges = adj[i]
            if (edges.isEmpty()) continue
            if (preferDrivable) {
                var hasDrivable = false
                for (e in edges) {
                    if (map.drivable(e.cls)) {
                        hasDrivable = true
                        break
                    }
                }
                if (!hasDrivable) continue
            }
            val dx = nodeX[i] - x
            val dz = nodeZ[i] - z
            val d2 = dx * dx + dz * dz
            if (d2 < bestD2) {
                bestD2 = d2
                best = i
            }
        }
        return if (best >= 0 || !preferDrivable) best else nearestNode(x, z, false)
    }

    fun findRoute(
        startX: Float,
        startZ: Float,
        endX: Float,
        endZ: Float,
        originName: String,
        destName: String,
        mode: TravelMode
    ): ActiveRoute {
        ensureBuilt()
        val (sLat, sLon) = map.latLonFromWorld(startX, startZ)
        val (eLat, eLon) = map.latLonFromWorld(endX, endZ)
        val directDist = hypot(endX - startX, endZ - startZ)

        if (nodeCount < 2 || directDist < 12f) {
            return buildDirectRoute(startX, startZ, endX, endZ, sLat, sLon, eLat, eLon, originName, destName, mode)
        }

        val preferDrivable = (mode == TravelMode.DRIVING)
        val startNode = nearestNode(startX, startZ, preferDrivable)
        val goalNode = nearestNode(endX, endZ, preferDrivable)
        if (startNode < 0 || goalNode < 0) {
            return buildDirectRoute(startX, startZ, endX, endZ, sLat, sLon, eLat, eLon, originName, destName, mode)
        }

        val gScore = FloatArray(nodeCount) { Float.POSITIVE_INFINITY }
        val parent = IntArray(nodeCount) { -1 }
        val parentRoad = IntArray(nodeCount) { -1 }
        val closed = BooleanArray(nodeCount)

        class QNode(val id: Int, val f: Float) : Comparable<QNode> {
            override fun compareTo(other: QNode): Int = f.compareTo(other.f)
        }

        val open = PriorityQueue<QNode>(256)
        gScore[startNode] = 0f
        open.add(QNode(startNode, hypot(nodeX[goalNode] - nodeX[startNode], nodeZ[goalNode] - nodeZ[startNode])))

        val gx = nodeX[goalNode]
        val gz = nodeZ[goalNode]
        var reached = false

        while (open.isNotEmpty()) {
            val cur = open.poll() ?: break
            val u = cur.id
            if (closed[u]) continue
            if (u == goalNode) {
                reached = true
                break
            }
            closed[u] = true
            val edges = adj[u]
            for (k in edges.indices) {
                val e = edges[k]
                val v = e.to
                if (closed[v]) continue
                val clsMult = when (mode) {
                    TravelMode.WALKING -> if (e.cls <= RoadClass.PRIMARY) 1.08f else 1.0f
                    TravelMode.DRIVING -> if (e.cls > RoadClass.RESIDENTIAL) 4.5f else if (e.cls <= RoadClass.SECONDARY) 0.92f else 1.0f
                }
                val candG = gScore[u] + e.len * clsMult
                if (candG < gScore[v]) {
                    gScore[v] = candG
                    parent[v] = u
                    parentRoad[v] = e.roadIdx
                    val h = hypot(gx - nodeX[v], gz - nodeZ[v])
                    open.add(QNode(v, candG + h))
                }
            }
        }

        if (!reached) {
            return buildDirectRoute(startX, startZ, endX, endZ, sLat, sLon, eLat, eLon, originName, destName, mode)
        }

        val revNodes = ArrayList<Int>(128)
        val revRoads = ArrayList<Int>(128)
        var cur = goalNode
        while (cur != -1) {
            revNodes.add(cur)
            revRoads.add(parentRoad[cur])
            cur = parent[cur]
        }
        revNodes.reverse()
        revRoads.reverse()

        val ptsX = ArrayList<Float>(revNodes.size + 2)
        val ptsZ = ArrayList<Float>(revNodes.size + 2)
        val roadIds = ArrayList<Int>(revNodes.size + 2)

        if (hypot(nodeX[revNodes.first()] - startX, nodeZ[revNodes.first()] - startZ) > 3f) {
            ptsX.add(startX); ptsZ.add(startZ); roadIds.add(-1)
        }
        for (i in revNodes.indices) {
            val nid = revNodes[i]
            ptsX.add(nodeX[nid])
            ptsZ.add(nodeZ[nid])
            roadIds.add(revRoads[i])
        }
        if (hypot(endX - ptsX.last(), endZ - ptsZ.last()) > 3f) {
            ptsX.add(endX); ptsZ.add(endZ); roadIds.add(-1)
        }

        return finalizeRoute(
            ptsX = ptsX.toFloatArray(),
            ptsZ = ptsZ.toFloatArray(),
            roadIds = roadIds.toIntArray(),
            originName = originName,
            destName = destName,
            originLat = sLat,
            originLon = sLon,
            destLat = eLat,
            destLon = eLon,
            mode = mode,
            sourceLabel = "Phnom Penh Street Graph"
        )
    }

    private fun buildDirectRoute(
        sx: Float, sz: Float, ex: Float, ez: Float,
        sLat: Double, sLon: Double, eLat: Double, eLon: Double,
        originName: String, destName: String, mode: TravelMode
    ): ActiveRoute {
        return finalizeRoute(
            ptsX = floatArrayOf(sx, ex),
            ptsZ = floatArrayOf(sz, ez),
            roadIds = intArrayOf(-1, -1),
            originName = originName,
            destName = destName,
            originLat = sLat,
            originLon = sLon,
            destLat = eLat,
            destLon = eLon,
            mode = mode,
            sourceLabel = "Direct Path"
        )
    }

    private fun finalizeRoute(
        ptsX: FloatArray,
        ptsZ: FloatArray,
        roadIds: IntArray,
        originName: String,
        destName: String,
        originLat: Double,
        originLon: Double,
        destLat: Double,
        destLon: Double,
        mode: TravelMode,
        sourceLabel: String
    ): ActiveRoute {
        val n = ptsX.size
        val lats = DoubleArray(n)
        val lons = DoubleArray(n)
        var totalMeters = 0f
        for (i in 0 until n) {
            val (la, lo) = map.latLonFromWorld(ptsX[i], ptsZ[i])
            lats[i] = la
            lons[i] = lo
            if (i > 0) totalMeters += hypot(ptsX[i] - ptsX[i - 1], ptsZ[i] - ptsZ[i - 1])
        }

        val steps = ArrayList<RouteStep>()
        var lastStreet = ""
        var segAccum = 0f
        var stepStartIdx = 0
        var prevDx = if (n >= 2) ptsX[1] - ptsX[0] else 0f
        var prevDz = if (n >= 2) ptsZ[1] - ptsZ[0] else 1f

        for (i in 1 until n) {
            val segLen = hypot(ptsX[i] - ptsX[i - 1], ptsZ[i] - ptsZ[i - 1])
            segAccum += segLen
            val rIdx = if (i < roadIds.size) roadIds[i] else -1
            val street = if (rIdx in map.roads.indices && map.roads[rIdx].nameOff >= 0) {
                map.name(map.roads[rIdx].nameOff)
            } else {
                map.nearestRoadName(ptsX[i], ptsZ[i], 32f)
            }

            if (i == 1) lastStreet = street

            if (i < n - 1) {
                val ndx = ptsX[i + 1] - ptsX[i]
                val ndz = ptsZ[i + 1] - ptsZ[i]
                val l0 = hypot(prevDx, prevDz)
                val l1 = hypot(ndx, ndz)
                if (l0 > 0.5f && l1 > 0.5f) {
                    val dot = (prevDx * ndx + prevDz * ndz) / (l0 * l1)
                    val cross = (prevDx * ndz - prevDz * ndx) / (l0 * l1)
                    val streetChanged = street.isNotBlank() && street != lastStreet && segAccum > 20f
                    val sharpTurn = dot < 0.55f && segAccum > 18f
                    if (sharpTurn || streetChanged) {
                        val turnWord = when {
                            dot > 0.85f -> "Continue onto"
                            cross > 0f -> "Turn right onto"
                            else -> "Turn left onto"
                        }
                        val label = if (street.isNotBlank()) street else "city street"
                        steps.add(RouteStep("$turnWord $label", label, segAccum, stepStartIdx))
                        segAccum = 0f
                        stepStartIdx = i
                        if (street.isNotBlank()) lastStreet = street
                    }
                }
                prevDx = ndx; prevDz = ndz
            }
        }
        val firstStreet = if (lastStreet.isNotBlank()) lastStreet else "Phnom Penh street"
        if (steps.isEmpty()) {
            steps.add(RouteStep("Head along $firstStreet", firstStreet, totalMeters, 0))
        }
        steps.add(RouteStep("Arrive at $destName", destName, max(0f, segAccum), max(0, n - 1)))

        return ActiveRoute(
            originName = originName,
            destName = destName,
            originLat = originLat,
            originLon = originLon,
            destLat = destLat,
            destLon = destLon,
            mode = mode,
            waypointsX = ptsX,
            waypointsZ = ptsZ,
            waypointsLat = lats,
            waypointsLon = lons,
            steps = steps,
            totalMeters = totalMeters,
            sourceLabel = sourceLabel
        )
    }
}

object GoogleMapsApiClient {
    fun hasValidKey(apiKey: String): Boolean {
        val trimmed = apiKey.trim()
        return trimmed.isNotEmpty() && trimmed != "MAPS_API_KEY_DEFAULT_VALUE"
    }

    fun searchPlacesOnline(query: String, apiKey: String): List<PlaceEntry> {
        if (!hasValidKey(apiKey) || query.isBlank()) return emptyList()
        return try {
            val encoded = URLEncoder.encode("$query Phnom Penh Cambodia", "UTF-8")
            val urlStr = "https://maps.googleapis.com/maps/api/place/textsearch/json" +
                "?query=$encoded&location=11.5564,104.9282&radius=14000&key=$apiKey"
            val json = httpGetJson(urlStr) ?: return emptyList()
            val results = json.optJSONArray("results") ?: return emptyList()
            val out = ArrayList<PlaceEntry>(min(12, results.length()))
            val mPerDegLat = 110574.0
            val mPerDegLon = 111320.0 * cos(11.5564 * Math.PI / 180.0)
            for (i in 0 until min(12, results.length())) {
                val item = results.optJSONObject(i) ?: continue
                val name = item.optString("name").trim()
                if (name.isEmpty()) continue
                val addr = item.optString("formatted_address").ifBlank { "Google Maps • Phnom Penh" }
                val loc = item.optJSONObject("geometry")?.optJSONObject("location") ?: continue
                val lat = loc.optDouble("lat", Double.NaN)
                val lon = loc.optDouble("lng", Double.NaN)
                if (!lat.isFinite() || !lon.isFinite()) continue
                val wx = ((lon - 104.9282) * mPerDegLon).toFloat()
                val wz = ((11.5564 - lat) * mPerDegLat).toFloat()
                out.add(
                    PlaceEntry(
                        id = "gmap_${item.optString("place_id", "$i")}",
                        name = name,
                        subtitle = addr,
                        lat = lat,
                        lon = lon,
                        wx = wx,
                        wz = wz,
                        category = PlaceCategory.CUSTOM
                    )
                )
            }
            out
        } catch (_: Exception) {
            emptyList()
        }
    }

    fun fetchGoogleDirections(
        originLat: Double,
        originLon: Double,
        destLat: Double,
        destLon: Double,
        originName: String,
        destName: String,
        mode: TravelMode,
        map: MapData,
        apiKey: String
    ): ActiveRoute? {
        if (!hasValidKey(apiKey)) return null
        return try {
            val modeParam = if (mode == TravelMode.WALKING) "walking" else "driving"
            val urlStr = "https://maps.googleapis.com/maps/api/directions/json" +
                "?origin=$originLat,$originLon&destination=$destLat,$destLon&mode=$modeParam&key=$apiKey"
            val json = httpGetJson(urlStr) ?: return null
            if (json.optString("status") != "OK") return null
            val routes = json.optJSONArray("routes") ?: return null
            if (routes.length() == 0) return null
            val routeObj = routes.getJSONObject(0)
            val poly = routeObj.optJSONObject("overview_polyline")?.optString("points").orEmpty()
            if (poly.isEmpty()) return null
            val decoded = decodePolyline(poly)
            if (decoded.size < 2) return null

            val n = decoded.size
            val ptsX = FloatArray(n)
            val ptsZ = FloatArray(n)
            val ptsLat = DoubleArray(n)
            val ptsLon = DoubleArray(n)
            val xz = FloatArray(2)
            var totalMeters = 0f
            for (i in 0 until n) {
                val (la, lo) = decoded[i]
                map.worldFromLatLon(la, lo, xz)
                ptsX[i] = xz[0]
                ptsZ[i] = xz[1]
                ptsLat[i] = la
                ptsLon[i] = lo
                if (i > 0) totalMeters += hypot(ptsX[i] - ptsX[i - 1], ptsZ[i] - ptsZ[i - 1])
            }

            val steps = ArrayList<RouteStep>()
            val legs = routeObj.optJSONArray("legs")
            if (legs != null && legs.length() > 0) {
                val leg = legs.getJSONObject(0)
                val distObj = leg.optJSONObject("distance")
                if (distObj != null) {
                    val apiDist = distObj.optDouble("value", totalMeters.toDouble()).toFloat()
                    if (apiDist > 1f) totalMeters = apiDist
                }
                val rawSteps = leg.optJSONArray("steps")
                if (rawSteps != null) {
                    for (si in 0 until rawSteps.length()) {
                        val st = rawSteps.optJSONObject(si) ?: continue
                        val html = st.optString("html_instructions")
                        val clean = html.replace(Regex("<[^>]*>"), " ").replace(Regex("\\s+"), " ").trim()
                        val dMeters = st.optJSONObject("distance")?.optDouble("value", 0.0)?.toFloat() ?: 0f
                        val sl = st.optJSONObject("start_location")
                        var closestIdx = 0
                        if (sl != null) {
                            map.worldFromLatLon(sl.optDouble("lat"), sl.optDouble("lng"), xz)
                            var bestD2 = Float.MAX_VALUE
                            for (wi in 0 until n) {
                                val dx = ptsX[wi] - xz[0]
                                val dz = ptsZ[wi] - xz[1]
                                val d2 = dx * dx + dz * dz
                                if (d2 < bestD2) {
                                    bestD2 = d2
                                    closestIdx = wi
                                }
                            }
                        }
                        if (clean.isNotEmpty()) {
                            steps.add(RouteStep(clean, clean, dMeters, closestIdx))
                        }
                    }
                }
            }
            if (steps.isEmpty()) {
                steps.add(RouteStep("Follow Google Maps route to $destName", destName, totalMeters, 0))
            }
            ActiveRoute(
                originName = originName,
                destName = destName,
                originLat = originLat,
                originLon = originLon,
                destLat = destLat,
                destLon = destLon,
                mode = mode,
                waypointsX = ptsX,
                waypointsZ = ptsZ,
                waypointsLat = ptsLat,
                waypointsLon = ptsLon,
                steps = steps,
                totalMeters = totalMeters,
                sourceLabel = "Google Maps"
            )
        } catch (_: Exception) {
            null
        }
    }

    private fun httpGetJson(urlStr: String): JSONObject? {
        val conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
            connectTimeout = 5000
            readTimeout = 5000
            requestMethod = "GET"
        }
        return try {
            if (conn.responseCode != 200) return null
            BufferedReader(InputStreamReader(conn.inputStream)).use { br ->
                JSONObject(br.readText())
            }
        } finally {
            conn.disconnect()
        }
    }

    fun decodePolyline(encoded: String): List<Pair<Double, Double>> {
        val path = ArrayList<Pair<Double, Double>>()
        var index = 0
        var lat = 0
        var lng = 0
        while (index < encoded.length) {
            var result = 1
            var shift = 0
            var b: Int
            do {
                b = encoded[index++].code - 63 - 1
                result += b shl shift
                shift += 5
            } while (b >= 0x1f && index < encoded.length)
            lat += if ((result and 1) != 0) (result shr 1).inv() else (result shr 1)

            if (index >= encoded.length) break
            result = 1
            shift = 0
            do {
                b = encoded[index++].code - 63 - 1
                result += b shl shift
                shift += 5
            } while (b >= 0x1f && index < encoded.length)
            lng += if ((result and 1) != 0) (result shr 1).inv() else (result shr 1)

            path.add((lat * 1e-5) to (lng * 1e-5))
        }
        return path
    }
}

data class LiveAreaResult(
    val footprints: List<LiveBuildingFootprint>,
    val places: List<PlaceEntry>
)

object OsmLiveClient {
    private const val USER_AGENT = "PhnomPenhDrive/1.0 (Android)"

    fun searchPhnomPenhLive(query: String, map: MapData): List<PlaceEntry> {
        val trimmed = query.trim()
        if (trimmed.length < 2) return emptyList()
        return try {
            val encoded = URLEncoder.encode("$trimmed Phnom Penh", "UTF-8")
            val urlStr = "https://nominatim.openstreetmap.org/search" +
                "?q=$encoded&format=jsonv2&addressdetails=1&limit=12&bounded=1&viewbox=104.84,11.63,104.99,11.50"
            val body = httpGetText(urlStr, 5500) ?: return emptyList()
            parseNominatimJson(body, map)
        } catch (_: Exception) {
            emptyList()
        }
    }

    fun parseNominatimJson(jsonArrayStr: String, map: MapData): List<PlaceEntry> {
        return try {
            val arr = JSONArray(jsonArrayStr)
            val out = ArrayList<PlaceEntry>(min(12, arr.length()))
            val xz = FloatArray(2)
            for (i in 0 until min(12, arr.length())) {
                val item = arr.optJSONObject(i) ?: continue
                val lat = item.optString("lat").toDoubleOrNull() ?: item.optDouble("lat", Double.NaN)
                val lon = item.optString("lon").toDoubleOrNull() ?: item.optDouble("lon", Double.NaN)
                if (!lat.isFinite() || !lon.isFinite()) continue
                val displayName = item.optString("display_name").trim()
                val shortName = item.optString("name").trim().ifBlank {
                    displayName.substringBefore(',').trim()
                }
                if (shortName.isEmpty()) continue
                val subtitle = displayName.substringAfter(',', "").trim()
                    .take(68)
                    .ifBlank { "Phnom Penh • Live Map" }
                val cls = item.optString("class").lowercase()
                val type = item.optString("type").lowercase()
                val cat = when {
                    type.contains("temple") || type.contains("worship") -> PlaceCategory.PAGODA
                    type.contains("market") || cls == "shop" -> PlaceCategory.MARKET
                    cls == "highway" -> PlaceCategory.STREET
                    else -> PlaceCategory.LANDMARK
                }
                map.worldFromLatLon(lat, lon, xz)
                out.add(
                    PlaceEntry(
                        id = "osm_${item.optString("place_id", "$i")}",
                        name = shortName,
                        subtitle = subtitle,
                        lat = lat,
                        lon = lon,
                        wx = xz[0],
                        wz = xz[1],
                        category = cat
                    )
                )
            }
            out
        } catch (_: Exception) {
            emptyList()
        }
    }

    fun fetchLiveBuildingsAround(
        lat: Double,
        lon: Double,
        map: MapData,
        radiusMeters: Int = 220
    ): LiveAreaResult {
        return try {
            val ql = "[out:json][timeout:8];(" +
                "way[\"building\"](around:$radiusMeters,$lat,$lon);" +
                "node[\"name\"](around:$radiusMeters,$lat,$lon);" +
                "way[\"name\"][\"amenity\"](around:$radiusMeters,$lat,$lon);" +
                ");out body geom;"
            val encoded = URLEncoder.encode(ql, "UTF-8")
            val urlStr = "https://overpass-api.de/api/interpreter?data=$encoded"
            val body = httpGetText(urlStr, 8000) ?: return LiveAreaResult(emptyList(), emptyList())
            parseOverpassJson(body, map)
        } catch (_: Exception) {
            LiveAreaResult(emptyList(), emptyList())
        }
    }

    fun parseOverpassJson(jsonStr: String, map: MapData): LiveAreaResult {
        return try {
            val root = JSONObject(jsonStr)
            val elements = root.optJSONArray("elements") ?: return LiveAreaResult(emptyList(), emptyList())
            val footprints = ArrayList<LiveBuildingFootprint>(min(220, elements.length()))
            val places = ArrayList<PlaceEntry>(64)
            val xz = FloatArray(2)
            val seenPlaces = HashSet<String>()

            for (i in 0 until elements.length()) {
                val el = elements.optJSONObject(i) ?: continue
                val type = el.optString("type")
                val tags = el.optJSONObject("tags")
                val elName = tags?.optString("name")?.trim().orEmpty()

                if (type == "node") {
                    if (elName.isEmpty()) continue
                    val lat = el.optDouble("lat", Double.NaN)
                    val lon = el.optDouble("lon", Double.NaN)
                    if (!lat.isFinite() || !lon.isFinite()) continue
                    val key = elName.lowercase()
                    if (!seenPlaces.add(key)) continue
                    map.worldFromLatLon(lat, lon, xz)
                    val shopTag = tags?.optString("shop").orEmpty()
                    val amenTag = tags?.optString("amenity").orEmpty()
                    val cat = when {
                        amenTag.contains("worship") -> PlaceCategory.PAGODA
                        shopTag.isNotEmpty() || amenTag == "marketplace" -> PlaceCategory.MARKET
                        else -> PlaceCategory.CUSTOM
                    }
                    val street = tags?.optString("addr:street").orEmpty()
                        .ifBlank { map.nearestRoadName(xz[0], xz[1], 45f) }
                        .ifBlank { amenTag.ifBlank { shopTag }.ifBlank { "Phnom Penh" } }
                    places.add(
                        PlaceEntry(
                            id = "ovp_n_${el.optLong("id", i.toLong())}",
                            name = elName,
                            subtitle = street,
                            lat = lat,
                            lon = lon,
                            wx = xz[0],
                            wz = xz[1],
                            category = cat
                        )
                    )
                    continue
                }

                val geom = el.optJSONArray("geometry") ?: continue
                var nPts = geom.length()
                if (nPts < 3) continue
                val firstPt = geom.optJSONObject(0)
                val lastPt = geom.optJSONObject(nPts - 1)
                if (firstPt != null && lastPt != null && nPts > 3) {
                    val dLat = abs(firstPt.optDouble("lat") - lastPt.optDouble("lat"))
                    val dLon = abs(firstPt.optDouble("lon") - lastPt.optDouble("lon"))
                    if (dLat < 1e-6 && dLon < 1e-6) nPts--
                }
                if (nPts < 3) continue

                val latArr = DoubleArray(nPts)
                val lonArr = DoubleArray(nPts)
                var latSum = 0.0
                var lonSum = 0.0
                var valid = true
                for (k in 0 until nPts) {
                    val pt = geom.optJSONObject(k)
                    val la = pt?.optDouble("lat", Double.NaN) ?: Double.NaN
                    val lo = pt?.optDouble("lon", Double.NaN) ?: Double.NaN
                    if (!la.isFinite() || !lo.isFinite()) {
                        valid = false
                        break
                    }
                    latArr[k] = la
                    lonArr[k] = lo
                    latSum += la
                    lonSum += lo
                }
                if (!valid) continue

                val bTag = tags?.optString("building")?.lowercase().orEmpty()
                val shopTag = tags?.optString("shop")?.lowercase().orEmpty()
                val amenTag = tags?.optString("amenity")?.lowercase().orEmpty()
                val levels = tags?.optString("building:levels")?.toIntOrNull()?.coerceIn(1, 90)
                    ?: when {
                        bTag == "apartments" || bTag == "hotel" -> 5
                        bTag == "commercial" || bTag == "office" -> 4
                        bTag == "house" || bTag == "detached" -> 2
                        else -> 3
                    }
                val parsedHeight = tags?.optString("height")
                    ?.replace("m", "", ignoreCase = true)
                    ?.trim()
                    ?.toFloatOrNull()
                val height = parsedHeight?.coerceIn(3.5f, 360f) ?: (levels * 3.4f + 0.6f)

                if (bTag.isNotEmpty() && footprints.size < 220) {
                    val kind = when {
                        shopTag.isNotEmpty() || bTag == "retail" || bTag == "commercial" -> BuildingKind.SHOP
                        bTag == "apartments" -> BuildingKind.APARTMENT
                        bTag == "hotel" -> BuildingKind.HOTEL
                        bTag == "school" || bTag == "university" || amenTag == "school" -> BuildingKind.SCHOOL
                        bTag == "temple" || amenTag == "place_of_worship" -> BuildingKind.TEMPLE
                        bTag == "government" || bTag == "office" -> BuildingKind.GOVERNMENT
                        bTag == "industrial" || bTag == "warehouse" -> BuildingKind.INDUSTRIAL
                        else -> BuildingKind.RESIDENTIAL
                    }
                    footprints.add(
                        LiveBuildingFootprint(
                            name = elName,
                            kind = kind,
                            levels = levels,
                            height = height,
                            latPts = latArr,
                            lonPts = lonArr
                        )
                    )
                }

                if (elName.isNotEmpty() && seenPlaces.add(elName.lowercase())) {
                    val cLat = latSum / nPts
                    val cLon = lonSum / nPts
                    map.worldFromLatLon(cLat, cLon, xz)
                    val cat = when {
                        amenTag.contains("worship") -> PlaceCategory.PAGODA
                        shopTag.isNotEmpty() || bTag == "retail" -> PlaceCategory.MARKET
                        else -> PlaceCategory.LANDMARK
                    }
                    places.add(
                        PlaceEntry(
                            id = "ovp_w_${el.optLong("id", i.toLong())}",
                            name = elName,
                            subtitle = map.nearestRoadName(xz[0], xz[1], 45f).ifBlank { "Phnom Penh" },
                            lat = cLat,
                            lon = cLon,
                            wx = xz[0],
                            wz = xz[1],
                            category = cat
                        )
                    )
                }
            }
            LiveAreaResult(footprints, places)
        } catch (_: Exception) {
            LiveAreaResult(emptyList(), emptyList())
        }
    }

    private fun httpGetText(urlStr: String, timeoutMs: Int): String? {
        val conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
            connectTimeout = timeoutMs
            readTimeout = timeoutMs
            requestMethod = "GET"
            setRequestProperty("User-Agent", USER_AGENT)
            setRequestProperty("Accept", "application/json")
        }
        return try {
            if (conn.responseCode != 200) return null
            BufferedReader(InputStreamReader(conn.inputStream)).use { it.readText() }
        } finally {
            conn.disconnect()
        }
    }
}

