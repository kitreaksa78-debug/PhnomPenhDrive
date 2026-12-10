package com.phnompenh.drive.ui

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.DirectionsWalk
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Apartment
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.DirectionsCar
import androidx.compose.material.icons.filled.Layers
import androidx.compose.material.icons.filled.LocationOn
import androidx.compose.material.icons.filled.MyLocation
import androidx.compose.material.icons.filled.Navigation
import androidx.compose.material.icons.filled.Remove
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Streetview
import androidx.compose.material.icons.filled.SwapVert
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import com.google.android.gms.maps.CameraUpdateFactory
import com.google.android.gms.maps.StreetViewPanoramaView
import com.google.android.gms.maps.model.BitmapDescriptorFactory
import com.google.android.gms.maps.model.CameraPosition
import com.google.android.gms.maps.model.LatLng
import com.google.maps.android.compose.GoogleMap
import com.google.maps.android.compose.MapProperties
import com.google.maps.android.compose.MapType
import com.google.maps.android.compose.MapUiSettings
import com.google.maps.android.compose.Marker
import com.google.maps.android.compose.MarkerState
import com.google.maps.android.compose.Polyline
import com.google.maps.android.compose.rememberCameraPositionState
import com.phnompenh.drive.BuildConfig
import com.phnompenh.drive.R
import com.phnompenh.drive.engine.ActiveRoute
import com.phnompenh.drive.engine.GoogleMapsApiClient
import com.phnompenh.drive.engine.LiveBuildingFootprint
import com.phnompenh.drive.engine.MapData
import com.phnompenh.drive.engine.OsmLiveClient
import com.phnompenh.drive.engine.PlaceCatalog
import com.phnompenh.drive.engine.PlaceCategory
import com.phnompenh.drive.engine.PlaceEntry
import com.phnompenh.drive.engine.RoadClass
import com.phnompenh.drive.engine.TravelMode
import com.phnompenh.drive.gl.NavSnapshot
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.util.Locale
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

private enum class MapProviderTab {
    GOOGLE_MAPS,
    STREET_VECTOR
}

private enum class SheetTaskMode {
    LIVE_EXPLORE,
    ROUTE_PLANNER
}

private enum class EditingField {
    NONE,
    ORIGIN,
    DESTINATION
}

@Composable
fun GoogleMapRouteSheet(
    navSnapshot: NavSnapshot,
    mapData: MapData?,
    placesCatalog: List<PlaceEntry>,
    initialRoute: ActiveRoute?,
    computeOfflineRoute: (Double, Double, Double, Double, String, String, TravelMode) -> ActiveRoute,
    onInjectLiveBuildings: (List<LiveBuildingFootprint>, ((Int) -> Unit)?) -> Unit,
    onStartRoute: (ActiveRoute, Boolean, Boolean) -> Unit,
    onTeleportTo: (Double, Double, Boolean) -> Unit,
    onClearRoute: () -> Unit,
    onClose: () -> Unit
) {
    val context = LocalContext.current
    val hasLiveGoogleKey = remember { GoogleMapsApiClient.hasValidKey(BuildConfig.MAPS_API_KEY) }

    var providerTab by remember(hasLiveGoogleKey) {
        mutableStateOf(if (hasLiveGoogleKey) MapProviderTab.GOOGLE_MAPS else MapProviderTab.STREET_VECTOR)
    }
    var taskMode by remember { mutableStateOf(SheetTaskMode.LIVE_EXPLORE) }
    var pegmanMode by remember { mutableStateOf(false) }
    var showEmbeddedStreetView by remember { mutableStateOf(false) }
    var googleMapType by remember { mutableStateOf(MapType.HYBRID) }

    val currentOriginDefault = remember(navSnapshot.lat, navSnapshot.lon, navSnapshot.currentStreet) {
        PlaceEntry(
            id = "current_pos",
            name = navSnapshot.currentStreet.ifBlank { "ទីតាំងបច្ចុប្បន្ន • Current Location" },
            subtitle = String.format(Locale.US, "%.5f, %.5f", navSnapshot.lat, navSnapshot.lon),
            lat = navSnapshot.lat,
            lon = navSnapshot.lon,
            wx = navSnapshot.wx,
            wz = navSnapshot.wz,
            category = PlaceCategory.CUSTOM
        )
    }
    val defaultDest = remember(placesCatalog) {
        placesCatalog.getOrNull(1) ?: PlaceEntry(
            id = "royal_palace",
            name = "ព្រះបរមរាជវាំង • Royal Palace",
            subtitle = "Samdech Sothearos Blvd",
            lat = 11.56332,
            lon = 104.93118,
            wx = 320f,
            wz = -765f,
            category = PlaceCategory.LANDMARK
        )
    }

    var selectedSpot by remember {
        mutableStateOf(
            if (initialRoute != null) {
                PlaceEntry(
                    id = "init_dest",
                    name = initialRoute.destName,
                    subtitle = String.format(Locale.US, "%.5f, %.5f", initialRoute.destLat, initialRoute.destLon),
                    lat = initialRoute.destLat,
                    lon = initialRoute.destLon,
                    wx = initialRoute.waypointsX.lastOrNull() ?: defaultDest.wx,
                    wz = initialRoute.waypointsZ.lastOrNull() ?: defaultDest.wz,
                    category = PlaceCategory.CUSTOM
                )
            } else {
                placesCatalog.firstOrNull() ?: defaultDest
            }
        )
    }
    var originPlace by remember { mutableStateOf(currentOriginDefault) }
    var destPlace by remember { mutableStateOf(selectedSpot) }

    var travelMode by remember { mutableStateOf(initialRoute?.mode ?: TravelMode.WALKING) }
    var teleportToOrigin by remember { mutableStateOf(false) }
    var editingField by remember { mutableStateOf(EditingField.NONE) }
    var searchQuery by remember { mutableStateOf("") }
    var liveSearchResults by remember { mutableStateOf<List<PlaceEntry>>(emptyList()) }
    var nearbyLivePois by remember { mutableStateOf<List<PlaceEntry>>(emptyList()) }
    var searchingOnline by remember { mutableStateOf(false) }

    var syncingBuildings by remember { mutableStateOf(false) }
    var lastSyncedBuildingCount by remember { mutableIntStateOf(0) }
    var totalLiveAdded by remember { mutableIntStateOf(0) }
    var lastSyncedKey by remember { mutableStateOf("") }
    var mapFocusVersion by remember { mutableIntStateOf(0) }

    var previewRoute by remember { mutableStateOf(initialRoute) }
    var routingBusy by remember { mutableStateOf(false) }

    // Live Phnom Penh search via Nominatim OSM + Google Places
    LaunchedEffect(searchQuery, mapData) {
        val q = searchQuery.trim()
        if (q.length < 2 || mapData == null) {
            liveSearchResults = emptyList()
            searchingOnline = false
            return@LaunchedEffect
        }
        searchingOnline = true
        delay(280)
        val results = withContext(Dispatchers.IO) {
            val gPlaces = if (hasLiveGoogleKey) {
                GoogleMapsApiClient.searchPlacesOnline(q, BuildConfig.MAPS_API_KEY)
            } else {
                emptyList()
            }
            val osmPlaces = OsmLiveClient.searchPhnomPenhLive(q, mapData)
            (gPlaces + osmPlaces).distinctBy { it.name.lowercase() }
        }
        liveSearchResults = results
        searchingOnline = false
    }

    // Automatically fetch real OSM building footprints & POIs around the selected spot/Pegman drop
    LaunchedEffect(selectedSpot.lat, selectedSpot.lon, mapData) {
        val m = mapData ?: return@LaunchedEffect
        val syncKey = String.format(Locale.US, "%.4f,%.4f", selectedSpot.lat, selectedSpot.lon)
        if (syncKey == lastSyncedKey) return@LaunchedEffect
        lastSyncedKey = syncKey
        syncingBuildings = true
        val area = withContext(Dispatchers.IO) {
            OsmLiveClient.fetchLiveBuildingsAround(selectedSpot.lat, selectedSpot.lon, m, radiusMeters = 220)
        }
        nearbyLivePois = area.places
        if (area.footprints.isNotEmpty()) {
            onInjectLiveBuildings(area.footprints) { added ->
                lastSyncedBuildingCount = area.footprints.size
                totalLiveAdded += added
                syncingBuildings = false
            }
        } else {
            lastSyncedBuildingCount = 0
            syncingBuildings = false
        }
    }

    // Recompute A -> B route when in route mode
    LaunchedEffect(taskMode, originPlace.lat, originPlace.lon, destPlace.lat, destPlace.lon, travelMode, mapData) {
        val m = mapData ?: return@LaunchedEffect
        if (taskMode != SheetTaskMode.ROUTE_PLANNER && initialRoute == null) return@LaunchedEffect
        routingBusy = true
        val computed = withContext(Dispatchers.IO) {
            val googleRoute = if (hasLiveGoogleKey) {
                GoogleMapsApiClient.fetchGoogleDirections(
                    originLat = originPlace.lat,
                    originLon = originPlace.lon,
                    destLat = destPlace.lat,
                    destLon = destPlace.lon,
                    originName = originPlace.name,
                    destName = destPlace.name,
                    mode = travelMode,
                    map = m,
                    apiKey = BuildConfig.MAPS_API_KEY
                )
            } else {
                null
            }
            googleRoute ?: computeOfflineRoute(
                originPlace.lat,
                originPlace.lon,
                destPlace.lat,
                destPlace.lon,
                originPlace.name,
                destPlace.name,
                travelMode
            )
        }
        previewRoute = computed
        routingBusy = false
    }

    val filteredPlaces = remember(placesCatalog, liveSearchResults, nearbyLivePois, searchQuery) {
        val local = PlaceCatalog.search(placesCatalog, searchQuery, 20)
        val pool = if (searchQuery.isBlank()) {
            nearbyLivePois + local
        } else {
            liveSearchResults + nearbyLivePois + local
        }
        pool.distinctBy { it.name.lowercase() }.take(28)
    }

    fun openExternalStreetView(lat: Double, lon: Double) {
        val uri = Uri.parse("google.streetview:cbll=$lat,$lon")
        val intent = Intent(Intent.ACTION_VIEW, uri).apply {
            setPackage("com.google.android.apps.maps")
        }
        try {
            context.startActivity(intent)
        } catch (_: Exception) {
            val webUri = Uri.parse("https://www.google.com/maps/@?api=1&map_action=pano&viewpoint=$lat,$lon")
            runCatching { context.startActivity(Intent(Intent.ACTION_VIEW, webUri)) }
        }
    }

    fun selectPointFromLatLon(lat: Double, lon: Double, isPegmanDrop: Boolean) {
        val xz = FloatArray(2)
        mapData?.worldFromLatLon(lat, lon, xz)
        val street = mapData?.nearestRoadName(xz[0], xz[1], 55f).orEmpty()
        val label = when {
            isPegmanDrop && street.isNotBlank() -> "Street View • $street"
            street.isNotBlank() -> street
            else -> String.format(Locale.US, "Phnom Penh %.4f, %.4f", lat, lon)
        }
        val picked = PlaceEntry(
            id = "pin_${lat}_${lon}",
            name = label,
            subtitle = String.format(Locale.US, "%.5f, %.5f", lat, lon),
            lat = lat,
            lon = lon,
            wx = xz[0],
            wz = xz[1],
            category = PlaceCategory.CUSTOM
        )
        selectedSpot = picked
        if (taskMode == SheetTaskMode.ROUTE_PLANNER) {
            if (editingField == EditingField.ORIGIN) {
                originPlace = picked
                teleportToOrigin = true
                editingField = EditingField.NONE
            } else {
                destPlace = picked
                editingField = EditingField.NONE
            }
        } else {
            destPlace = picked
            if (isPegmanDrop) {
                if (hasLiveGoogleKey) {
                    showEmbeddedStreetView = true
                }
            }
        }
        mapFocusVersion++
    }

    fun selectPlaceEntry(p: PlaceEntry) {
        selectedSpot = p
        if (taskMode == SheetTaskMode.ROUTE_PLANNER) {
            if (editingField == EditingField.ORIGIN) {
                originPlace = p
                teleportToOrigin = true
            } else {
                destPlace = p
            }
            editingField = EditingField.NONE
        } else {
            destPlace = p
        }
        searchQuery = ""
        mapFocusVersion++
    }

    Surface(
        modifier = Modifier
            .fillMaxSize()
            .background(Color(0xE80A0E16))
            .safeDrawingPadding()
            .padding(10.dp),
        shape = RoundedCornerShape(18.dp),
        color = Color(0xF5111722),
        tonalElevation = 8.dp
    ) {
        BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
            val sideBySide = maxWidth >= 600.dp

            val mapPane: @Composable (Modifier) -> Unit = { paneMod ->
                Box(
                    modifier = paneMod
                        .clip(RoundedCornerShape(14.dp))
                ) {
                    InteractiveMapPane(
                        providerTab = providerTab,
                        googleMapType = googleMapType,
                        hasLiveGoogleKey = hasLiveGoogleKey,
                        pegmanMode = pegmanMode,
                        showEmbeddedStreetView = showEmbeddedStreetView && hasLiveGoogleKey,
                        navSnapshot = navSnapshot,
                        mapData = mapData,
                        placesCatalog = placesCatalog,
                        selectedSpot = selectedSpot,
                        originPlace = originPlace,
                        destPlace = destPlace,
                        previewRoute = if (taskMode == SheetTaskMode.ROUTE_PLANNER) previewRoute else null,
                        showRouteMarkers = (taskMode == SheetTaskMode.ROUTE_PLANNER),
                        focusVersion = mapFocusVersion,
                        onTogglePegmanMode = {
                            pegmanMode = !pegmanMode
                            if (!pegmanMode) showEmbeddedStreetView = false
                        },
                        onCloseEmbeddedStreetView = { showEmbeddedStreetView = false },
                        onChangeGoogleMapType = {
                            googleMapType = when (googleMapType) {
                                MapType.HYBRID -> MapType.NORMAL
                                MapType.NORMAL -> MapType.SATELLITE
                                else -> MapType.HYBRID
                            }
                        },
                        onSelectPoint = { lat, lon ->
                            selectPointFromLatLon(lat, lon, pegmanMode)
                        },
                        onSelectLandmark = { p ->
                            if (pegmanMode) {
                                selectPointFromLatLon(p.lat, p.lon, true)
                            } else {
                                selectPlaceEntry(p)
                            }
                        },
                        onOpenExternalStreetView = {
                            openExternalStreetView(selectedSpot.lat, selectedSpot.lon)
                        }
                    )
                }
            }

            val sidebarPane: @Composable (Modifier) -> Unit = { sideMod ->
                LiveMapSidebar(
                    modifier = sideMod,
                    navSnapshot = navSnapshot,
                    hasLiveGoogleKey = hasLiveGoogleKey,
                    providerTab = providerTab,
                    onProviderTabChange = { providerTab = it },
                    taskMode = taskMode,
                    onTaskModeChange = { taskMode = it },
                    pegmanMode = pegmanMode,
                    onTogglePegmanMode = {
                        pegmanMode = !pegmanMode
                        if (!pegmanMode) showEmbeddedStreetView = false
                    },
                    selectedSpot = selectedSpot,
                    syncingBuildings = syncingBuildings,
                    lastSyncedBuildingCount = lastSyncedBuildingCount,
                    totalLiveAdded = totalLiveAdded,
                    originPlace = originPlace,
                    destPlace = destPlace,
                    travelMode = travelMode,
                    teleportToOrigin = teleportToOrigin,
                    editingField = editingField,
                    searchQuery = searchQuery,
                    searchingOnline = searchingOnline,
                    filteredPlaces = filteredPlaces,
                    previewRoute = previewRoute,
                    routingBusy = routingBusy,
                    placesCatalog = placesCatalog,
                    onEditField = { field ->
                        editingField = if (editingField == field) EditingField.NONE else field
                        searchQuery = ""
                    },
                    onSearchQueryChange = { searchQuery = it },
                    onPickPlace = ::selectPlaceEntry,
                    onUseCurrentOrigin = {
                        originPlace = currentOriginDefault
                        teleportToOrigin = false
                        editingField = EditingField.NONE
                    },
                    onSwapPoints = {
                        val tmp = originPlace
                        originPlace = destPlace
                        destPlace = tmp
                        teleportToOrigin = true
                    },
                    onModeChange = { travelMode = it },
                    onTeleportToggle = { teleportToOrigin = it },
                    onQuickPreset = { a, b ->
                        originPlace = a
                        destPlace = b
                        selectedSpot = b
                        teleportToOrigin = true
                        editingField = EditingField.NONE
                        mapFocusVersion++
                    },
                    onEnterSelectedSpot = { walk ->
                        onTeleportTo(selectedSpot.lat, selectedSpot.lon, walk)
                        onClose()
                    },
                    onOpenStreetView = {
                        if (hasLiveGoogleKey) {
                            pegmanMode = true
                            showEmbeddedStreetView = true
                        } else {
                            openExternalStreetView(selectedSpot.lat, selectedSpot.lon)
                        }
                    },
                    onStartRoute = { autoWalk ->
                        previewRoute?.let { r ->
                            onStartRoute(r, teleportToOrigin, autoWalk)
                            onClose()
                        }
                    },
                    onClearRoute = {
                        onClearRoute()
                        onClose()
                    },
                    onClose = onClose
                )
            }

            if (sideBySide) {
                Row(modifier = Modifier.fillMaxSize()) {
                    sidebarPane(
                        Modifier
                            .width(345.dp)
                            .fillMaxHeight()
                            .padding(12.dp)
                    )
                    mapPane(
                        Modifier
                            .weight(1f)
                            .fillMaxHeight()
                            .padding(top = 10.dp, end = 10.dp, bottom = 10.dp)
                    )
                }
            } else {
                Column(modifier = Modifier.fillMaxSize()) {
                    mapPane(
                        Modifier
                            .fillMaxWidth()
                            .weight(0.45f)
                            .padding(8.dp)
                    )
                    sidebarPane(
                        Modifier
                            .fillMaxWidth()
                            .weight(0.55f)
                            .padding(horizontal = 10.dp, vertical = 6.dp)
                    )
                }
            }
        }
    }
}

@Composable
private fun LiveMapSidebar(
    modifier: Modifier,
    navSnapshot: NavSnapshot,
    hasLiveGoogleKey: Boolean,
    providerTab: MapProviderTab,
    onProviderTabChange: (MapProviderTab) -> Unit,
    taskMode: SheetTaskMode,
    onTaskModeChange: (SheetTaskMode) -> Unit,
    pegmanMode: Boolean,
    onTogglePegmanMode: () -> Unit,
    selectedSpot: PlaceEntry,
    syncingBuildings: Boolean,
    lastSyncedBuildingCount: Int,
    totalLiveAdded: Int,
    originPlace: PlaceEntry,
    destPlace: PlaceEntry,
    travelMode: TravelMode,
    teleportToOrigin: Boolean,
    editingField: EditingField,
    searchQuery: String,
    searchingOnline: Boolean,
    filteredPlaces: List<PlaceEntry>,
    previewRoute: ActiveRoute?,
    routingBusy: Boolean,
    placesCatalog: List<PlaceEntry>,
    onEditField: (EditingField) -> Unit,
    onSearchQueryChange: (String) -> Unit,
    onPickPlace: (PlaceEntry) -> Unit,
    onUseCurrentOrigin: () -> Unit,
    onSwapPoints: () -> Unit,
    onModeChange: (TravelMode) -> Unit,
    onTeleportToggle: (Boolean) -> Unit,
    onQuickPreset: (PlaceEntry, PlaceEntry) -> Unit,
    onEnterSelectedSpot: (Boolean) -> Unit,
    onOpenStreetView: () -> Unit,
    onStartRoute: (Boolean) -> Unit,
    onClearRoute: () -> Unit,
    onClose: () -> Unit
) {
    Column(modifier = modifier) {
        // Header
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = "ភ្នំពេញ Live Map • ១០០%",
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.Bold,
                    color = Color.White,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
                Text(
                    text = when {
                        syncingBuildings -> "កំពុងទាញអគារ និងផ្ទះពិតពីផែនទី..."
                        totalLiveAdded > 0 -> "Live OSM Synced • +$totalLiveAdded អគារ/ផ្ទះពិត"
                        lastSyncedBuildingCount > 0 -> "Live Map Ready • $lastSyncedBuildingCount អគារនៅតំបន់នេះ"
                        else -> "Live Phnom Penh Search & Street View"
                    },
                    style = MaterialTheme.typography.labelSmall,
                    color = if (syncingBuildings) Color(0xFFFFD166) else Color(0xFF4CD964),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis
                )
            }
            IconButton(
                onClick = onClose,
                modifier = Modifier
                    .size(48.dp)
                    .testTag("close_google_map_button")
            ) {
                Icon(Icons.Default.Close, contentDescription = stringResource(R.string.gps_close_map), tint = Color.White)
            }
        }

        // Top mode tabs: Live Search & Street View vs Optional Route A -> B
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp)
        ) {
            FilterChip(
                selected = taskMode == SheetTaskMode.LIVE_EXPLORE,
                onClick = { onTaskModeChange(SheetTaskMode.LIVE_EXPLORE) },
                leadingIcon = { Icon(Icons.Default.Search, contentDescription = null, modifier = Modifier.size(16.dp)) },
                label = { Text("ស្វែងរក & Street View", maxLines = 1) },
                modifier = Modifier
                    .heightIn(min = 40.dp)
                    .testTag("tab_live_explore")
            )
            FilterChip(
                selected = taskMode == SheetTaskMode.ROUTE_PLANNER,
                onClick = { onTaskModeChange(SheetTaskMode.ROUTE_PLANNER) },
                leadingIcon = { Icon(Icons.Default.Navigation, contentDescription = null, modifier = Modifier.size(16.dp)) },
                label = { Text("ផ្លូវ A → B", maxLines = 1) },
                modifier = Modifier
                    .heightIn(min = 40.dp)
                    .testTag("tab_route_planner")
            )
            if (hasLiveGoogleKey) {
                FilterChip(
                    selected = providerTab == MapProviderTab.GOOGLE_MAPS,
                    onClick = {
                        onProviderTabChange(
                            if (providerTab == MapProviderTab.GOOGLE_MAPS) MapProviderTab.STREET_VECTOR else MapProviderTab.GOOGLE_MAPS
                        )
                    },
                    label = { Text("Satellite", maxLines = 1) },
                    modifier = Modifier.heightIn(min = 40.dp)
                )
            }
        }

        Spacer(modifier = Modifier.height(6.dp))

        if (taskMode == SheetTaskMode.LIVE_EXPLORE) {
            // Live Search Bar
            OutlinedTextField(
                value = searchQuery,
                onValueChange = onSearchQueryChange,
                modifier = Modifier
                    .fillMaxWidth()
                    .testTag("place_search_input"),
                singleLine = true,
                placeholder = {
                    Text(
                        "ស្វែងរកទីតាំង ផ្សារ ផ្លូវ ឬអគារនៅភ្នំពេញ…",
                        color = Color(0xFF8A96A8),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis
                    )
                },
                leadingIcon = { Icon(Icons.Default.Search, contentDescription = null, tint = Color(0xFF70B8FF)) },
                trailingIcon = {
                    if (searchingOnline) {
                        CircularProgressIndicator(modifier = Modifier.size(18.dp), strokeWidth = 2.dp)
                    } else if (searchQuery.isNotEmpty()) {
                        IconButton(onClick = { onSearchQueryChange("") }) {
                            Icon(Icons.Default.Close, contentDescription = "Clear search", tint = Color.White)
                        }
                    }
                },
                colors = OutlinedTextFieldDefaults.colors(
                    focusedTextColor = Color.White,
                    unfocusedTextColor = Color.White,
                    focusedBorderColor = Color(0xFF3A82F6),
                    unfocusedBorderColor = Color(0xFF2B3648)
                )
            )

            Spacer(modifier = Modifier.height(6.dp))

            // Selected Spot + Pegman Street View Card
            Card(
                modifier = Modifier.fillMaxWidth(),
                colors = CardDefaults.cardColors(containerColor = Color(0xFF172030)),
                shape = RoundedCornerShape(12.dp)
            ) {
                Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Icon(
                            imageVector = if (pegmanMode) Icons.Default.Streetview else Icons.Default.LocationOn,
                            contentDescription = null,
                            tint = if (pegmanMode) Color(0xFFFF9F1C) else Color(0xFF4CD964),
                            modifier = Modifier.size(20.dp)
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = selectedSpot.name,
                                color = Color.White,
                                style = MaterialTheme.typography.titleSmall,
                                fontWeight = FontWeight.Bold,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                            Text(
                                text = selectedSpot.subtitle,
                                color = Color(0xFF93A4BD),
                                style = MaterialTheme.typography.labelSmall,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis
                            )
                        }
                        if (syncingBuildings) {
                            CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                        } else if (lastSyncedBuildingCount > 0) {
                            Surface(
                                shape = RoundedCornerShape(8.dp),
                                color = Color(0xFF1F382E)
                            ) {
                                Row(
                                    modifier = Modifier.padding(horizontal = 6.dp, vertical = 3.dp),
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Icon(Icons.Default.Apartment, contentDescription = null, tint = Color(0xFF4CD964), modifier = Modifier.size(12.dp))
                                    Spacer(modifier = Modifier.width(3.dp))
                                    Text("$lastSyncedBuildingCount", color = Color(0xFF4CD964), style = MaterialTheme.typography.labelSmall)
                                }
                            }
                        }
                    }

                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Button(
                            onClick = { onEnterSelectedSpot(travelMode == TravelMode.WALKING) },
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 48.dp)
                                .testTag("enter_selected_spot_button"),
                            colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF1A73E8))
                        ) {
                            Icon(
                                imageVector = if (travelMode == TravelMode.WALKING) Icons.AutoMirrored.Filled.DirectionsWalk else Icons.Default.DirectionsCar,
                                contentDescription = null,
                                modifier = Modifier.size(18.dp)
                            )
                            Spacer(modifier = Modifier.width(6.dp))
                            Text("ចូលទីតាំងនេះ (100%)", fontWeight = FontWeight.Bold, maxLines = 1)
                        }
                        OutlinedButton(
                            onClick = onOpenStreetView,
                            modifier = Modifier
                                .heightIn(min = 48.dp)
                                .testTag("open_street_view_button")
                        ) {
                            Icon(Icons.Default.Streetview, contentDescription = stringResource(R.string.gps_street_view), tint = Color(0xFFFF9F1C), modifier = Modifier.size(18.dp))
                            Spacer(modifier = Modifier.width(4.dp))
                            Text("Street View", maxLines = 1, style = MaterialTheme.typography.labelMedium)
                        }
                    }

                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        FilterChip(
                            selected = pegmanMode,
                            onClick = onTogglePegmanMode,
                            leadingIcon = {
                                Icon(Icons.Default.Streetview, contentDescription = null, tint = Color(0xFFFF9F1C), modifier = Modifier.size(16.dp))
                            },
                            label = { Text(if (pegmanMode) "Pegman បើក" else "Pegman មើលផ្លូវ", maxLines = 1) },
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 40.dp)
                                .testTag("sidebar_pegman_chip")
                        )
                        FilterChip(
                            selected = travelMode == TravelMode.DRIVING,
                            onClick = {
                                onModeChange(if (travelMode == TravelMode.DRIVING) TravelMode.WALKING else TravelMode.DRIVING)
                            },
                            leadingIcon = {
                                Icon(
                                    if (travelMode == TravelMode.DRIVING) Icons.Default.DirectionsCar else Icons.AutoMirrored.Filled.DirectionsWalk,
                                    contentDescription = null,
                                    modifier = Modifier.size(16.dp)
                                )
                            },
                            label = { Text(if (travelMode == TravelMode.DRIVING) "ចូលដោយឡាន" else "ដើរចូល", maxLines = 1) },
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 40.dp)
                        )
                    }
                }
            }

            Spacer(modifier = Modifier.height(6.dp))
            Text(
                text = if (searchQuery.isBlank()) "ទីតាំងនៅជិត & កន្លែងល្បីភ្នំពេញ" else "លទ្ធផលស្វែងរក Live",
                style = MaterialTheme.typography.labelSmall,
                color = Color(0xFF91A0B8)
            )
            Spacer(modifier = Modifier.height(4.dp))

            LazyColumn(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f),
                verticalArrangement = Arrangement.spacedBy(4.dp)
            ) {
                items(filteredPlaces, key = { it.id }) { place ->
                    PlaceListRow(place = place, onClick = { onPickPlace(place) })
                }
            }
        } else {
            // Optional A -> B Route Planner Tab
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically
            ) {
                Column(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    LocationFieldCard(
                        label = "ចាប់ផ្ដើម (A)",
                        value = originPlace.name,
                        dotColor = Color(0xFF28CD41),
                        selected = editingField == EditingField.ORIGIN,
                        onClick = { onEditField(EditingField.ORIGIN) },
                        testTag = "origin_field_card"
                    )
                    LocationFieldCard(
                        label = "គោលដៅ (B)",
                        value = destPlace.name,
                        dotColor = Color(0xFFFF453A),
                        selected = editingField == EditingField.DESTINATION,
                        onClick = { onEditField(EditingField.DESTINATION) },
                        testTag = "destination_field_card"
                    )
                }
                Spacer(modifier = Modifier.width(4.dp))
                IconButton(
                    onClick = onSwapPoints,
                    modifier = Modifier
                        .size(48.dp)
                        .testTag("swap_origin_dest_button")
                ) {
                    Icon(Icons.Default.SwapVert, contentDescription = "Swap Origin and Destination", tint = Color(0xFF70B8FF))
                }
            }

            if (editingField != EditingField.NONE) {
                Spacer(modifier = Modifier.height(6.dp))
                OutlinedTextField(
                    value = searchQuery,
                    onValueChange = onSearchQueryChange,
                    modifier = Modifier
                        .fillMaxWidth()
                        .testTag("place_search_input"),
                    singleLine = true,
                    placeholder = {
                        Text(
                            if (editingField == EditingField.ORIGIN) "ស្វែងរកចំណុច (A)…" else "ស្វែងរកចំណុច (B)…",
                            color = Color(0xFF8A96A8)
                        )
                    },
                    leadingIcon = { Icon(Icons.Default.Search, contentDescription = null, tint = Color(0xFF70B8FF)) },
                    trailingIcon = {
                        if (searchingOnline) {
                            CircularProgressIndicator(modifier = Modifier.size(18.dp), strokeWidth = 2.dp)
                        } else if (searchQuery.isNotEmpty()) {
                            IconButton(onClick = { onSearchQueryChange("") }) {
                                Icon(Icons.Default.Close, contentDescription = "Clear search", tint = Color.White)
                            }
                        }
                    },
                    colors = OutlinedTextFieldDefaults.colors(
                        focusedTextColor = Color.White,
                        unfocusedTextColor = Color.White,
                        focusedBorderColor = Color(0xFF3A82F6),
                        unfocusedBorderColor = Color(0xFF2B3648)
                    )
                )
                if (editingField == EditingField.ORIGIN) {
                    Spacer(modifier = Modifier.height(4.dp))
                    OutlinedButton(
                        onClick = onUseCurrentOrigin,
                        modifier = Modifier
                            .fillMaxWidth()
                            .heightIn(min = 44.dp)
                    ) {
                        Icon(Icons.Default.MyLocation, contentDescription = null, modifier = Modifier.size(18.dp))
                        Spacer(modifier = Modifier.width(6.dp))
                        Text(
                            "ប្រើទីតាំងបច្ចុប្បន្ន (${String.format(Locale.US, "%.4f, %.4f", navSnapshot.lat, navSnapshot.lon)})",
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis
                        )
                    }
                }
                Spacer(modifier = Modifier.height(4.dp))
                LazyColumn(
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f),
                    verticalArrangement = Arrangement.spacedBy(4.dp)
                ) {
                    items(filteredPlaces, key = { it.id }) { place ->
                        PlaceListRow(place = place, onClick = { onPickPlace(place) })
                    }
                }
            } else {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f)
                        .verticalScroll(rememberScrollState()),
                    verticalArrangement = Arrangement.spacedBy(8.dp)
                ) {
                    Spacer(modifier = Modifier.height(2.dp))
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        FilterChip(
                            selected = travelMode == TravelMode.WALKING,
                            onClick = { onModeChange(TravelMode.WALKING) },
                            leadingIcon = { Icon(Icons.AutoMirrored.Filled.DirectionsWalk, contentDescription = null, modifier = Modifier.size(16.dp)) },
                            label = { Text("ដើរមើល") },
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 42.dp)
                        )
                        FilterChip(
                            selected = travelMode == TravelMode.DRIVING,
                            onClick = { onModeChange(TravelMode.DRIVING) },
                            leadingIcon = { Icon(Icons.Default.DirectionsCar, contentDescription = null, modifier = Modifier.size(16.dp)) },
                            label = { Text("បើកបរ") },
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 42.dp)
                        )
                    }

                    if (placesCatalog.size >= 19) {
                        Text(
                            text = "ផ្លូវពេញនិយម (Quick Routes)",
                            style = MaterialTheme.typography.labelSmall,
                            color = Color(0xFF91A0B8)
                        )
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .horizontalScroll(rememberScrollState()),
                            horizontalArrangement = Arrangement.spacedBy(6.dp)
                        ) {
                            val mon = placesCatalog[0]
                            val palace = placesCatalog[1]
                            val watPhnom = placesCatalog[3]
                            val market = placesCatalog[4]
                            val vattanac = placesCatalog[11]
                            val naga = placesCatalog[18]
                            QuickTourChip("វិមានឯករាជ្យ → ព្រះបរមរាជវាំង") { onQuickPreset(mon, palace) }
                            QuickTourChip("វត្តភ្នំ → វឌ្ឍនៈ") { onQuickPreset(watPhnom, vattanac) }
                            QuickTourChip("ផ្សារធំថ្មី → ព្រះបរមរាជវាំង") { onQuickPreset(market, palace) }
                            QuickTourChip("វិមានឯករាជ្យ → ណាហ្គាវើល") { onQuickPreset(mon, naga) }
                        }
                    }

                    Card(
                        modifier = Modifier.fillMaxWidth(),
                        colors = CardDefaults.cardColors(containerColor = Color(0xFF172030)),
                        shape = RoundedCornerShape(12.dp)
                    ) {
                        Column(modifier = Modifier.padding(10.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                            if (routingBusy) {
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    CircularProgressIndicator(modifier = Modifier.size(16.dp), strokeWidth = 2.dp)
                                    Spacer(modifier = Modifier.width(8.dp))
                                    Text("កំពុងគណនាផ្លូវ...", color = Color.White, style = MaterialTheme.typography.bodySmall)
                                }
                            } else if (previewRoute != null) {
                                val distStr = formatDistance(previewRoute.totalMeters)
                                val speedMps = if (travelMode == TravelMode.WALKING) 1.45f else 9.0f
                                val mins = max(1, (previewRoute.totalMeters / speedMps / 60f).toInt())
                                Row(
                                    modifier = Modifier.fillMaxWidth(),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Text(
                                        text = "$distStr • $mins នាទី",
                                        color = Color(0xFF5CB0FF),
                                        style = MaterialTheme.typography.titleSmall,
                                        fontWeight = FontWeight.Bold
                                    )
                                    Text(
                                        text = previewRoute.sourceLabel,
                                        color = Color(0xFF8AA0BA),
                                        style = MaterialTheme.typography.labelSmall
                                    )
                                }
                                previewRoute.steps.take(3).forEach { st ->
                                    Text(
                                        text = "• ${st.instruction}" + if (st.distanceMeters > 5f) " (${formatDistance(st.distanceMeters)})" else "",
                                        color = Color(0xFFD6DFED),
                                        style = MaterialTheme.typography.labelSmall,
                                        maxLines = 2,
                                        overflow = TextOverflow.Ellipsis
                                    )
                                }
                            }
                            FilterChip(
                                selected = teleportToOrigin,
                                onClick = { onTeleportToggle(!teleportToOrigin) },
                                label = { Text("ចាប់ផ្ដើមពីចំណុច (A)", style = MaterialTheme.typography.labelSmall) },
                                modifier = Modifier.heightIn(min = 38.dp)
                            )
                        }
                    }
                }

                Spacer(modifier = Modifier.height(6.dp))

                Button(
                    onClick = { onStartRoute(true) },
                    enabled = previewRoute != null && !routingBusy,
                    modifier = Modifier
                        .fillMaxWidth()
                        .heightIn(min = 48.dp)
                        .testTag("start_auto_walk_route_button"),
                    colors = ButtonDefaults.buttonColors(containerColor = Color(0xFF1A73E8))
                ) {
                    Icon(Icons.Default.Navigation, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(modifier = Modifier.width(6.dp))
                    Text(
                        if (travelMode == TravelMode.WALKING) "ដើរមើលពី A ទៅ B (Auto-Walk)" else "បើកបរពី A ទៅ B",
                        fontWeight = FontWeight.Bold,
                        maxLines = 1
                    )
                }

                Spacer(modifier = Modifier.height(6.dp))

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(6.dp)
                ) {
                    OutlinedButton(
                        onClick = { onStartRoute(false) },
                        enabled = previewRoute != null && !routingBusy,
                        modifier = Modifier
                            .weight(1f)
                            .heightIn(min = 46.dp)
                    ) {
                        Text("ដើរដោយខ្លួនឯង", maxLines = 1, style = MaterialTheme.typography.labelMedium)
                    }
                    if (navSnapshot.hasRoute) {
                        OutlinedButton(
                            onClick = onClearRoute,
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 46.dp)
                        ) {
                            Text("លុបផ្លូវ", maxLines = 1, color = Color(0xFFFF6B6B), style = MaterialTheme.typography.labelMedium)
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PlaceListRow(place: PlaceEntry, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .heightIn(min = 48.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(Color(0xFF1A2232))
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Icon(
            Icons.Default.LocationOn,
            contentDescription = null,
            tint = when (place.category) {
                PlaceCategory.PAGODA -> Color(0xFFF5B832)
                PlaceCategory.TOWER -> Color(0xFF54A8FF)
                PlaceCategory.MARKET -> Color(0xFFFF6E6E)
                else -> Color(0xFF4CD964)
            },
            modifier = Modifier.size(18.dp)
        )
        Spacer(modifier = Modifier.width(8.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(place.name, color = Color.White, style = MaterialTheme.typography.bodyMedium, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(place.subtitle, color = Color(0xFF8C9AB0), style = MaterialTheme.typography.labelSmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
private fun LocationFieldCard(
    label: String,
    value: String,
    dotColor: Color,
    selected: Boolean,
    onClick: () -> Unit,
    testTag: String
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .heightIn(min = 48.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(if (selected) Color(0xFF1F2B3F) else Color(0xFF18202E))
            .border(1.dp, if (selected) Color(0xFF3A82F6) else Color(0xFF283244), RoundedCornerShape(10.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 6.dp)
            .testTag(testTag),
        verticalAlignment = Alignment.CenterVertically
    ) {
        Box(
            modifier = Modifier
                .size(10.dp)
                .clip(CircleShape)
                .background(dotColor)
        )
        Spacer(modifier = Modifier.width(8.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(label, color = Color(0xFF8C9AB0), style = MaterialTheme.typography.labelSmall)
            Text(value, color = Color.White, style = MaterialTheme.typography.bodySmall, maxLines = 1, overflow = TextOverflow.Ellipsis)
        }
    }
}

@Composable
private fun QuickTourChip(title: String, onClick: () -> Unit) {
    FilterChip(
        selected = false,
        onClick = onClick,
        label = { Text(title, maxLines = 1, style = MaterialTheme.typography.labelSmall) },
        modifier = Modifier.heightIn(min = 38.dp)
    )
}

@Composable
private fun InteractiveMapPane(
    providerTab: MapProviderTab,
    googleMapType: MapType,
    hasLiveGoogleKey: Boolean,
    pegmanMode: Boolean,
    showEmbeddedStreetView: Boolean,
    navSnapshot: NavSnapshot,
    mapData: MapData?,
    placesCatalog: List<PlaceEntry>,
    selectedSpot: PlaceEntry,
    originPlace: PlaceEntry,
    destPlace: PlaceEntry,
    previewRoute: ActiveRoute?,
    showRouteMarkers: Boolean,
    focusVersion: Int,
    onTogglePegmanMode: () -> Unit,
    onCloseEmbeddedStreetView: () -> Unit,
    onChangeGoogleMapType: () -> Unit,
    onSelectPoint: (Double, Double) -> Unit,
    onSelectLandmark: (PlaceEntry) -> Unit,
    onOpenExternalStreetView: () -> Unit
) {
    val scope = rememberCoroutineScope()

    Box(modifier = Modifier.fillMaxSize()) {
        if (providerTab == MapProviderTab.GOOGLE_MAPS && hasLiveGoogleKey) {
            val selectedLatLng = LatLng(selectedSpot.lat, selectedSpot.lon)
            val originLatLng = LatLng(originPlace.lat, originPlace.lon)
            val destLatLng = LatLng(destPlace.lat, destPlace.lon)
            val playerLatLng = LatLng(navSnapshot.lat, navSnapshot.lon)
            val cameraState = rememberCameraPositionState {
                position = CameraPosition.fromLatLngZoom(selectedLatLng, 15.2f)
            }

            LaunchedEffect(focusVersion) {
                if (focusVersion > 0) {
                    cameraState.animate(CameraUpdateFactory.newLatLngZoom(selectedLatLng, 16.0f))
                }
            }

            GoogleMap(
                modifier = Modifier.fillMaxSize(),
                cameraPositionState = cameraState,
                properties = MapProperties(mapType = googleMapType, isBuildingEnabled = true),
                uiSettings = MapUiSettings(zoomControlsEnabled = true, compassEnabled = true, myLocationButtonEnabled = false),
                onMapClick = { latLng ->
                    onSelectPoint(latLng.latitude, latLng.longitude)
                }
            ) {
                Marker(
                    state = MarkerState(position = playerLatLng),
                    title = "You (${navSnapshot.currentStreet.ifBlank { "Phnom Penh" }})",
                    icon = BitmapDescriptorFactory.defaultMarker(BitmapDescriptorFactory.HUE_AZURE)
                )
                Marker(
                    state = MarkerState(position = selectedLatLng),
                    title = selectedSpot.name,
                    icon = BitmapDescriptorFactory.defaultMarker(
                        if (pegmanMode) BitmapDescriptorFactory.HUE_ORANGE else BitmapDescriptorFactory.HUE_RED
                    )
                )
                if (showRouteMarkers) {
                    Marker(
                        state = MarkerState(position = originLatLng),
                        title = "A: ${originPlace.name}",
                        icon = BitmapDescriptorFactory.defaultMarker(BitmapDescriptorFactory.HUE_GREEN)
                    )
                    Marker(
                        state = MarkerState(position = destLatLng),
                        title = "B: ${destPlace.name}",
                        icon = BitmapDescriptorFactory.defaultMarker(BitmapDescriptorFactory.HUE_RED)
                    )
                }
                if (previewRoute != null && previewRoute.waypointsLat.size >= 2) {
                    val polyPoints = remember(previewRoute) {
                        List(previewRoute.waypointsLat.size) { i ->
                            LatLng(previewRoute.waypointsLat[i], previewRoute.waypointsLon[i])
                        }
                    }
                    Polyline(
                        points = polyPoints,
                        color = Color(0xFF1A73E8),
                        width = 12f
                    )
                }
            }

            Row(
                modifier = Modifier
                    .align(Alignment.TopEnd)
                    .padding(10.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp)
            ) {
                Surface(
                    shape = RoundedCornerShape(20.dp),
                    color = Color(0xDC111722),
                    modifier = Modifier.heightIn(min = 48.dp)
                ) {
                    Row(
                        modifier = Modifier
                            .clickable(onClick = onChangeGoogleMapType)
                            .padding(horizontal = 12.dp, vertical = 10.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Icon(Icons.Default.Layers, contentDescription = "Switch Map Layer", tint = Color.White, modifier = Modifier.size(18.dp))
                        Spacer(modifier = Modifier.width(6.dp))
                        Text(
                            when (googleMapType) {
                                MapType.HYBRID -> "Hybrid"
                                MapType.SATELLITE -> "Satellite"
                                else -> "Map"
                            },
                            color = Color.White,
                            style = MaterialTheme.typography.labelMedium
                        )
                    }
                }
                Surface(
                    shape = CircleShape,
                    color = Color(0xDC111722),
                    modifier = Modifier.size(48.dp)
                ) {
                    IconButton(onClick = {
                        scope.launch {
                            cameraState.animate(CameraUpdateFactory.newLatLngZoom(playerLatLng, 15.8f))
                        }
                    }) {
                        Icon(Icons.Default.MyLocation, contentDescription = "Center on Player", tint = Color(0xFF70B8FF))
                    }
                }
            }
        } else {
            PhnomPenhVectorMapCanvas(
                mapData = mapData,
                navSnapshot = navSnapshot,
                placesCatalog = placesCatalog,
                selectedSpot = selectedSpot,
                originPlace = originPlace,
                destPlace = destPlace,
                previewRoute = previewRoute,
                showRouteMarkers = showRouteMarkers,
                pegmanMode = pegmanMode,
                focusVersion = focusVersion,
                onTapWorldPoint = { wx, wz ->
                    mapData?.let { m ->
                        val (la, lo) = m.latLonFromWorld(wx, wz)
                        onSelectPoint(la, lo)
                    }
                },
                onSelectLandmark = onSelectLandmark
            )
        }

        // Top-left status pill
        Surface(
            modifier = Modifier
                .align(Alignment.TopStart)
                .padding(10.dp),
            shape = RoundedCornerShape(14.dp),
            color = Color(0xD8111722)
        ) {
            Text(
                text = if (pegmanMode) {
                    "Street View: ចុចលើផ្លូវពណ៌ខៀវ ដើម្បីទម្លាក់ Pegman"
                } else {
                    "ចុច ឬ អូសលើផែនទីភ្នំពេញដើម្បីរើសទីតាំង"
                },
                color = if (pegmanMode) Color(0xFF66E3FF) else Color(0xFFE0EBFA),
                style = MaterialTheme.typography.labelSmall,
                modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp)
            )
        }

        // Floating Pegman Button (bottom-left of map pane, like Google Maps Pegman)
        Surface(
            shape = CircleShape,
            color = if (pegmanMode) Color(0xFFFF9F1C) else Color(0xEE182232),
            shadowElevation = 6.dp,
            modifier = Modifier
                .align(Alignment.BottomStart)
                .padding(10.dp)
                .size(48.dp)
                .border(
                    width = if (pegmanMode) 2.dp else 1.dp,
                    color = if (pegmanMode) Color.White else Color(0xFF394B66),
                    shape = CircleShape
                )
        ) {
            IconButton(
                onClick = onTogglePegmanMode,
                modifier = Modifier
                    .fillMaxSize()
                    .testTag("map_pegman_button")
            ) {
                Icon(
                    imageVector = Icons.Default.Streetview,
                    contentDescription = "Pegman Street View Mode",
                    tint = if (pegmanMode) Color(0xFF101620) else Color(0xFFFF9F1C)
                )
            }
        }

        // Embedded interactive Street View Panorama overlay when live key is active
        if (showEmbeddedStreetView && hasLiveGoogleKey) {
            EmbeddedStreetViewOverlay(
                lat = selectedSpot.lat,
                lon = selectedSpot.lon,
                title = selectedSpot.name,
                onOpenExternal = onOpenExternalStreetView,
                onClose = onCloseEmbeddedStreetView
            )
        }
    }
}

@Composable
private fun EmbeddedStreetViewOverlay(
    lat: Double,
    lon: Double,
    title: String,
    onOpenExternal: () -> Unit,
    onClose: () -> Unit
) {
    val context = LocalContext.current
    val streetView = remember {
        StreetViewPanoramaView(context).apply {
            onCreate(Bundle())
            onResume()
        }
    }

    LaunchedEffect(lat, lon) {
        streetView.getStreetViewPanoramaAsync { pano ->
            pano.setPosition(LatLng(lat, lon), 120)
            pano.isUserNavigationEnabled = true
            pano.isStreetNamesEnabled = true
        }
    }

    DisposableEffect(Unit) {
        onDispose {
            runCatching {
                streetView.onPause()
                streetView.onDestroy()
            }
        }
    }

    Box(modifier = Modifier.fillMaxSize().background(Color.Black)) {
        AndroidView(
            factory = { streetView },
            modifier = Modifier.fillMaxSize()
        )
        Row(
            modifier = Modifier
                .align(Alignment.TopCenter)
                .fillMaxWidth()
                .padding(8.dp),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Surface(shape = RoundedCornerShape(14.dp), color = Color(0xCC111722)) {
                Text(
                    text = title,
                    color = Color.White,
                    style = MaterialTheme.typography.labelSmall,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 6.dp)
                )
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Surface(shape = RoundedCornerShape(14.dp), color = Color(0xCC111722)) {
                    IconButton(onClick = onOpenExternal, modifier = Modifier.size(48.dp)) {
                        Icon(Icons.Default.Streetview, contentDescription = "Open Street View App", tint = Color(0xFFFF9F1C))
                    }
                }
                Surface(shape = CircleShape, color = Color(0xCC111722)) {
                    IconButton(onClick = onClose, modifier = Modifier.size(48.dp)) {
                        Icon(Icons.Default.Close, contentDescription = "Close Street View", tint = Color.White)
                    }
                }
            }
        }
    }
}

@Composable
private fun PhnomPenhVectorMapCanvas(
    mapData: MapData?,
    navSnapshot: NavSnapshot,
    placesCatalog: List<PlaceEntry>,
    selectedSpot: PlaceEntry,
    originPlace: PlaceEntry,
    destPlace: PlaceEntry,
    previewRoute: ActiveRoute?,
    showRouteMarkers: Boolean,
    pegmanMode: Boolean,
    focusVersion: Int,
    onTapWorldPoint: (Float, Float) -> Unit,
    onSelectLandmark: (PlaceEntry) -> Unit
) {
    var centerX by remember { mutableFloatStateOf(selectedSpot.wx) }
    var centerZ by remember { mutableFloatStateOf(selectedSpot.wz) }
    var viewRangeMeters by remember { mutableFloatStateOf(950f) }

    LaunchedEffect(focusVersion) {
        if (focusVersion > 0) {
            centerX = selectedSpot.wx
            centerZ = selectedSpot.wz
            if (viewRangeMeters > 700f) viewRangeMeters = 550f
        }
    }

    val curatedPlaces = remember(placesCatalog) {
        placesCatalog.filter { it.id.startsWith("cur_") }
    }

    Box(modifier = Modifier.fillMaxSize().background(Color(0xFF0E1520))) {
        Canvas(
            modifier = Modifier
                .fillMaxSize()
                .pointerInput(Unit) {
                    detectDragGestures { change, dragAmount ->
                        change.consume()
                        val scale = (viewRangeMeters * 2f) / max(1, min(size.width, size.height))
                        centerX -= dragAmount.x * scale
                        centerZ -= dragAmount.y * scale
                    }
                }
                .pointerInput(centerX, centerZ, viewRangeMeters, curatedPlaces) {
                    detectTapGestures { offset ->
                        val minDim = max(1, min(size.width, size.height)).toFloat()
                        val scale = minDim / (viewRangeMeters * 2f)
                        val wx = centerX + (offset.x - size.width * 0.5f) / scale
                        val wz = centerZ + (offset.y - size.height * 0.5f) / scale

                        val hitRadius = 36f / scale
                        val nearLm = curatedPlaces.minByOrNull { hypot(it.wx - wx, it.wz - wz) }
                        if (nearLm != null && hypot(nearLm.wx - wx, nearLm.wz - wz) * scale < max(24f, hitRadius * scale)) {
                            onSelectLandmark(nearLm)
                        } else {
                            onTapWorldPoint(wx, wz)
                        }
                    }
                }
        ) {
            val minDim = max(1f, min(size.width, size.height))
            val scale = minDim / (viewRangeMeters * 2f)
            val halfW = size.width * 0.5f
            val halfH = size.height * 0.5f
            fun sx(wx: Float) = halfW + (wx - centerX) * scale
            fun sy(wz: Float) = halfH + (wz - centerZ) * scale

            if (mapData != null) {
                for (w in mapData.waters) {
                    if (w.ptCount < 3) continue
                    val path = Path()
                    for (k in 0 until w.ptCount) {
                        val px = sx(mapData.waterPtsX[w.firstPt + k])
                        val py = sy(mapData.waterPtsZ[w.firstPt + k])
                        if (k == 0) path.moveTo(px, py) else path.lineTo(px, py)
                    }
                    path.close()
                    drawPath(path, color = Color(0xFF1A3E63))
                }

                val visX = halfW / scale + 60f
                val visZ = halfH / scale + 60f
                for (b in mapData.buildings) {
                    if (b.ptCount < 3) continue
                    val bx0 = mapData.buildPtsX[b.firstPt]
                    val bz0 = mapData.buildPtsZ[b.firstPt]
                    if (abs(bx0 - centerX) > visX || abs(bz0 - centerZ) > visZ) continue
                    val path = Path()
                    for (k in 0 until b.ptCount) {
                        val px = sx(mapData.buildPtsX[b.firstPt + k])
                        val py = sy(mapData.buildPtsZ[b.firstPt + k])
                        if (k == 0) path.moveTo(px, py) else path.lineTo(px, py)
                    }
                    path.close()
                    drawPath(path, color = Color(0xFF202D40))
                }

                for (rd in mapData.roads) {
                    if (rd.ptCount < 2) continue
                    val isStreetViewEligible = pegmanMode && rd.cls <= RoadClass.RESIDENTIAL
                    val col = when {
                        isStreetViewEligible && rd.cls <= RoadClass.PRIMARY -> Color(0xFF3FE0FF)
                        isStreetViewEligible -> Color(0xFF00B4D8)
                        rd.cls <= RoadClass.PRIMARY -> Color(0xFFE7B345)
                        rd.cls <= RoadClass.TERTIARY -> Color(0xFF9AA8BC)
                        else -> Color(0xFF3E4D63)
                    }
                    val sw = when {
                        isStreetViewEligible && rd.cls <= RoadClass.PRIMARY -> max(4.2f, 11f * scale)
                        isStreetViewEligible -> max(2.8f, 6.2f * scale)
                        rd.cls <= RoadClass.PRIMARY -> max(2.2f, 8f * scale)
                        rd.cls <= RoadClass.TERTIARY -> max(1.4f, 4.5f * scale)
                        else -> max(0.8f, 2.2f * scale)
                    }
                    for (k in 0 until rd.ptCount - 1) {
                        val i0 = rd.firstPt + k
                        val i1 = i0 + 1
                        val ax = mapData.roadPtsX[i0]; val az = mapData.roadPtsZ[i0]
                        val bx = mapData.roadPtsX[i1]; val bz = mapData.roadPtsZ[i1]
                        if (min(ax, bx) > centerX + visX || max(ax, bx) < centerX - visX) continue
                        if (min(az, bz) > centerZ + visZ || max(az, bz) < centerZ - visZ) continue
                        drawLine(
                            color = col,
                            start = Offset(sx(ax), sy(az)),
                            end = Offset(sx(bx), sy(bz)),
                            strokeWidth = sw,
                            cap = StrokeCap.Round
                        )
                    }
                }
            }

            for (lm in curatedPlaces) {
                val lx = sx(lm.wx)
                val ly = sy(lm.wz)
                if (lx < -20f || lx > size.width + 20f || ly < -20f || ly > size.height + 20f) continue
                val dotCol = when (lm.category) {
                    PlaceCategory.PAGODA -> Color(0xFFF5B832)
                    PlaceCategory.TOWER -> Color(0xFF54A8FF)
                    PlaceCategory.MARKET -> Color(0xFFFF6E6E)
                    else -> Color(0xFF4CD964)
                }
                drawCircle(color = dotCol, radius = 6.5f, center = Offset(lx, ly))
                drawCircle(color = Color.White, radius = 2.5f, center = Offset(lx, ly))
            }

            if (previewRoute != null && previewRoute.waypointsX.size >= 2) {
                val rPath = Path()
                for (i in previewRoute.waypointsX.indices) {
                    val rx = sx(previewRoute.waypointsX[i])
                    val ry = sy(previewRoute.waypointsZ[i])
                    if (i == 0) rPath.moveTo(rx, ry) else rPath.lineTo(rx, ry)
                }
                drawPath(
                    path = rPath,
                    color = Color(0x9970C8FF),
                    style = Stroke(width = 13f, cap = StrokeCap.Round, join = StrokeJoin.Round)
                )
                drawPath(
                    path = rPath,
                    color = Color(0xFF1A73E8),
                    style = Stroke(width = 7f, cap = StrokeCap.Round, join = StrokeJoin.Round)
                )
            }

            if (showRouteMarkers) {
                val ox = sx(originPlace.wx); val oy = sy(originPlace.wz)
                drawCircle(color = Color.White, radius = 12f, center = Offset(ox, oy))
                drawCircle(color = Color(0xFF28CD41), radius = 8.5f, center = Offset(ox, oy))

                val dx = sx(destPlace.wx); val dy = sy(destPlace.wz)
                drawCircle(color = Color.White, radius = 12f, center = Offset(dx, dy))
                drawCircle(color = Color(0xFFFF453A), radius = 8.5f, center = Offset(dx, dy))
            } else {
                // Selected Spot / Pegman drop pin
                val spX = sx(selectedSpot.wx); val spY = sy(selectedSpot.wz)
                if (pegmanMode) {
                    drawCircle(color = Color(0x55FF9F1C), radius = 22f, center = Offset(spX, spY))
                    drawCircle(color = Color.White, radius = 13f, center = Offset(spX, spY))
                    drawCircle(color = Color(0xFFFF9F1C), radius = 9.5f, center = Offset(spX, spY))
                } else {
                    drawCircle(color = Color.White, radius = 12f, center = Offset(spX, spY))
                    drawCircle(color = Color(0xFFFF453A), radius = 8.5f, center = Offset(spX, spY))
                }
            }

            // Player heading arrow
            val px = sx(navSnapshot.wx); val py = sy(navSnapshot.wz)
            val s = sin(navSnapshot.headingRad); val c = cos(navSnapshot.headingRad)
            val sz = 14f
            val pPath = Path().apply {
                moveTo(px + sz * s, py + sz * c)
                lineTo(px - sz * 0.6f * c - sz * 0.5f * s, py + sz * 0.6f * s - sz * 0.5f * c)
                lineTo(px + sz * 0.6f * c - sz * 0.5f * s, py - sz * 0.6f * s - sz * 0.5f * c)
                close()
            }
            drawPath(pPath, color = Color(0xFFFFD60A))
        }

        // Zoom + Recenter controls
        Column(
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)
        ) {
            Surface(shape = CircleShape, color = Color(0xDC111722), modifier = Modifier.size(48.dp)) {
                IconButton(onClick = { viewRangeMeters = max(160f, viewRangeMeters * 0.68f) }) {
                    Icon(Icons.Default.Add, contentDescription = "Zoom in", tint = Color.White)
                }
            }
            Surface(shape = CircleShape, color = Color(0xDC111722), modifier = Modifier.size(48.dp)) {
                IconButton(onClick = { viewRangeMeters = min(3800f, viewRangeMeters * 1.45f) }) {
                    Icon(Icons.Default.Remove, contentDescription = "Zoom out", tint = Color.White)
                }
            }
            Surface(shape = CircleShape, color = Color(0xDC111722), modifier = Modifier.size(48.dp)) {
                IconButton(onClick = {
                    centerX = navSnapshot.wx
                    centerZ = navSnapshot.wz
                }) {
                    Icon(Icons.Default.MyLocation, contentDescription = "Center on Player", tint = Color(0xFF70B8FF))
                }
            }
        }
    }
}

internal fun formatDistance(meters: Float): String {
    return if (meters >= 1000f) {
        String.format(Locale.US, "%.2f km", meters / 1000f)
    } else {
        "${meters.toInt().coerceAtLeast(1)} m"
    }
}
