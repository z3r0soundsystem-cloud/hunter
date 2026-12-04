"""
Unreal Editor Python: import the downloaded CC BY models for step 3 (see CREDITS.md).

  Downloads/hunting_rifle/scene.gltf  ->  /Game/ForestHunt/Models/Rifle/SM_HuntingRifle
      "Hunting Rifle" by Charlie Tinley, CC BY 4.0 (Sketchfab). Unzip hunting_rifle.zip there first.

The hunter (AHuntCharacter) uses SM_HuntingRifle when it exists, else the UE5 template rifle.
Logs the mesh bounds so the hand and first-person offsets can be checked.
"""
import os

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "Downloads", "hunting_rifle", "scene.gltf")
DEST = "/Game/ForestHunt/Models/Rifle"
NAME = "SM_HuntingRifle"
eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("FH: " + msg)


def main():
    if not os.path.exists(SRC):
        raise RuntimeError(f"missing {SRC}: unzip Downloads/hunting_rifle.zip into Downloads/hunting_rifle/")
    if eal.does_directory_exist(DEST):
        eal.delete_directory(DEST)
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = DEST
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = [p for p in eal.list_assets(DEST, recursive=True)]
    log(f"imported: {paths}")
    meshes = [eal.load_asset(p) for p in paths]
    meshes = [m for m in meshes if isinstance(m, unreal.StaticMesh)]
    if not meshes:
        raise RuntimeError("no static mesh imported")
    mesh = meshes[0]
    target = f"{DEST}/{NAME}"
    if mesh.get_path_name().split(".")[0] != target:
        eal.rename_asset(mesh.get_path_name().split(".")[0], target)
        mesh = eal.load_asset(target)
    b = mesh.get_bounding_box()
    log(f"{NAME}: bounds min {b.min} max {b.max}")
    eal.save_directory(DEST)


main()
