// GTA-style 3D vehicle & motorcycle meshes (14 distinct 3D body archetypes -> 100 variants)
// with separate animated wheels, interiors, lights, and LOD0-3.
#pragma once

#include <vector>

#include "core_game.h"
#include "mesh_system.h"

namespace pp {

enum VehicleBodyArch {
  ARCH_SUV = 0,
  ARCH_SPORTS_COUPE = 1,
  ARCH_SEDAN = 2,
  ARCH_HATCHBACK = 3,
  ARCH_PICKUP = 4,
  ARCH_TAXI = 5,
  ARCH_POLICE = 6,
  ARCH_BUS = 7,
  ARCH_TRUCK = 8,
  ARCH_TUKTUK = 9,
  ARCH_SCOOTER = 10,
  ARCH_UNDERBONE = 11,
  ARCH_SPORTBIKE = 12,
  ARCH_TOURING_MOTO = 13,
  ARCH_COUNT = 14
};

struct VehicleVariant {
  int arch = ARCH_SEDAN;
  int baseModel = VEH_SEDAN;
  V3 paintColor = {0.76f, 0.12f, 0.14f};
  bool isMoto = false;
};

// Returns one of 100 distinct car & motorcycle variants (60 cars/trucks/tuk-tuks + 40 motorcycles).
VehicleVariant getVehicleVariant(int variantId);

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

// Builds all 14 vehicle & motorcycle archetypes with LOD0-LOD3.
class VehicleMeshLibrary {
 public:
  void buildAll();
  const VehicleAsset& get(int model) const;
  const VehicleAsset& getByArch(int arch) const;
  int archForModel(int model) const;
  int count() const { return static_cast<int>(assets_.size()); }

 private:
  std::vector<VehicleAsset> assets_;
};

}  // namespace pp
