// Real Phnom Penh places, shared by the renderer (placement), the Android
// entry point (the PLACE / tour button) and tools/check_landmarks.py keeps a
// matching list for the top-down check.
//
// Coordinates come from OpenStreetMap / Google place data. Each place draws
// the closest CC0 GLB the pack ships, plus a ring of small CC0 props
// (palms, flags, cars) so a temple yard, a mall forecourt or a market edge
// reads as the real site and not as one lone model.
#pragma once

#include <cstdint>

namespace pp {

// What kind of small props a site gets around its main model.
enum LandmarkSite : uint8_t {
  LS_NONE = 0,
  LS_TOWER,      // office tower: palms and flags
  LS_TEMPLE,     // wat / pagoda: royal palms
  LS_PALACE,     // palace / monument: flag poles
  LS_MARKET,     // market hall: shop signboards
  LS_MALL,       // shopping mall: parked cars
  LS_STADIUM,    // stadium: flag poles
  LS_MUSEUM,     // museum / school: palms
  LS_TRANSPORT,  // station / airport: flags
};

struct LandmarkDef {
  const char* label;
  double lat, lon;
  const char* model;      // substring of a cooked CC0 model name
  float height;           // metres, main model
  float heading;          // radians
  float clear;            // metres of the plot kept free of OSM boxes
  uint8_t site;           // LandmarkSite
  const char* detail;     // small CC0 prop placed around the site
  float detailH;          // metres (or car length for a "veh_" model)
  int detailCount;        // 0 = no ring
  float detailRadius;     // metres from the main model
};

// 22 real places, in driving order from the river inward, then north and
// south along the 2026 growth corridors.
inline const LandmarkDef kLandmarks[] = {
    // label                     lat        lon         model                       h     head  clear site         detail                       dh    n   r
    {"Wat Phnom",               11.57633, 104.92306, "golden-temple",             45.0f, 0.35f, 80.0f, LS_TEMPLE,    "royal-palm",               12.0f,  8, 42.0f},
    {"Royal Palace",            11.56370, 104.93100, "mysore-palace",             40.0f, 0.00f, 95.0f, LS_PALACE,    "flag-on-pole",              9.0f,  6, 56.0f},
    {"Silver Pagoda",           11.56290, 104.93170, "nepali-pagoda-temple",      22.0f, 0.00f, 60.0f, LS_TEMPLE,    "royal-palm",               10.0f,  6, 34.0f},
    {"National Museum",         11.56550, 104.92928, "museum-exhibition-hall",    18.0f, 0.00f, 55.0f, LS_MUSEUM,    "royal-palm",               10.0f,  8, 40.0f},
    {"Wat Ounalom",             11.56806, 104.92972, "angkor-wat-temple",         28.0f, 0.00f, 45.0f, LS_TEMPLE,    "royal-palm",               10.0f,  6, 32.0f},
    {"Night Market",            11.57405, 104.92719, "open-air-street-market",     8.0f, 0.00f, 40.0f, LS_MARKET,    "blank-shop-signboard",      4.0f,  8, 26.0f},
    {"Central Market",          11.56960, 104.92190, "covered-market-hall",       26.0f, 0.00f, 65.0f, LS_MARKET,    "blank-shop-signboard",      4.0f,  8, 50.0f},
    {"Vattanac Capital",        11.57360, 104.91890, "glass-skyscraper-tower",   188.0f, 0.00f, 45.0f, LS_TOWER,     "royal-palm",                9.0f,  4, 35.0f},
    {"Exchange Square",         11.57380, 104.91780, "glass-office-building",     60.0f, 0.00f, 40.0f, LS_TOWER,     "royal-palm",                9.0f,  4, 32.0f},
    {"Railway Station",         11.57230, 104.91890, "brick-train-station",       15.0f, 0.00f, 45.0f, LS_TRANSPORT, "flag-on-pole",              8.0f,  4, 38.0f},
    {"Independence Monument",   11.55647, 104.92822, "big-wild-goose-pagoda",     37.0f, 0.00f, 60.0f, LS_PALACE,    "flag-on-pole",              9.0f,  4, 40.0f},
    {"Wat Botum",               11.55944, 104.93167, "golden-temple",             26.0f, 0.00f, 50.0f, LS_TEMPLE,    "royal-palm",               10.0f,  6, 38.0f},
    {"Olympic Stadium",         11.55860, 104.91260, "football-stadium",          40.0f, 0.00f, 90.0f, LS_STADIUM,   "flag-on-pole",              9.0f,  8, 80.0f},
    {"Tuol Sleng Museum",       11.54934, 104.91766, "modern-school-building",    14.0f, 0.00f, 55.0f, LS_MUSEUM,    "flag-on-pole",              8.0f,  4, 44.0f},
    {"Russian Market",          11.54081, 104.91437, "open-air-street-market",    12.0f, 0.00f, 70.0f, LS_MARKET,    "blank-shop-signboard",      4.0f, 10, 52.0f},
    {"NagaWorld",               11.55330, 104.94170, "casino-building",           55.0f, 0.00f, 70.0f, LS_TOWER,     "flag-on-pole",             10.0f,  6, 58.0f},
    {"Koh Pich",                11.54650, 104.94035, "arc-de-triomphe",           30.0f, 0.00f, 60.0f, LS_PALACE,    "flag-on-pole",              9.0f,  8, 52.0f},
    {"AEON Mall Phnom Penh",    11.54800, 104.93340, "supermarket-with-parking-lot", 24.0f, 0.0f, 80.0f, LS_MALL,   "veh_silver-city-car",       4.5f,  8, 70.0f},
    {"AEON Mall Sen Sok",       11.59888, 104.88458, "shopping-mall-building",    26.0f, 0.00f, 95.0f, LS_MALL,      "veh_white-city-car",        4.5f, 10, 84.0f},
    {"AEON Mall Mean Chey",     11.48409, 104.91818, "modern-shopping-mall",      30.0f, 0.00f, 110.0f, LS_MALL,     "veh_white-step-van",        5.0f, 10, 94.0f},
    {"Chip Mong 271 Mega Mall", 11.52591, 104.92335, "shopping-mall-building",    22.0f, 0.00f, 90.0f, LS_MALL,      "veh_hybrid-hatchback-car",  4.2f,  8, 76.0f},
    {"International Airport",   11.54650, 104.84410, "airport-terminal-building", 18.0f, 0.00f, 50.0f, LS_TRANSPORT, "flag-on-pole",              9.0f,  6, 40.0f},
};
inline const int kLandmarkCount = static_cast<int>(sizeof(kLandmarks) / sizeof(kLandmarks[0]));

// Khans (districts) of Phnom Penh. The HUD names the closest one, so the
// player sees the area change while driving from place to place.
struct ZoneDef {
  const char* name;
  double lat, lon;
};
inline const ZoneDef kZones[] = {
    {"KHAN DAUN PENH", 11.5710, 104.9230},
    {"KHAN CHAMKAR MON", 11.5450, 104.9280},
    {"KHAN BOENG KENG KANG", 11.5480, 104.9185},
    {"KHAN TOUL KORK", 11.5730, 104.8960},
    {"KHAN 7 MAKARA", 11.5645, 104.9060},
    {"KHAN PRAMPIR MEAKKAKRA", 11.5665, 104.9150},
    {"KHAN SEN SOK", 11.5940, 104.8680},
    {"KHAN RUSSEY KEO", 11.5900, 104.8990},
    {"KHAN CHROY CHANGVAR", 11.5980, 104.9310},
    {"KHAN MEAN CHEY", 11.5200, 104.9400},
    {"KHAN DANGKAO", 11.5200, 104.8800},
    {"KHAN POU SEN CHEY", 11.5600, 104.8550},
    {"KHAN PREK PNOV", 11.6350, 104.8500},
    {"KHAN CHBAR AMPOV", 11.5350, 104.9600},
};
inline const int kZoneCount = static_cast<int>(sizeof(kZones) / sizeof(kZones[0]));

}  // namespace pp
