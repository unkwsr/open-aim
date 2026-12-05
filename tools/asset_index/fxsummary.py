#!/usr/bin/env python3
"""Compact facts from VALORANT packages for skin imports, without reading raw FModel JSON.

    python tools/asset_index/fxsummary.py /Game/.../FXC_AK_Ninja_Equip_Lv3 /Game/.../AK_Ninja_Lv3_Skin

For each package it prints the non-default properties of every meaningful export with Blueprint
struct keys normalized (`Particle_88_5283C921...` becomes `Particle`), references shortened to
`Class Name @ /Game/path`, and montage notifies as time, name, notify class and the notify's own
properties. Particle systems and material instances also get the tools/fmodel_inspect.py summary.

The package JSON comes from `Extract.exe json` and is cached in assets-local/index/json/<version>/.
Units are Unreal's: centimeters, rotators in degrees (Pitch, Yaw, Roll), Cascade MeshRotation
in turns. Convert with the rules in .agents/skills/valorant-ue-vfx/SKILL.md.
"""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import assetdb  # noqa: E402

GUID_KEY = re.compile(r"_\d+_[0-9A-F]{32}$")
SKIP_TYPES = {"Function", "SCS_Node", "SimpleConstructionScript", "InheritableComponentHandler",
              "SceneComponent", "UserDefinedStruct", "UserDefinedEnum"}
DROP_KEYS = {"UberGraphFrame", "UberGraphFunction", "Children", "SimpleConstructionScript",
             "InheritableComponentHandler", "Timelines", "Guid", "Uuid", "bCooked",
             "ThumbnailInfo", "AssetImportData", "LightingGuid", "LookupTable", "LookupTableNumElements",
             "LookupTableChunkSize", "LookupTableStartTime", "LookupTableTimeScale", "OpCode", "bIsDirty",
             "EditorCurveData", "CurveEdSetup", "ThumbnailImage", "ThumbnailDistance", "ThumbnailWarmup",
             "ArriveTangent", "LeaveTangent", "ArriveTangentWeight", "LeaveTangentWeight", "TangentMode",
             "TangentWeightMode", "ModuleEditorColor", "LODValidity", "bCurvesAsColor", "b3DDrawMode",
             "bEnabled", "LODDistances", "LODSettings"}
MAX_LIST = 60


def extract_exe() -> Path:
    env = os.environ.get("AIMVAL_EXTRACT")
    if env:
        return Path(env)
    return assetdb.REPO / "build" / "tmp" / "skin-extract" / "bin" / "Release" / "net10.0" / "Extract.exe"


def cache_dir() -> Path:
    try:
        version = assetdb.Db(assetdb.default_db()).meta().get("version") or "unknown"
    except SystemExit:
        version = "unknown"
    return assetdb.assets_dir() / "index" / "json" / version


def file_path(package: str) -> str:
    if package.startswith("/Game/"):
        return "ShooterGame/Content/" + package[len("/Game/"):]
    if package.startswith("/Engine/"):
        return "Engine/Content/" + package[len("/Engine/"):]
    raise ValueError(f"unsupported package root: {package}")


def ensure_json(packages: list[str]) -> dict[str, Path]:
    cache = cache_dir()
    paths = {p: cache / (file_path(p) + ".json") for p in packages}
    missing = [p for p, path in paths.items() if not path.exists()]
    if missing:
        exe = extract_exe()
        if not exe.exists():
            raise OSError(f"extractor missing at {exe}; build tools/skins/extract (see docs/ASSET_INDEX.md)")
        regex = "^(" + "|".join(re.escape(file_path(p)) + r"\.u" for p in missing) + ")"
        cache.mkdir(parents=True, exist_ok=True)
        regex_file = cache / "request.regex"
        regex_file.write_text(regex, encoding="utf-8")
        result = subprocess.run([str(exe), "json", f"@{regex_file}", str(cache)], capture_output=True,
                                text=True, encoding="utf-8", errors="replace", timeout=600,
                                cwd=exe.parent)  # CUE4Parse writes zlib-ng2.dll to the working directory
        if result.returncode != 0:
            raise OSError(f"Extract.exe json failed ({result.returncode}): {result.stderr.strip()[-400:]}")
    return paths


def short_ref(value: dict[str, Any]) -> str:
    name = value.get("ObjectName", "")
    path = value.get("ObjectPath", "")
    match = re.match(r"(\w+)'(?:[^:']*:)?([^']*)'", name)
    cls, obj = (match.group(1), match.group(2)) if match else ("", name)
    pkg = path.rsplit(".", 1)[0] if path else ""
    return f"{cls} {obj} @ {pkg}".strip() if pkg else f"{cls} {obj}".strip()


def is_default(value: Any) -> bool:
    if value in (None, False, "", [], {}, "None"):
        return True
    if isinstance(value, (int, float)) and not isinstance(value, bool) and value == 0:
        return True
    if isinstance(value, dict) and value and all(k in ("X", "Y", "Z", "W", "Pitch", "Yaw", "Roll")
                                                 for k in value):
        return all(v == 0 for v in value.values())
    return False


def compact(value: Any, local: dict[str, dict[str, Any]] | None = None, depth: int = 0) -> Any:
    """`local` maps ObjectPath to export; refs into it are inlined (particle module trees)."""
    if isinstance(value, dict):
        if "ObjectName" in value and "ObjectPath" in value:
            target = local.get(value["ObjectPath"]) if local else None
            if target is not None and depth < 8:
                inner = compact(target.get("Properties") or {}, local, depth + 1)
                head = f"{target.get('Type')} {target.get('Name')}"
                return {"_": head, **inner} if isinstance(inner, dict) and inner else head
            return short_ref(value)
        if "AssetPathName" in value:
            path = value.get("AssetPathName") or ""
            return path.rsplit(".", 1)[0] if path else None
        if {"TableId", "Key"} <= value.keys() or "SourceString" in value:
            return value.get("LocalizedString") or value.get("SourceString")
        if set(value) <= {"X", "Y", "Z", "W", "Pitch", "Yaw", "Roll", "R", "G", "B", "A"}:
            return {k: round(v, 4) if isinstance(v, float) else v for k, v in value.items()}
        table = value.get("Table")
        if isinstance(table, dict) and "Values" in table:
            # Baked Cascade distribution: the table is what the runtime samples. A one-entry table
            # is a constant; otherwise keep samples with their time scale and bias.
            values = [round(v, 5) for v in table.get("Values") or []]
            stride = table.get("EntryStride", 1) or 1
            if table.get("EntryCount", 1) <= 1:
                return values[0] if len(values) == 1 else values
            return {"samples": [values[i:i + stride] if stride > 1 else values[i]
                                for i in range(0, len(values), stride)][:MAX_LIST],
                    "timeScale": round(table.get("TimeScale", 1.0), 5),
                    "timeBias": round(table.get("TimeBias", 0.0), 5)}
        out: dict[str, Any] = {}
        if "Keys" in value and isinstance(value["Keys"], list) and all(
                isinstance(k, dict) and "Time" in k for k in value["Keys"]):
            return [[round(k["Time"], 4), compact(k.get("Value"))] for k in value["Keys"][:MAX_LIST]]
        for key, item in value.items():
            if key in DROP_KEYS:
                continue
            if key == "LODLevels" and isinstance(item, list):
                item = item[:1]  # LOD 0 only
            item = compact(item, local, depth)
            if is_default(item):
                continue
            out[GUID_KEY.sub("", key)] = item
        return out
    if isinstance(value, list):
        items = [compact(v, local, depth) for v in value[:MAX_LIST]]
        items = [v for v in items if not is_default(v)]
        if len(value) > MAX_LIST:
            items.append(f"... {len(value) - MAX_LIST} more")
        return items
    if isinstance(value, float):
        return round(value, 5)
    return value


def export_index(exports: list[dict[str, Any]], package: str) -> dict[str, dict[str, Any]]:
    """ObjectPath `<package>.<n>` -> export, n is the export index."""
    return {f"{package}.{i}": e for i, e in enumerate(exports)}


def notifies(export: dict[str, Any], by_path: dict[str, dict[str, Any]]) -> list[dict[str, Any]]:
    out = []
    for n in export.get("Properties", {}).get("Notifies") or []:
        time = n.get("LinkValue", n.get("TriggerTimeOffset", 0.0))
        entry: dict[str, Any] = {"t": round(float(time or 0), 4), "name": n.get("NotifyName")}
        if n.get("Duration"):
            entry["duration"] = round(n["Duration"], 4)
        ref = n.get("Notify") or n.get("NotifyStateClass")
        if isinstance(ref, dict):
            entry["class"] = short_ref(ref).split(" ", 1)[0]
            target = by_path.get(ref.get("ObjectPath", ""))
            if target is not None:
                props = compact(target.get("Properties") or {})
                if props:
                    entry["props"] = props
        out.append(entry)
    return sorted(out, key=lambda e: e["t"])


def summarize_package(package: str, path: Path) -> dict[str, Any]:
    exports = json.loads(path.read_text(encoding="utf-8"))
    by_path = export_index(exports, package)
    notify_objects = {id(by_path[n["Notify"]["ObjectPath"]])
                      for e in exports for n in (e.get("Properties", {}).get("Notifies") or [])
                      if isinstance(n.get("Notify"), dict) and n["Notify"].get("ObjectPath") in by_path}
    out: dict[str, Any] = {"package": package, "exports": []}
    systems = [e for e in exports if e.get("Type") in ("ParticleSystem", "NiagaraSystem")]
    if systems:
        # One tree per system with emitters, LOD 0 modules and distributions inlined.
        for system in systems:
            tree = compact(system.get("Properties") or {}, by_path)
            out["exports"].append({"type": system.get("Type"), "name": system.get("Name"), "props": tree})
        return out
    curves: dict[str, Any] = {}
    for export in exports:
        etype = export.get("Type", "")
        if etype in SKIP_TYPES or id(export) in notify_objects:
            continue
        if etype.startswith("Curve"):
            curves[export.get("Name", "?")] = compact(export.get("Properties") or {})
            continue
        item: dict[str, Any] = {"type": etype, "name": export.get("Name")}
        if etype in ("BlueprintGeneratedClass", "AnimBlueprintGeneratedClass") and export.get("Super"):
            item["super"] = short_ref(export["Super"])
        if export.get("Template") and not str(export.get("Template", {}).get("ObjectName", "")).startswith(
                ("Default__", "Class")):
            item["template"] = short_ref(export["Template"])
        if etype in ("AnimMontage", "AnimSequence"):
            item["notifies"] = notifies(export, by_path)
            props = export.get("Properties", {})
            for key in ("SequenceLength", "RateScale", "BlendIn", "BlendOut"):
                if key in props:
                    item[key] = compact(props[key])
            slots = []
            for slot in props.get("SlotAnimTracks") or []:
                for seg in slot.get("AnimTrack", {}).get("AnimSegments", []):
                    slots.append({"slot": slot.get("SlotName"), "anim": compact(seg.get("AnimReference")),
                                  "start": seg.get("StartPos"), "rate": seg.get("AnimPlayRate")})
            if slots:
                item["segments"] = slots
        else:
            props = compact(export.get("Properties") or {})
            if props:
                item["props"] = props
        if len(item) > 2 or etype.endswith("_C"):
            out["exports"].append(item)
    if curves:
        out["curves"] = curves
    classes = {e.get("Type") for e in exports}
    if classes & {"MaterialInstanceConstant", "Material"}:
        try:
            import fmodel_inspect  # tools/fmodel_inspect.py
            out["inspect"] = fmodel_inspect.inspect_file(path)
        except Exception as error:  # the inspector is best effort
            out["inspect"] = [f"fmodel_inspect failed: {error}"]
    return out


def summarize(packages: list[str]) -> list[dict[str, Any]]:
    paths = ensure_json([assetdb.norm_pkg(p) for p in packages])
    out = []
    for package, path in paths.items():
        if not path.exists():
            out.append({"package": package, "error": "not exported (wrong name or not a package)"})
            continue
        out.append(summarize_package(package, path))
    return out


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not args:
        print(__doc__)
        return 2
    print(json.dumps(summarize(args), indent=1, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
