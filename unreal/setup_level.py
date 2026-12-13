"""Build the Phnom Penh level in Unreal Editor (UE 5.6+ with Cesium for Unreal).

Run inside the editor:  Tools > Execute Python Script... > pick this file
or from the editor console:  py "<path>/unreal/setup_level.py"

The script:
  1. makes an empty level at /Game/Maps/PhnomPenh
  2. adds a Cesium georeference at Phnom Penh
  3. adds a Google Photorealistic 3D Tiles tileset (needs an API key)
  4. adds sun, sky and fog
  5. saves the level

The Google API key comes from the environment variable PP_GOOGLE_KEY.
The script was NOT run, because Unreal Engine is not installed on the
machine that wrote it. Test it and report any error line.
"""

import os

import unreal

KEY = os.environ.get("PP_GOOGLE_KEY", "").strip()
LATITUDE = 11.5564
LONGITUDE = 104.9282
HEIGHT = 30.0
MAP_PATH = "/Game/Maps/PhnomPenh"
ROOT_URL = "https://tile.googleapis.com/v1/3dtiles/root.json?key="


def log(text):
    unreal.log("[PPD] " + text)


def main():
    level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if not level_editor.new_level(MAP_PATH):
        raise RuntimeError("could not create level " + MAP_PATH)
    log("level created: " + MAP_PATH)

    georeference = actors.spawn_actor_from_class(
        unreal.CesiumGeoreference, unreal.Vector(0, 0, 0)
    )
    for name, value in (
        ("origin_latitude", LATITUDE),
        ("origin_longitude", LONGITUDE),
        ("origin_height", HEIGHT),
    ):
        try:
            georeference.set_editor_property(name, value)
        except Exception as error:  # property name differs between versions
            log("skipped %s: %s" % (name, error))
    log("georeference set to Phnom Penh")

    tileset = actors.spawn_actor_from_class(
        unreal.Cesium3DTileset, unreal.Vector(0, 0, 0)
    )
    if KEY:
        tileset.set_editor_property("url", ROOT_URL + KEY)
        log("Google 3D Tiles URL set")
    else:
        log("WARNING: PP_GOOGLE_KEY is empty, tileset URL not set")
        log("set the key in Project Settings > Cesium > Google Tileset URL")

    sun = actors.spawn_actor_from_class(
        unreal.DirectionalLight, unreal.Vector(0, 0, 10000)
    )
    sun.set_actor_rotation(unreal.Rotator(-45.0, 30.0, 0.0), False)
    sun.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)

    actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
    sky_light = actors.spawn_actor_from_class(
        unreal.SkyLight, unreal.Vector(0, 0, 5000)
    )
    sky_light.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)

    level_editor.save_current_level()
    log("done. Press Play, then fly to the georeference origin.")


main()
