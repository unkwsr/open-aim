#!/usr/bin/env python3
"""Deterministic, low-context inspector for FModel / CUE4Parse JSON exports.

Usage:
    python tools/fmodel_inspect.py <file_or_dir> [<file_or_dir> ...] [--max-lines 95]
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Any

SUFFIX_RE = re.compile(r"(_(?:DF|MA|NM|MRS|AEM|EM|MRA|ORM|MSK|TFX|BC|N|R|M|LUT\d*|Tex\d*))$", re.I)
KEY_BONE_RE = re.compile(
    r"root|muzzle|mag|sight|reflex|rail|vfx|weapon|grip|handle|bolt|slide|orb|turbine",
    re.I,
)


def obj_name(val: Any) -> str:
    if isinstance(val, dict):
        name = val.get("ObjectName") or val.get("AssetPathName") or val.get("ObjectPath") or ""
        if "'" in name:
            return name.split("'")[1]
        return str(name)
    return str(val or "")


def fmt_num(v: Any) -> str:
    if isinstance(v, float):
        return f"{v:.4g}"
    return str(v)


def fmt_rgba(v: Any) -> str:
    if isinstance(v, dict) and {"R", "G", "B"}.issubset(v.keys()):
        a = v.get("A", 1.0)
        return f"({fmt_num(v['R'])},{fmt_num(v['G'])},{fmt_num(v['B'])},{fmt_num(a)})"
    return str(v)


def fmt_dist(v: Any) -> str:
    if isinstance(v, dict):
        if "Table" in v and isinstance(v["Table"], dict):
            vals = v["Table"].get("Values") or []
            preview = ",".join(fmt_num(x) for x in vals[:6])
            more = "..." if len(vals) > 6 else ""
            return f"table[{len(vals)}]({preview}{more})"
        if "MinValueVec" in v and isinstance(v["MinValueVec"], dict):
            mv = v["MinValueVec"]
            return f"({fmt_num(mv.get('X', 0))},{fmt_num(mv.get('Y', 0))},{fmt_num(mv.get('Z', 0))})"
        if {"X", "Y", "Z"}.issubset(v.keys()):
            return f"({fmt_num(v['X'])},{fmt_num(v['Y'])},{fmt_num(v['Z'])})"
        if {"Pitch", "Yaw", "Roll"}.issubset(v.keys()):
            return f"P={fmt_num(v['Pitch'])} Y={fmt_num(v['Yaw'])} R={fmt_num(v['Roll'])}"
        if "MinValue" in v or "MaxValue" in v:
            return f"[{fmt_num(v.get('MinValue', '?'))}..{fmt_num(v.get('MaxValue', '?'))}]"
        if "Constant" in v:
            return fmt_dist(v["Constant"])
        if "ConstantCurve" in v:
            pts = v["ConstantCurve"].get("Points", [])
            return f"curve({len(pts)}pts)"
        if "Distribution" in v:
            return obj_name(v["Distribution"])
    return fmt_num(v)


def resolve_ref(exports: list[dict[str, Any]], ref: Any) -> dict[str, Any] | None:
    if not isinstance(ref, dict):
        return None
    m = re.search(r"\.(\d+)$", str(ref.get("ObjectPath", "")))
    if not m:
        return None
    idx = int(m.group(1))
    return exports[idx] if 0 <= idx < len(exports) else None


def inspect_mic(exp: dict[str, Any]) -> list[str]:
    p = exp.get("Properties") or {}
    out = [f"[MIC] {exp.get('Name', '?')} parent={obj_name(p.get('Parent'))}"]
    scalars = p.get("ScalarParameterValues") or []
    if scalars:
        items = [
            f"{(s.get('ParameterInfo') or {}).get('Name', '?')}={fmt_num(s.get('ParameterValue'))}"
            for s in scalars
        ]
        out.append("  Scalars: " + ", ".join(items[:16]) + (" ..." if len(items) > 16 else ""))
    vectors = p.get("VectorParameterValues") or []
    if vectors:
        items = [
            f"{(v.get('ParameterInfo') or {}).get('Name', '?')}={fmt_rgba(v.get('ParameterValue'))}"
            for v in vectors
        ]
        out.append("  Vectors(RGBA): " + "; ".join(items[:10]) + (" ..." if len(items) > 10 else ""))
    textures = p.get("TextureParameterValues") or []
    if textures:
        out.append("  Textures:")
        for t in textures[:14]:
            pname = (t.get("ParameterInfo") or {}).get("Name", "?")
            val = t.get("ParameterValue") or {}
            asset = obj_name(val)
            opath = val.get("ObjectPath", "")
            suf = SUFFIX_RE.search(asset)
            tag = f" [{suf.group(1)}]" if suf else ""
            path_note = f" ({opath})" if opath else ""
            out.append(f"    {pname} -> {asset}{tag}{path_note}")
    sp = p.get("StaticParameters") or p.get("StaticParametersRuntime") or {}
    switches = sp.get("StaticSwitchParameters") or []
    if switches:
        sw = [
            f"{(s.get('ParameterInfo') or {}).get('Name', '?')}={s.get('Value')}"
            for s in switches
        ]
        out.append("  StaticSwitches: " + ", ".join(sw[:12]))
    return out


def inspect_vfx(exports: list[dict[str, Any]]) -> list[str]:
    out: list[str] = []
    emitters: list[str] = []
    renderers: list[str] = []
    modules: list[str] = []

    for e in exports:
        t = e.get("Type", "")
        p = e.get("Properties") or {}
        name = e.get("Name", "?")
        if t in ("NiagaraSystem", "ParticleSystem"):
            out.append(f"[{t}] {name}")
        elif t in ("NiagaraEmitter", "ParticleSpriteEmitter", "ParticleMeshEmitter", "ParticleEmitter"):
            ename = p.get("EmitterName") or name
            emitters.append(ename)
            for lod_ref in p.get("LODLevels") or []:
                lod = resolve_ref(exports, lod_ref)
                if not lod:
                    continue
                lp = lod.get("Properties") or {}
                refs = [lp.get("RequiredModule"), lp.get("SpawnModule"), lp.get("TypeDataModule")]
                refs.extend(lp.get("Modules") or [])
                for mref in refs:
                    mod = resolve_ref(exports, mref)
                    if not mod:
                        continue
                    mp = mod.get("Properties") or {}
                    mt = mod.get("Type", "")
                    if mp.get("bEnabled") is False and mt != "ParticleModulePivotOffset":
                        continue
                    if mt == "ParticleModuleRequired":
                        mat = obj_name(mp.get("Material"))
                        delay = fmt_dist(mp.get("EmitterDelay")) if "EmitterDelay" in mp else "0"
                        sub = f" subUV={mp.get('SubImages_Horizontal', 1)}x{mp.get('SubImages_Vertical', 1)}" if ("SubImages_Horizontal" in mp or "SubImages_Vertical" in mp) else ""
                        renderers.append(f"{ename}:Sprite mat={mat} delay={delay}{sub}")
                    elif mt.startswith("ParticleModuleTypeData"):
                        kind = mt.removeprefix("ParticleModuleTypeData")
                        mesh = obj_name(mp.get("Mesh"))
                        renderers.append(f"{ename}:{kind}" + (f" mesh={mesh}" if mesh else ""))
        elif "RendererProperties" in t:
            kind = t.replace("Niagara", "").replace("RendererProperties", "")
            mat = obj_name(p.get("Material") or p.get("OverrideMaterials"))
            sub = f" subUV={p['SubImageSize']}" if "SubImageSize" in p else ""
            renderers.append(f"{kind}" + (f" mat={mat}" if mat else "") + sub)
        elif t.startswith("ParticleModule"):
            if p.get("bEnabled") is False and t != "ParticleModulePivotOffset":
                continue
            short = t.removeprefix("ParticleModule")
            details: list[str] = []
            for k in (
                "Rate", "RateScale", "BurstList", "Lifetime", "StartLocation",
                "StartVelocity", "StartSize", "StartRotation", "StartColor",
                "StartAlpha", "ColorOverLife", "ScaleColor", "AlphaScaleOverLife",
                "PivotOffset", "DynamicParams",
            ):
                if k not in p:
                    continue
                val = p[k]
                if k == "BurstList" and isinstance(val, list):
                    details.append(f"bursts={[(b.get('Count'), b.get('Time')) for b in val[:4]]}")
                elif k == "DynamicParams" and isinstance(val, list):
                    dnames = [f"{d.get('ParamName', '?')}={fmt_dist(d.get('ParamValue'))}" for d in val[:4]]
                    details.append("dyn=" + ",".join(dnames))
                else:
                    details.append(f"{k}={fmt_dist(val)}")
            if details:
                modules.append(f"  {short}: " + " ".join(details[:4]))
        elif t == "NiagaraScript" and "RapidIterationParameters" in p:
            modules.append(f"  NiagaraScript({name}): has RapidIterationParameters")

    if emitters:
        out.append("  Emitters: " + ", ".join(dict.fromkeys(emitters))[:140])
    if renderers:
        out.append("  Renderers: " + "; ".join(renderers[:10]))
    out.extend(modules[:18])
    return out


def inspect_skel_or_anim(exports: list[dict[str, Any]]) -> list[str]:
    out: list[str] = []
    sockets: list[str] = []
    for e in exports:
        t = e.get("Type", "")
        p = e.get("Properties") or {}
        name = e.get("Name", "?")
        if t in ("SkeletalMesh", "Skeleton"):
            ref = e.get("ReferenceSkeleton") or {}
            bones = [b.get("Name", "?") for b in (ref.get("FinalRefBoneInfo") or [])]
            out.append(f"[{t}] {name} bones={len(bones)}")
            if bones:
                key = [b for b in bones if KEY_BONE_RE.search(b)]
                preview = ", ".join((key or bones)[:14])
                out.append(f"  KeyBones: {preview}" + (" ..." if len(bones) > 14 else ""))
        elif t == "SkeletalMeshSocket":
            sockets.append(f"{p.get('SocketName', name)}@{p.get('BoneName', '?')} loc={fmt_dist(p.get('RelativeLocation'))}")
        elif t == "AnimSequence":
            nf = p.get("NumFrames", e.get("NumFrames", "?"))
            dur = fmt_num(p.get("SequenceLength", "?"))
            rs = fmt_num(p.get("RateScale", 1.0))
            skel = obj_name(p.get("Skeleton"))
            out.append(f"[AnimSequence] {name} frames={nf} len={dur}s rate={rs} skel={skel}")
            notifies = p.get("Notifies") or []
            if notifies:
                n_str = [f"{n.get('NotifyName', '?')}@{fmt_num(n.get('TriggerTimeOffset', n.get('LinkValue', '?')))}" for n in notifies[:10]]
                out.append("  Notifies: " + ", ".join(n_str))
    if sockets:
        out.append("  Sockets: " + "; ".join(sockets[:12]))
    return out


def inspect_file(path: Path) -> list[str]:
    try:
        data = json.loads(path.read_text(encoding="utf-8", errors="replace"))
    except Exception as exc:
        return [f"!! {path.name}: parse error ({exc})"]
    exports = data if isinstance(data, list) else [data]
    types = {e.get("Type", "") for e in exports if isinstance(e, dict)}
    lines: list[str] = []
    for e in exports:
        if isinstance(e, dict) and e.get("Type") == "MaterialInstanceConstant":
            lines.extend(inspect_mic(e))
    if types & {"NiagaraSystem", "ParticleSystem", "NiagaraEmitter", "ParticleSpriteEmitter", "ParticleMeshEmitter"}:
        lines.extend(inspect_vfx(exports))
    if types & {"SkeletalMesh", "Skeleton", "AnimSequence"}:
        lines.extend(inspect_skel_or_anim(exports))
    if not lines:
        summary = ", ".join(sorted(t for t in types if t)[:6]) or "unknown"
        lines.append(f"[Other] {path.name}: types={summary} ({len(exports)} exports)")
    return lines


def gather_paths(inputs: list[str]) -> list[Path]:
    files: list[Path] = []
    for raw in inputs:
        p = Path(raw)
        if p.is_dir():
            files.extend(sorted(p.rglob("*.json")))
        elif p.is_file():
            files.append(p)
    return files


def main() -> int:
    ap = argparse.ArgumentParser(description="Compact FModel JSON inspector (<100 lines).")
    ap.add_argument("paths", nargs="+", help="One or more FModel .json files or a skin directory.")
    ap.add_argument("--max-lines", type=int, default=95, help="Hard output line cap (default: 95).")
    args = ap.parse_args()

    files = gather_paths(args.paths)
    if not files:
        print("No .json files found.", file=sys.stderr)
        return 1

    out: list[str] = [f"=== FModel Inspect ({len(files)} file(s)) ==="]
    for f in files:
        out.append(f"--- {f.name} ---")
        out.extend(inspect_file(f))
        if len(out) >= args.max_lines:
            break
    if len(out) > args.max_lines:
        omitted = len(out) - (args.max_lines - 1)
        out = out[: args.max_lines - 1] + [f"... truncated ({omitted} more lines; pass narrower file paths or --max-lines)"]
    print("\n".join(out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
