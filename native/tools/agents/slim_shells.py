"""Supply missing cosmetic shell meshes for the two animated Shorty sockets.

Run with an existing shorty.pack to upgrade its local asset copy without needing
the entire original export. Re-running on the same pack is a no-op.
"""
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image

from agent_pack import validate, write


def add_shells(doc, payload, images, world, *, donor_sk=None):
    if "reloadRound" in doc:
        if donor_sk is not None:
            raise ValueError("Existing Pump reloadRound; refusing to replace it")
        return payload
    sk = donor_sk if donor_sk is not None else doc["gun"]["skeleton"]
    names = sk["names"]
    bind = world(sk)
    # Work in source-gun bind space; the original reload animates these two
    # sockets independently. Bullet1 is a socket under Bullet, not a third round.
    js = [names.index(k) for k in ("Bullet", "Bullet2")]
    centers = [bind[j][:3, 3] for j in js]
    forward = bind[names.index("Muzzle")][:3, 3] - np.mean(centers, axis=0)
    forward /= np.linalg.norm(forward)
    side = centers[0] - centers[1]
    side -= forward * np.dot(forward, side)
    spacing = np.linalg.norm(side)
    assert 2 < spacing < 8, spacing
    side /= spacing
    up = np.cross(forward, side)
    radius = .28 * spacing
    if donor_sk is not None:
        # Move the Shorty artwork to the single authored Pump Bullet marker.
        # Keep the original radius, axial extent, and material.
        assert doc["anims"]["gunReload"]["frames"] == doc["anims"]["armsReload"]["frames"] == 131
        target = doc["gun"]["skeleton"]
        dst = target["names"].index("Bullet")
        dst_bind = world(target)[dst]
        rotation = dst_bind[:3, :3] @ bind[js[0], :3, :3].T
        forward, side, up = (rotation @ axis for axis in (forward, side, up))
        # Shorty's small cosmetic has a different grip; seat it closer to
        # the authored Pump thumb without changing the model or animation.
        center = dst_bind[:3, 3] + dst_bind[:3, :3] @ [-1.25, 0., 0.]
        js, centers = [dst], [center]
    pos, norm, uv, joint, idx = [], [], [], [], []
    def vertex(x, radial, normal, v, j, center):
        pos.append(center + forward*x + radial*radius)
        norm.append(normal)
        uv.append((.5, v))
        joint.append((j, 0, 0, 0))
        return len(pos)-1
    # A small artist-authored sleeve and cap; no external model is redistributed.
    for j, center in zip(js, centers):
        base = len(pos)
        for x, v in ((-1.6,.1),(-1.25,.25),(1.6,.92)):
            for a in range(12):
                angle = math.tau*a/12
                n = math.cos(angle)*side + math.sin(angle)*up
                vertex(x,n,n,v,j,center)
        for tier in range(2):
            for a in range(12):
                lo=base+tier*12+a; nb=base+tier*12+(a+1)%12
                idx.extend((lo,nb,nb+12,lo,nb+12,lo+12))
        for ring,x,v,sign in ((base,-1.6,.1,-1),(base+24,1.6,.92,1)):
            c=vertex(x, np.zeros(3), sign*forward, v, j, center)
            for a in range(12):
                k, n=ring+a, ring+(a+1)%12
                idx.extend((c,k,n) if sign>0 else (c,n,k))
    nv=len(pos)
    raw=b"".join((np.asarray(pos,"<f4").tobytes(),np.asarray(norm,"<f4").tobytes(),
                  np.asarray(uv,"<f4").tobytes(),np.asarray(joint,"u1").tobytes(),
                  bytes((255,0,0,0))*nv,np.asarray(idx,"<u2").tobytes()))
    out=bytearray(payload); out.extend(bytes(-len(out)%4))
    doc["offsets"]["reloadRound.mesh"]=[len(out),len(raw)]
    out.extend(raw)
    slot=len(doc["skinMaterials"])
    doc["reloadRound"]={"verts":nv,"tris":len(idx)//3,
                        "groups":[{"start":0,"count":len(idx),"materialIndex":slot}]}
    doc["reloadRoundWindow"]=[15/130,30/130] if donor_sk is not None else [37/160,60/160]
    tag="shorty-shell-preview"
    doc["skinMaterials"].append({"name":tag,"normalScaleY":-1,"materialMaps":{
        "map":tag+"-color.png","normalMap":tag+"-normal.png","roughnessMap":tag+"-rough.png"}})
    color=Image.new("RGBA",(4,16),(138,42,38,255))
    color.paste((175,134,69,255),(0,0,4,4))
    for channel,im,srgb in (("color",color,True),("normal",Image.new("RGBA",(4,4),(128,128,255,255)),False),
                            ("rough",Image.new("RGBA",(4,4),(255,155,25,0)),False)):
        images["aim-viewmodel/"+tag+"-"+channel+".png"]=(im,srgb)
    return bytes(out)


def upgrade(path):
    import importlib
    from agent_pack import encode
    textures={}
    raw=validate(path,textures=textures)[0]
    blobs={k:bytes(v) for k,v in raw.items()}
    manifest="aim-viewmodel/shorty.json"; payload="aim-viewmodel/shorty.bin"
    doc=json.loads(blobs[manifest])
    if "reloadRound" in doc:
        if doc.get("reloadRoundWindow") != [37/160,60/160]:
            raise ValueError("Existing reloadRound is not this upgrade; leaving it alone")
        return
    images={k:(Image.fromarray(pixels),srgb) for k,(srgb,pixels) in textures.items()}
    blobs[payload]=add_shells(doc,blobs[payload],images,importlib.import_module("import-agent").world)
    blobs[manifest]=encode(doc)
    write(path,blobs,images)


if __name__=="__main__":
    import argparse
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack",type=Path)
    upgrade(parser.parse_args().pack)
