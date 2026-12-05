"""
Copy the free UE5 template content the hunter uses from the engine install into Content/:

  Characters/   UE5 mannequin (Manny/Quinn), rifle and unarmed animations, IK rigs
                (Templates/TemplateResources/High/Characters, as the Third Person template installs it)
  Weapons/      template rifle mesh (Templates/TemplateResources/Standard/Weapons)
  Variant_Shooter/Anims/ABP_TP_Rifle   third-person rifle anim blueprint (Shooter variant)

The packs reference each other by these exact paths (/Game/Characters/..., /Game/Weapons/...), so
they keep the template's folder names. This content ships with Unreal Engine and may be used in
Unreal Engine projects under the Unreal Engine EULA; it isn't redistributed in this repository.

Usage:  python Tools/assets/copy_template_content.py [--engine "/path/to/UE_5.8"]
"""
import argparse
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFAULT_ENGINE = "/Volumes/external SSD/Epic Games/UE_5.8"

COPIES = [
    ("Templates/TemplateResources/High/Characters/Content", "Characters"),
    ("Templates/TemplateResources/Standard/Weapons/Content", "Weapons"),
    ("Templates/TemplateResources/Standard/Variant_Shooter/Content/Anims", "Variant_Shooter/Anims"),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--engine", default=os.environ.get("UE_ROOT", DEFAULT_ENGINE))
    a = ap.parse_args()
    for src_rel, dst_rel in COPIES:
        src = os.path.join(a.engine, src_rel)
        dst = os.path.join(ROOT, "Content", dst_rel)
        if not os.path.isdir(src):
            raise SystemExit(f"missing {src}")
        n = 0
        for dirpath, _, files in os.walk(src):
            for f in files:
                if not f.endswith((".uasset", ".umap")):
                    continue
                s = os.path.join(dirpath, f)
                d = os.path.join(dst, os.path.relpath(s, src))
                if os.path.exists(d) and os.path.getsize(d) == os.path.getsize(s):
                    continue
                os.makedirs(os.path.dirname(d), exist_ok=True)
                shutil.copy2(s, d)
                n += 1
        print(f"{dst_rel}: {n} files copied")


if __name__ == "__main__":
    main()
