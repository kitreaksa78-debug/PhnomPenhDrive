// GTA-style 3D vehicle meshes with separate animated wheels, interiors, lights, and LOD0-3.
#pragma once

#include <vector>

#include "core_game.h"
#include "mesh_system.h"

namespace pp {

struct WheelMount {
  V3 offset;        // Local offset relative to vehicle origin (ground center)
  float radius;     // Wheel outer radius (m)
  float width;      // Tire width (m)
  bool steerable;   // Front wheel steering flag
};

struct VehicleAsset {
  LODGroup body;                  // Chassis, interior, seats, steering wheel, doors, windows, lights
  LODGroup wheel;                 // Separate tire + alloy rim + spokes
  std::vector<WheelMount> wheels; // 2 (moto), 3 (tuk-tuk), 4 (car/suv/pickup), 6 (truck/bus)
  CollisionBox collision;         // Simplified collision hull
};

// Builds all 7 vehicle classes (SUV, Sedan, Tuk-Tuk, Moto, Pickup, Bus, Truck) with LOD0-LOD3.
class VehicleMeshLibrary {
 public:
  void buildAll();
  const VehicleAsset& get(int model) const;
  int count() const { return static_cast<int>(assets_.size()); }

 private:
  std::vector<VehicleAsset> assets_;
};

}  // namespace pp
