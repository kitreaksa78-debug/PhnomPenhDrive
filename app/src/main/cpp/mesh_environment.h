// GTA-style 3D environment props, trees with 3D branches/leaves, bridges, and street furniture.
#pragma once

#include <vector>

#include "core_map.h"
#include "mesh_system.h"

namespace pp {

enum PropKind {
  PROP_TREE = 0,
  PROP_STREET_LAMP,
  PROP_TRAFFIC_LIGHT,
  PROP_ROAD_SIGN,
  PROP_UTILITY_POLE,
  PROP_BARRIER,
  PROP_DRAIN_COVER,
  PROP_BENCH,
  PROP_SHOP_SIGN,
  PROP_COUNT
};

struct PropInstance {
  PropKind kind = PROP_TREE;
  V3 pos = {0, 0, 0};
  float yaw = 0.0f;
  float scale = 1.0f;
};

class EnvironmentMeshLibrary {
 public:
  void buildAll();
  const LODGroup& getProp(PropKind kind) const { return props_[kind]; }
  const LODGroup& getAirplane() const { return airplane_; }

  // Generates 3D prop placements + bridge geometry + power line catenaries from the OSM road network.
  void populateFromMap(const MapData& map, std::vector<PropInstance>& outProps,
                       MeshData& outPowerLines, MeshData& outBridges) const;

 private:
  LODGroup props_[PROP_COUNT];
  LODGroup airplane_;
};

}  // namespace pp
