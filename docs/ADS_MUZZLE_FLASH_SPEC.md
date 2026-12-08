# ADS muzzle flash like openVaim

Ryan's report (8 Dec 2026): our first person muzzle flash while aiming down sights does not look like openVaim's. Screenshot: C:/Users/Ryan/.t3/userdata/attachments/07a6d643-1d1e-4372-90cd-fa7bc1bce129-de901cc0-f95e-4767-b875-96d1b5b94031.png (Kuronami style Vandal, ADS, a large light blue flame plane over the right half of the view).

## What the code does now

- `engine/render/vfx/system.cpp` 218: muzzle effects ride the animated Muzzle bone, so in ADS the flash sits where the bone is, close to the camera and large on screen.
- There is no per weapon ADS muzzle table in our code (no `adsMuzzle` anywhere in engine, apps, game or data).

## Upstream

`.upstream/open-aim/app/site/next/js/OkAdunfX.js` has a per weapon table `zh` with hip and ADS muzzle points in camera space, for example:

```
const Ih={stem:"viewmodel",muzzle:{x:.163,y:-.0922,z:-1.1344},adsMuzzle:{x:0,y:-.1062,z:-1.1399},sightDistanceCm:48.9,gunTopTan:.029656,adsLiftCm:0},zh={vandal:Ih,phantom:{...},bulldog:{stem:"bulldog",muzzle:{x:.1297,y:-.087,z:-.8348},adsMuzzle:{x:.0035,y:-.0911,z:-.8405},...},operator:{...},classic:{...}
```

Find every reader of `zh` and `adsMuzzle` in that bundle (the table is read by property access, so search for `zh[` and the destructured names near `aim-silencer-world-muzzle`) and record how upstream places, scales and blends the flash between hip and ADS, and whether skin muzzle VFX (Kuronami, Prelude and others in `app/site/aim-viewmodel/*.mjs`) are scaled, hidden or swapped while zoomed.

## Change

1. Port the `zh` table into a data file (for example data/weapons/muzzle.json) with every weapon upstream lists.
2. Place the first person muzzle flash at the upstream point, blended between `muzzle` and `adsMuzzle` by the ADS amount, with upstream's scale and any ADS specific rule for skin VFX.
3. The world muzzle and tracer start stay on the world muzzle point (upstream `aim-silencer-world-muzzle`), and third person is unchanged.
4. Same behavior in drills and Duels.

## Verification

Side by side captures, hip and ADS, single shot and spray, for the default Vandal, Kuronami Vandal, Prelude Vandal, Phantom and Operator, ours against upstream frames, under build/validation/ads-muzzle/. Use the viewmodel capture tooling on `--monitor secondary`.
