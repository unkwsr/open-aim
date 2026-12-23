"""Prepare the optional native S0 audio layer from local PCM and exported montage notifies.

No game assets are shipped by this tool. --plan is read-only. --write stages a
bounded, self-contained directory and backs up only a previous stock-s0 layer.
Requires Python 3.10+ and numpy; all input WAVs must be PCM16/48 kHz.
"""
from __future__ import annotations

import argparse
from collections import defaultdict
import hashlib
import io
import json
import math
from pathlib import Path
import re
import shutil
import struct
import tempfile
import wave
import os

import numpy as np

NATIVE = Path(__file__).resolve().parents[2]
IDS = dict(zip(
    "HMG LMG AK BattleRifle Burst Carbine AutoShotgun PumpShotgun AutoPistol BasePistol Compact Luger "
    "Revolver Slim Boltsniper DMR Doublesniper Leversniper MP5 Vector Deadeye_Ability_Q Deadeye_Ability_X".split(),
    "odin ares vandal warden bulldog phantom judge bucky frenzy classic bandit ghost sheriff shorty "
    "operator guardian outlaw marshal spectre stinger headhunter tourdeforce".split(), strict=True))
ASPECTS = {"toward": "front", "beside": "side", "away": "back"}
RATE = 48000
PEAK = 0.85
MIB = 1024 * 1024


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def pack_json(path, names):
    """Read selected JSON blobs without loading image data or animation tracks."""
    result = {}
    with path.open("rb") as f:
        header = f.read(76)
        if header[:12] != b"AIMVALPK\x01\x00\x00\x00" or header[36:] != bytes(40):
            raise ValueError(f"Unsupported pack format: {path.name}")
        count, = struct.unpack("<Q", f.read(8))
        if count > 10000:
            raise ValueError("Invalid pack blob count")
        for _ in range(count):
            length, = struct.unpack("<Q", f.read(8))
            if length > 65536:
                raise ValueError("Invalid pack blob name")
            name = f.read(length).decode()
            size, = struct.unpack("<Q", f.read(8))
            if size > path.stat().st_size - f.tell():
                raise ValueError("Truncated pack blob")
            if name in names:
                result[name] = json.loads(f.read(size))
            else:
                f.seek(size, 1)
    return result


def event_key(name):
    name = re.sub(r"[^a-z0-9]", "", name.lower())
    return name.replace("headhunter", "abilityq").replace("tourdeforce", "abilityx")


def sample_shape(path):
    with wave.open(str(path), "rb") as inp:
        nch, sw, sr, frames, encoding, _ = inp.getparams()
        if (nch not in (1, 2) or sw != 2 or sr != RATE or encoding != "NONE"
                or not 1 <= frames <= RATE * 60):
            raise ValueError(f"Unsupported PCM format {path}")
        return frames, nch


def pcm(path, channels):
    with wave.open(str(path), "rb") as f:
        arr = np.frombuffer(f.readframes(f.getnframes()), dtype="<i2").astype(np.float32)
        arr = arr.reshape(-1, f.getnchannels()) / 32768
    if arr.shape[1] == channels:
        return arr
    return np.repeat(arr, channels, axis=1) if channels == 2 else arr.mean(axis=1, keepdims=True)


def loudest_rms(data):
    # Approximation of the project's loudest-100-ms fire metric, not Wwise/LUFS parity.
    power = np.mean(np.square(data), axis=1, dtype=np.float64)
    size = min(RATE // 10, len(power))
    acc = np.concatenate(([0.], np.cumsum(power, dtype=np.float64)))
    return math.sqrt(float(np.max((acc[size:] - acc[:-size]) / size)))


def mix_layers(sources, channels, target_db=None):
    arrays = [(pcm(path, channels), 10 ** (db / 20)) for path, db in sources]
    out = np.zeros((max(len(arr) for arr, _ in arrays), channels), dtype=np.float32)
    for arr, gain in arrays:
        out[:len(arr)] += arr * gain
    peak = float(np.max(np.abs(out)))
    norm = 1.
    if target_db is not None:
        rms = loudest_rms(out)
        if rms > 0:
            norm = min(4., 10 ** (target_db / 20) / rms)
    if peak > 0:
        norm = min(norm, PEAK / peak)
    out *= norm
    if not np.all(np.isfinite(out)):
        raise ValueError("Nonfinite PCM")
    return np.rint(out * 32767).astype("<i2")


def wav_bytes(array):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setparams((array.shape[1], 2, RATE, len(array), "NONE", "not compressed"))
        w.writeframes(array.tobytes())
    return buf.getvalue()


def layer_name(name):
    if re.fullmatch(r"\d+_\d+", name):
        return name
    # Group author-named variants, retaining layer names and not conflating CU and Dist.
    return re.sub(r"_\d+(?:\.wav)?$", "", name, flags=re.I)


def split_event(entries, perspective, aspect=None):
    """One random variant per simultaneous layer. Opaque TP switches are not mixed."""
    relevant = [x for x in entries if x["persp"] in (perspective, "ANY")]
    groups = defaultdict(list)
    by_id = defaultdict(set)
    for row in entries:
        by_id[row["wem_id"]].add(row["persp"])
    for row in relevant:
        key = layer_name(row["layer"])
        # Some numeric LFE clips are cross-listed as both FP and TP in the index.
        if "lfe" in key.lower() or by_id[row["wem_id"]] >= {"FP", "TP"}:
            # Shared variants of a layer are alternatives, not simultaneous WEMs.
            # A separate LFE singleton can share the flattened numeric layer name
            # with a mechanical group, but has its own gain in the source.
            key = f"common:{key}:{float(row['vol_db']):g}"
        groups[key].append(row)
    if perspective == "TP":
        common = {k:v for k,v in groups.items() if k.startswith("common:") or "mech" in k.lower()}
        named = {k:v for k,v in groups.items() if aspect and re.search(r"(?:^|_)cu_" + aspect + r"(?:_|$)", k.lower())}
        if named:
            return {**common, **named}, "named CU aspect"
        # Numeric switches contain no direction/distance label. Choose a coherent
        # actual TP group, not all incompatible close/far switches simultaneously.
        numeric = {k:v for k,v in groups.items() if re.fullmatch(r"1_\d+", k)}
        if numeric:
            best = min(numeric, key=lambda k: (-len(numeric[k]), k))
            return {**common, best:numeric[best]}, "unlabelled TP shared across aspects"
        # Named but not close-range: use a proven same-aspect distant layer.
        dist = {k:v for k,v in groups.items() if aspect and re.search(r"(?:^|_)dist_" + aspect + r"(?:_|$)", k.lower())}
        if dist:
            return {**common, **dist}, "named distant aspect"
        candidates = {k:v for k,v in groups.items() if k not in common}
        if candidates:
            best = min(candidates, key=lambda k: (-len(candidates[k]), k))
            return {**common, best:candidates[best]}, "generic TP shared across aspects"
        return {}, "no TP layer"
    return dict(groups), "FP"


def montage(path):
    """Read explicitly linked audio events from one authored absolute notify timeline."""
    doc = read_json(path)
    obj = next(x for x in doc if x.get("Type") == "AnimMontage")
    props = obj["Properties"]
    events = {}
    for item in doc:
        event = item.get("Properties", {}).get("Event", {}).get("ObjectName", "")
        if item.get("Type") == "Aud_AnimNotify_C" and "'" in event:
            events[item["Name"]] = event.split("'")[1]
    result = []
    for notify in props.get("Notifies", []):
        name = (notify.get("Notify") or {}).get("ObjectName", "").rstrip("'").split(":")[-1]
        if name not in events:
            continue
        if notify.get("LinkMethod") != "EAnimLinkMethod::Absolute":
            raise ValueError(f"Unhandled notify link in {path.name}")
        at = float(notify["LinkValue"])
        if at >= 0 and math.isfinite(at):
            result.append((at, events[name]))
    segs = [x for t in props["SlotAnimTracks"] for x in t["AnimTrack"]["AnimSegments"]]
    if not segs:
        raise ValueError("No montage segments")
    length = max(float(s["StartPos"]) + (float(s["AnimEndTime"])-float(s["AnimStartTime"]))
                 * int(s.get("LoopingCount",1))/abs(float(s.get("AnimPlayRate",1))) for s in segs)
    return length, sorted(set(result))


def linear_hits(events, segments):
    """Map source-time notifies through nonoverlapping piecewise linear playback spans."""
    out = []
    for a,b,x,y in segments:
        if y <= x or b <= a:
            continue
        for t,e in events:
            if x <= t < y:
                out.append((a+(b-a)*(t-x)/(y-x),e))
    return sorted(set(out))


def shell_hits(weapon, n, events, duration, loop, marker):
    interval, seat_at = .5, .3125
    seat, last = marker
    seat_time = duration * seat / last
    lo, hi = loop
    if not 0 < lo < seat_time < hi < duration:
        raise ValueError(f"Unverified shell-loop range for {weapon}: {loop}")
    if weapon == "bucky":
        segs = [(0., interval, 0., seat_time)]
        cycle_to_bound = interval * (hi-seat_time) / (hi-lo)
        for i in range(1,n):
            start=i*interval
            segs.append((start,start+cycle_to_bound,seat_time,hi))
            segs.append((start+cycle_to_bound,start+interval,lo,seat_time))
    else:
        segs=[]
        for i in range(n):
            start=i*interval
            segs.append((start,start+seat_at,lo if i else 0.,seat_time))
            # The final Marshal seat begins the original 1x closing motion;
            # it continues beyond the simulated reload end by the authored
            # duration, rather than compressing the tail into .1875 seconds.
            end=shell_end_seconds(weapon,n,duration,marker) if i==n-1 else start+interval
            segs.append((start+seat_at,end,seat_time,duration if i==n-1 else hi))
    return linear_hits(events,segs)


def shell_end_seconds(weapon,n,duration,marker):
    if weapon=="marshal":
        seat,last=marker
        return (n-1)*.5+.3125+duration*(1-seat/last)
    return n/2


def bandit_phase(p):
    # Same monotonic mapping as render/viewmodel/bandit_reload.hpp, inverse found below.
    if p <= 0 or p >= 146/152:
        return p
    # Spread the animated hand span over the complete gameplay reload, then
    # smoothly traverse the quiet source tail as the viewmodel does.
    hand=p*152*106/146
    # Match the local slowdown over the f27..28 wrist crossing; the f20..35
    # bounds keep the authored magazine-in notify at f35 unchanged.
    offset=hand-27.5
    d=offset/7.5
    if abs(d)<1:
        hand-=.60*offset*(1-d*d)**2
    t=min(1.,max(0.,(hand-102)/(106-102)))
    return (hand+(146-106)*t*t*(3-2*t))/152


def invert_monotonic(fn, y, hi):
    lo=0.
    for _ in range(45):
        mid=(lo+hi)/2
        if fn(mid)<y:lo=mid
        else:hi=mid
    return (lo+hi)/2


class Cooker:
    def __init__(self, source, metadata, native, content=None):
        self.source, self.metadata, self.native=source,metadata,native
        self.content = content if content is not None else native / "assets-local/content"
        self.index=read_json(source/"weapons_audio_index.json")
        self.target=float(read_json(native/"data/audio/loudness-trims.json")["fireTarget"])
        self.rules={w["id"]:w for w in read_json(native/"data/rulesets/upstream-weapons.json")["weapons"]}
        self.files=defaultdict(list)
        self.shapes={}
        for path in sorted((source/"weapons").rglob("*.wav")):
            match=re.search(r"__(\d+)\.wav$",path.name,re.I)
            if match:
                self.files[int(match.group(1))].append(path)
        self.by_event=defaultdict(list)
        for folder,categories in self.index.items():
            for cat,events in categories.items():
                for ev,rows in events.items():
                    self.by_event[event_key(ev)].extend(rows)
        self.recipes={}
        self.report={}
        self.missing=[]
        self.markers={}
        timing=(native/"engine/core/include/av/core/reload_timing.hpp").read_text()
        for line in timing.splitlines():
            if "return {" not in line or "id ==" not in line: continue
            nums=re.search(r"return \{(\d+), (\d+), (\d+)\}",line)
            if nums:
                for ident in re.findall(r'id == "([^"]+)"',line):
                    self.markers[ident]=tuple(map(int,nums.groups()))
        # Outlaw has an explicit ternary Timing in the header, not a simple return {}.
        self.markers["outlaw"]=(86,161,161)
        self.markers["outlaw_empty"]=(170,250,250)

    def source_file(self,wem):
        matches=self.files[wem]
        if not matches:
            return None
        # All files for one WEM represent the same original stream; avoid copying duplicate captures.
        p=matches[0]
        if p not in self.shapes:
            if len(matches) > 1 and len({hashlib.sha256(x.read_bytes()).digest() for x in matches}) != 1:
                raise ValueError(f"Conflicting source WAVs for WEM {wem}")
            self.shapes[p]=sample_shape(p)
        return p

    def recipes_for(self,groups,channels,target=None):
        layers=[]
        for key,rows in sorted(groups.items()):
            unique={}
            for r in rows:
                w=int(r["wem_id"])
                path=self.source_file(w)
                db=float(r["vol_db"])
                if path is not None and math.isfinite(db) and -80<=db<=24:
                    unique.setdefault((w,db),(path,db))
            if unique: layers.append([unique[k] for k in sorted(unique)])
        if not layers:return []
        out=[]
        for v in range(min(8,max(map(len,layers)))):
            combo=tuple(sorted(set(layer[v%len(layer)] for layer in layers),key=lambda p:(str(p[0]),p[1])))
            # Identity is independent of action/weapon; duplicate recipes and finally PCM hashes share files.
            key=(combo,channels,target)
            self.recipes.setdefault(key,None)
            if key not in out:out.append(key)
        return out

    def audio_event(self,event,perspective):
        rows=self.by_event.get(event_key(event),[])
        # These are animation foley events; never synthesize an unstaged perspective.
        # Explicit FP/TP names are trusted even if source index calls them ANY.
        sel=[r for r in rows if r["persp"] in (perspective,"ANY")]
        if not sel:
            self.missing.append(event)
            return []
        return sel

    def action_rows(self,events,scope,max_s):
        result=[]
        by_ms=defaultdict(list)
        for t,e in events:
            if 0<=t<max_s:
                by_ms[max(0,round(t*1000))].append(e)
        for delay,names in sorted(by_ms.items()):
            layers={}
            for ev in sorted(set(names)):
                entries=self.audio_event(ev,scope)
                # RE events contain variant layers; multiple simultaneous notify events are distinct.
                for row in entries:
                    layers.setdefault((ev,layer_name(row["layer"])),[]).append(row)
            keys=self.recipes_for(layers,2 if scope=="FP" else 1)
            if keys:result.append((delay,keys))
        return result

    def register_fire(self,weapon,folder,profile):
        cat=self.index[folder].get("FIRE",self.index[folder].get("ABILITY",{}))
        fires=[(name,rows) for name,rows in cat.items() if "fire" in name.lower()]
        normal=next((x for x in fires if x[0].lower().endswith(("_normal","_auto","_fire1"))), fires[0])
        if weapon=="stinger":
            normal=next(x for x in fires if "last" not in x[0].lower())
        rows=normal[1]
        fp,_=split_event(rows,"FP")
        profile["fire"]=[(0,self.recipes_for(fp,2,self.target))]
        enemy={}
        for name,aspect in ASPECTS.items():
            tp,label=split_event(rows,"TP",aspect)
            enemy[name]=[(0,self.recipes_for(tp,1,self.target))]
            self.report[weapon].setdefault("TP aspects",{})[name]=label
        profile["enemy"]=enemy
        for name,eventrows in fires:
            key=None
            if weapon=="classic" and name.lower().endswith("_triple"):key="alternate"
            elif weapon=="bucky" and name.lower().endswith("_alt"):key="alternate"
            elif weapon=="stinger" and "last_fire" in name.lower():key="fire_last"
            elif weapon=="outlaw" and name.lower().endswith("fire2"):key="fire_last"
            if key:
                fp,_=split_event(eventrows,"FP")
                profile[key]=[(0,self.recipes_for(fp,2,self.target))]
        self.report[weapon]["source_events"]=[n for n,_ in fires]

    def animation_dirs(self,folder,scope):
        if folder.startswith("Deadeye_Ability_"):
            return [self.metadata/"Characters/Deadeye/S0"/folder.removeprefix("Deadeye_")/("1P" if scope=="FP" else "3P")/"Anims"]
        return sorted(self.metadata.glob(f"Equippables/Guns/*/{folder}/S0/{'1P' if scope=='FP' else '3P'}/Anims"))

    def source_montage(self,folder,scope,source):
        paths=[]
        actual=re.sub("_FastEquip$","_Fast_Equip",source)
        for directory in self.animation_dirs(folder,scope):
            paths+=list(directory.glob(source+"_Montage.json"))+list(directory.glob(actual+"_Montage.json"))
        paths=sorted(set(paths))
        if len(paths)==1:return paths[0]
        if paths:return None
        # Some Boltsniper montage names omit _S0; verify linked sequence, never a
        # guessed filename or a different clip with coincidentally similar length.
        for directory in self.animation_dirs(folder,scope):
            for path in directory.glob(scope+"*Montage.json"):
                doc=read_json(path)
                obj=next((x for x in doc if x.get("Type")=="AnimMontage"),None)
                if obj is None:continue
                names={seg.get("AnimReference",{}).get("ObjectName","")
                       for track in obj["Properties"].get("SlotAnimTracks",[])
                       for seg in track["AnimTrack"].get("AnimSegments",[])}
                if names=={f"AnimSequence'{source}'"}:
                    paths.append(path)
        return paths[0] if len(paths)==1 else None

    def weapon_anims(self,weapon):
        stem="default-vandal" if weapon=="vandal" else weapon
        p=self.content/"aim-viewmodel"/(stem+".pack")
        keys=[f"aim-viewmodel/{stem}.json",f"aim-viewmodel/{stem}.equip.json"]
        doc=pack_json(p,keys)
        return doc[keys[0]],doc.get(keys[1],{})

    def fp_actions(self,folder,weapon,profile):
        rig,eq=self.weapon_anims(weapon)
        specs={"equip":eq.get("arms"),"inspect":rig["anims"].get("armsInspect")}
        # X's full materialization clip is stored as armsReload in the current
        # pack, while its ordinary draw uses .equip's FastEquip. Distinct clocks.
        if weapon=="tourdeforce":
            specs["equip_initial"]=rig["anims"].get("armsReload")
        if weapon not in ("tourdeforce","headhunter"):
            specs["reload"]=rig["anims"].get("armsReload")
            specs["reload_empty"]=rig["anims"].get("armsReloadEmpty")
        for key,spec in specs.items():
            if not spec:continue
            path=self.source_montage(folder,"FP",spec["source"])
            if not path:
                self.report[weapon][key]="missing matching source montage"
                continue
            length,events=montage(path)
            if not length>0 or not events:continue
            duration=float(spec["duration"])
            # Retarget source-clock events to the actual packed clip timeline.
            events=[(t*duration/length,e) for t,e in events]
            if key.startswith("reload"):
                ref=float(self.rules[weapon]["reloadSeconds"])
                if key=="reload" and weapon=="outlaw":ref=2.3
                if weapon in ("bucky","marshal"):
                    marker=self.markers[weapon]
                    for n in range(1,6):
                        hits=shell_hits(weapon,n,events,duration,rig["reloadLoops"]["body"],(marker[0],marker[2]))
                        end=shell_end_seconds(weapon,n,duration,(marker[0],marker[2]))
                        rows=self.action_rows(hits,"FP",end)
                        if rows:profile["reload_"+str(n)]=rows
                    self.report[weapon][key]="authored shell loops, 1..5 rounds; Bucky end tail not scheduled after cancel"
                    continue
                seat,active,last=self.markers["outlaw_empty" if key=="reload_empty" else weapon]
                phase=active/last
                timing=([(invert_monotonic(bandit_phase,t/duration,phase)*ref/phase,e)
                         for t,e in events if 0<=t/duration<phase] if weapon=="bandit" else
                        [(t/duration/phase*ref,e) for t,e in events if 0<=t/duration<phase])
                rows=self.action_rows(timing,"FP",ref)
                if rows:profile[key]=rows; profile[key+"_ms"]=round(ref*1000)
            else:
                rate=float(spec.get("rateScale",spec.get("rate",1))) if key.startswith("equip") else 1.
                rows=self.action_rows([(t/rate,e) for t,e in events],"FP",duration/rate)
                if rows:profile[key]=rows
            self.report[weapon][key]=f"{path.stem}; {len(events)} authored notify events, {len(profile.get(key,[]))} resolved rows"

    def tp_actions(self,folder,weapon,profile):
        path=self.content/"equipment"/("weapon-"+weapon+".pack")
        if not path.exists():
            if weapon=="tourdeforce":
                # Runtime X registration will provide a validated pose: use authored normal TP equip clock only.
                candidates=[x for d in self.animation_dirs(folder,"TP") for x in d.glob("TP_Deadeye_S0_X_Sniper_Equip_Montage.json")]
            else:
                return
            clip_times={}
        else:
            clip_times=pack_json(path,["rig.json"])["rig.json"]["clips"]
            candidates=[x for d in self.animation_dirs(folder,"TP") for x in d.glob("TP_*_Montage.json")]
        for action in ("equip","reload"):
            if weapon in ("bucky","marshal") and action=="reload":
                continue # TP pump clock loops with an independently triggered exit.
            source_paths=[p for p in candidates if p.name.lower().endswith("_"+action+"_montage.json")]
            if len(source_paths)!=1:continue
            path=source_paths[0]
            length,events=montage(path)
            if length<=0:continue
            span=float(clip_times.get("TP_"+action,{}).get("duration",length))
            if action=="reload":span=2.3 if weapon=="outlaw" else float(self.rules[weapon]["reloadSeconds"])
            rows=self.action_rows([(t*span/length,e) for t,e in events],"TP",span)
            if rows:profile["enemy_"+action]=rows
            self.report[weapon]["enemy_"+action]=f"{path.stem}; {len(rows)} rows"

    def plan(self):
        manifest={"version":1,"weapons":{}}
        for folder,weapon in IDS.items():
            profile={}
            self.report[weapon]={}
            self.register_fire(weapon,folder,profile)
            self.fp_actions(folder,weapon,profile)
            self.tp_actions(folder,weapon,profile)
            for cue in ("fire","equip","reload","inspect"):
                if cue in profile and not all(rows for _,rows in profile[cue]):raise ValueError(f"Empty {weapon}:{cue}")
                if cue not in profile and cue not in ("reload",):self.report[weapon].setdefault(cue,"not available")
            if any(not rows[0][1] for rows in profile["enemy"].values()):
                raise ValueError(f"No supported TP fire for {weapon}")
            manifest["weapons"][weapon]=profile
        self.manifest=manifest
        return sum(44+2*channels*max(self.shapes[p][0] for p,_ in combo) for combo,channels,_ in self.recipes)

    def render(self,dest):
        clips=dest/"clips"
        clips.mkdir(parents=True)
        for key in self.recipes:
            combo,ch,target=key
            array=mix_layers(combo,ch,target)
            data=wav_bytes(array)
            name=hashlib.sha256(data).hexdigest()+".wav"
            file=clips/name
            if not file.exists():file.write_bytes(data)
            self.recipes[key]="stock-s0/clips/"+name
        def timeline(obj):
            return [[{"path":self.recipes[key],"gain":1.0,"delay_ms":delay} for key in keys]
                    for delay,keys in obj if keys]
        manifest={"version":1,"cooker":"cook-stock-s0","weapons":{}}
        for weapon,profile in self.manifest["weapons"].items():
            out={}
            for name,val in profile.items():
                if name=="enemy":out[name]={aspect:timeline(rows) for aspect,rows in val.items()}
                elif name.endswith("_ms"):out[name]=val
                else:out[name]=timeline(val)
            manifest["weapons"][weapon]=out
        (dest/"manifest.json").write_text(json.dumps(manifest,indent=2,allow_nan=False),encoding="utf-8")
        (dest/"coverage.json").write_text(json.dumps({"weapons":self.report,"missing_notify_events":sorted(set(self.missing))},indent=2),encoding="utf-8")



def validate_layer(root):
    """Check all manifest references, PCM bounds and content identity before publication."""
    doc=read_json(root/"manifest.json")
    if doc.get("version")!=1 or set(doc["weapons"])!=set(IDS.values()):
        raise ValueError("Invalid stock audio manifest")
    referenced=set()
    def check(rows):
        if not 1<=len(rows)<=32:
            raise ValueError("Invalid action length")
        prev=-1
        for variants in rows:
            if not 1<=len(variants)<=8:
                raise ValueError("Invalid sound variant count")
            delay=variants[0]["delay_ms"]
            if not isinstance(delay,int) or delay<prev or delay>120000:
                raise ValueError("Invalid action delay")
            prev=delay
            for clip in variants:
                match=re.fullmatch(r"stock-s0/clips/([0-9a-f]{64}\.wav)",clip["path"])
                if not match or clip["gain"]!=1. or clip["delay_ms"]!=delay:
                    raise ValueError("Invalid clip row")
                referenced.add(match.group(1))
    for weapon,entry in doc["weapons"].items():
        if not {"fire","enemy","equip","inspect"}<=entry.keys():
            raise ValueError(f"Incomplete core cues for {weapon}")
        for key,rows in entry.items():
            if key=="enemy":
                if set(rows)!=set(ASPECTS):
                    raise ValueError("Incomplete gunfire aspect data")
                for timeline in rows.values():check(timeline)
            elif not key.endswith("_ms"):
                check(rows)
            elif not isinstance(rows,int) or not 1<=rows<=120000:
                raise ValueError("Invalid duration metadata")
    files={p.name for p in (root/"clips").glob("*.wav")}
    if files!=referenced:raise ValueError("Missing or orphaned sound files")
    peak=0
    for name in sorted(files):
        p=root/"clips"/name
        if hashlib.sha256(p.read_bytes()).hexdigest()+".wav"!=name:
            raise ValueError(f"Incorrect content hash: {name}")
        frames,channels=sample_shape(p)
        with wave.open(str(p),"rb") as f:
            audio=np.frombuffer(f.readframes(frames),dtype="<i2").astype(np.int32)
        if len(audio)!=frames*channels:
            raise ValueError(f"Truncated PCM: {name}")
        peak=max(peak,int(np.max(np.abs(audio))))
    if peak>round(PEAK*32767):
        raise ValueError("PCM headroom exceeded")
    return len(files),peak


def required_free_bytes(estimated_bytes, minimum_mib=0):
    # Stage and allowance for a prior generation, plus 128 MiB of manifest and
    # filesystem margin. A caller may require larger headroom on their own disk.
    if estimated_bytes < 0 or minimum_mib < 0:
        raise ValueError("Negative space limit")
    return max(256*MIB, 2*estimated_bytes+128*MIB, minimum_mib*MIB)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source",type=Path,required=True)
    parser.add_argument("--metadata",type=Path,required=True)
    parser.add_argument("--native",type=Path,default=NATIVE)
    parser.add_argument("--content",type=Path,help="Read-only input pack root (defaults to --native/assets-local/content)")
    parser.add_argument("--write",action="store_true",help="Stage then replace only stock-s0 directory; otherwise plan")
    parser.add_argument("--max-mib",type=int,default=250,
                        help="Maximum generated layer size in MiB")
    parser.add_argument("--min-free-mib",type=int,default=0,
                        help="Optional minimum free disk space, in addition to estimated staging headroom")
    args=parser.parse_args()
    if args.max_mib<=0 or args.min_free_mib<0:
        parser.error("Space limits must be positive (--max-mib) or nonnegative (--min-free-mib)")
    cook=Cooker(args.source,args.metadata,args.native,args.content)
    estimate=cook.plan()
    print(f"Planned {len(cook.recipes)} unique recipes, upper bound {estimate/MIB:.1f} MiB WAV data")
    for weapon,p in cook.manifest["weapons"].items():
        print(weapon,",".join(f"{key}={len(val)}" for key,val in p.items() if not key.endswith("_ms")))
    print("Unresolved notify events:",len(set(cook.missing)))
    if not args.write:return
    if estimate > args.max_mib*MIB:raise RuntimeError("Plan exceeds approved limit")
    base=args.native.resolve()/"assets-local/content/audio"
    if not base.parent.is_dir():raise FileNotFoundError(base.parent)
    required=required_free_bytes(estimate,args.min_free_mib)
    free=shutil.disk_usage(base.parent).free
    if free < required:
        raise RuntimeError(f"Insufficient free space: {free/MIB:.1f} MiB available, {required/MIB:.1f} MiB required")
    base.mkdir(exist_ok=True)
    # Staging and backup outside the asset search/ship path; original input never touched.
    scratch=args.native.resolve()/"assets-local/_work"
    scratch.mkdir(exist_ok=True)
    target=base/"stock-s0"
    stage=Path(tempfile.mkdtemp(prefix="stock-s0-stage-",dir=scratch))
    try:
        cook.render(stage)
        count,peak=validate_layer(stage)
        print(f"Validated {count} content hashes, PCM16/48k; peak {peak/32767:.5f}")
        actual=sum(p.stat().st_size for p in stage.rglob("*") if p.is_file())
        if actual>args.max_mib*MIB:raise RuntimeError("Output exceeds approved limit")
        backup=None
        if target.exists():
            if read_json(target/"manifest.json").get("cooker")!="cook-stock-s0":
                raise RuntimeError("Refusing to replace a stock-s0 layer not created by this cooker")
            prior={p.relative_to(target):hashlib.sha256(p.read_bytes()).digest()
                   for p in target.rglob("*") if p.is_file()}
            generated={p.relative_to(stage):hashlib.sha256(p.read_bytes()).digest()
                       for p in stage.rglob("*") if p.is_file()}
            if prior==generated:
                print(f"No assets changed: {target}; {actual/MIB:.1f} MiB")
                return
            backup=Path(tempfile.mkdtemp(prefix="stock-s0-backup-",dir=scratch))/"stock-s0"
            os.replace(target,backup)
        try:
            os.replace(stage,target)
        except Exception:
            if backup is not None:os.replace(backup,target)
            raise
        print(f"Installed only {target}; {actual/MIB:.1f} MiB; backup {backup}")
    finally:
        if stage.exists():
            # Only the unique, privately created staging directory (resolved scope asserted).
            assert stage.resolve().parent==scratch.resolve()
            shutil.rmtree(stage)


if __name__=="__main__":
    main()
