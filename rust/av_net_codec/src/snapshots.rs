use crate::events::{
    read_events, read_identity, write_events, write_identity, DuelEnd, DuelPhase, EventBatch,
    RoomEvent, MAX_DUEL_MAP_ID, MAX_DUEL_SCENE_ID, MAX_DUEL_WEAPON_ID,
};
use crate::transport::{Tick, MAX_SEALED_BODY};
use bytes::{Buf, BufMut, BytesMut};

pub const ROOM_CAPACITY: usize = 2;
pub const PLAYER_FIELD_COUNT: usize = 30;
pub const MISSING_REACTION: u32 = 0xffff_ffff;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct WeaponSnapshot {
    pub stance: u8,
    pub slot: u8,
    pub zoom: u8,
    pub burst: u8,
    pub magazine: u16,
    pub ads: u16,
    pub reload: u16,
    pub equip: u16,
    pub zoom_lock: u16,
    pub health: u16,
    pub armor: u16,
    pub magazines: u32,
    pub fire_age: u16,
}

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct PlayerState {
    pub id: u64,
    pub pos: [f64; 3],
    pub vel: [f64; 3],
    pub yaw: f64,
    pub pitch: f64,
    pub crouch_amount: f64,
    pub grounded: bool,
    pub stationary_ticks: u64,
    pub jump_start_y: f64,
    pub jump_high_y: f64,
    pub land_slow_elapsed: f64,
    pub land_slow_intensity: f64,
    pub in_kill_volume: bool,
    pub weapon: WeaponSnapshot,
}

impl Default for PlayerState {
    fn default() -> Self {
        Self {
            id: 0,
            pos: [0.0; 3],
            vel: [0.0; 3],
            yaw: 0.0,
            pitch: 0.0,
            crouch_amount: 0.0,
            grounded: true,
            stationary_ticks: 0,
            jump_start_y: 0.0,
            jump_high_y: 0.0,
            land_slow_elapsed: 0.0,
            land_slow_intensity: 0.0,
            in_kill_volume: false,
            weapon: WeaponSnapshot::default(),
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct DuelShotStats {
    pub fired: bool,
    pub hit: bool,
    pub counter_strafe: bool,
    pub zone_hits: [u16; 3],
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DuelResult {
    pub round: u32,
    pub setup: u16,
    pub winner: u8,
    pub damage: [u16; 2],
    pub reaction: [u32; 2],
    pub duration: u32,
    pub reason: DuelEnd,
    pub scene: Vec<u8>,
    pub shots: [DuelShotStats; 2],
    pub map: Vec<u8>,
    pub map_generation: u32,
}

impl Default for DuelResult {
    fn default() -> Self {
        Self {
            round: 0,
            setup: 0,
            winner: 0,
            damage: [0; 2],
            reaction: [MISSING_REACTION, MISSING_REACTION],
            duration: 0,
            reason: DuelEnd::Timeout,
            scene: Vec::new(),
            shots: [DuelShotStats::default(); 2],
            map: Vec::new(),
            map_generation: 0,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DuelState {
    pub phase: DuelPhase,
    pub round: u32,
    pub deadline: Tick,
    pub slot: u8,
    pub attacker: bool,
    pub peek: [i32; 2],
    pub enemy_pulse: [i32; 2],
    pub score: [u32; 2],
    pub result: DuelResult,
    pub paused: bool,
    pub votes: u8,
    pub flags: u8,
    pub map_generation: u32,
    pub load_id: u32,
    pub scene_limit: u16,
    pub death_tick: Tick,
    pub next_freeze: Tick,
    pub map: Vec<u8>,
    pub loading_map: Vec<u8>,
    pub weapon: Vec<u8>,
    pub flag_failures: u8,
    pub any_loadout: bool,
    pub other_weapon: Vec<u8>,
}

impl Default for DuelState {
    fn default() -> Self {
        Self {
            phase: DuelPhase::Waiting,
            round: 0,
            deadline: 0,
            slot: 0,
            attacker: false,
            peek: [0; 2],
            enemy_pulse: [0; 2],
            score: [0; 2],
            result: DuelResult::default(),
            paused: false,
            votes: 0,
            flags: 0,
            map_generation: 0,
            load_id: 0,
            scene_limit: 0,
            death_tick: 0,
            next_freeze: 0,
            map: Vec::new(),
            loading_map: Vec::new(),
            weapon: Vec::new(),
            flag_failures: 0,
            any_loadout: false,
            other_weapon: Vec::new(),
        }
    }
}

#[derive(Debug, Clone, PartialEq, Default)]
pub struct Snapshot {
    pub tick: Tick,
    pub players: [PlayerState; ROOM_CAPACITY],
    pub duel: Option<DuelState>,
    pub generation: u32,
}

fn put_f64_if_changed(
    buf: &mut BytesMut,
    val: f64,
    prev: f64,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u64_le(val.to_bits());
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn put_u64_if_changed(
    buf: &mut BytesMut,
    val: u64,
    prev: u64,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u64_le(val);
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn put_u32_if_changed(
    buf: &mut BytesMut,
    val: u32,
    prev: u32,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u32_le(val);
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn put_u16_if_changed(
    buf: &mut BytesMut,
    val: u16,
    prev: u16,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u16_le(val);
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn put_u8_if_changed(
    buf: &mut BytesMut,
    val: u8,
    prev: u8,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u8(val);
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn put_bool_if_changed(
    buf: &mut BytesMut,
    val: bool,
    prev: bool,
    mask: &mut u64,
    bit: &mut u64,
) {
    if val != prev {
        buf.put_u8(u8::from(val));
        *mask |= *bit;
    }
    *bit <<= 1;
}

fn encode_player_delta(
    buf: &mut BytesMut,
    p: &PlayerState,
    prev: &PlayerState,
    mask: &mut u64,
    bit: &mut u64,
) {
    put_u64_if_changed(buf, p.id, prev.id, mask, bit);
    put_f64_if_changed(buf, p.pos[0], prev.pos[0], mask, bit);
    put_f64_if_changed(buf, p.pos[1], prev.pos[1], mask, bit);
    put_f64_if_changed(buf, p.pos[2], prev.pos[2], mask, bit);
    put_f64_if_changed(buf, p.vel[0], prev.vel[0], mask, bit);
    put_f64_if_changed(buf, p.vel[1], prev.vel[1], mask, bit);
    put_f64_if_changed(buf, p.vel[2], prev.vel[2], mask, bit);
    put_f64_if_changed(buf, p.yaw, prev.yaw, mask, bit);
    put_f64_if_changed(buf, p.pitch, prev.pitch, mask, bit);
    put_f64_if_changed(buf, p.crouch_amount, prev.crouch_amount, mask, bit);
    put_bool_if_changed(buf, p.grounded, prev.grounded, mask, bit);
    put_u64_if_changed(buf, p.stationary_ticks, prev.stationary_ticks, mask, bit);
    put_f64_if_changed(buf, p.jump_start_y, prev.jump_start_y, mask, bit);
    put_f64_if_changed(buf, p.jump_high_y, prev.jump_high_y, mask, bit);
    put_f64_if_changed(buf, p.land_slow_elapsed, prev.land_slow_elapsed, mask, bit);
    put_f64_if_changed(buf, p.land_slow_intensity, prev.land_slow_intensity, mask, bit);
    put_bool_if_changed(buf, p.in_kill_volume, prev.in_kill_volume, mask, bit);
    put_u8_if_changed(buf, p.weapon.stance, prev.weapon.stance, mask, bit);
    put_u8_if_changed(buf, p.weapon.slot, prev.weapon.slot, mask, bit);
    put_u8_if_changed(buf, p.weapon.zoom, prev.weapon.zoom, mask, bit);
    put_u8_if_changed(buf, p.weapon.burst, prev.weapon.burst, mask, bit);
    put_u16_if_changed(buf, p.weapon.magazine, prev.weapon.magazine, mask, bit);
    put_u16_if_changed(buf, p.weapon.ads, prev.weapon.ads, mask, bit);
    put_u16_if_changed(buf, p.weapon.reload, prev.weapon.reload, mask, bit);
    put_u16_if_changed(buf, p.weapon.equip, prev.weapon.equip, mask, bit);
    put_u16_if_changed(buf, p.weapon.zoom_lock, prev.weapon.zoom_lock, mask, bit);
    put_u16_if_changed(buf, p.weapon.health, prev.weapon.health, mask, bit);
    put_u16_if_changed(buf, p.weapon.armor, prev.weapon.armor, mask, bit);
    put_u32_if_changed(buf, p.weapon.magazines, prev.weapon.magazines, mask, bit);
    put_u16_if_changed(buf, p.weapon.fire_age, prev.weapon.fire_age, mask, bit);
}

fn get_f64_if_set(rest: &mut &[u8], val: &mut f64, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.len() < 8 {
        return false;
    }
    let v = f64::from_bits(rest.get_u64_le());
    if !v.is_finite() {
        return false;
    }
    *val = v;
    true
}

fn get_u64_if_set(rest: &mut &[u8], val: &mut u64, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.len() < 8 {
        return false;
    }
    *val = rest.get_u64_le();
    true
}

fn get_u32_if_set(rest: &mut &[u8], val: &mut u32, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.len() < 4 {
        return false;
    }
    *val = rest.get_u32_le();
    true
}

fn get_u16_if_set(rest: &mut &[u8], val: &mut u16, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.len() < 2 {
        return false;
    }
    *val = rest.get_u16_le();
    true
}

fn get_u8_if_set(rest: &mut &[u8], val: &mut u8, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.is_empty() {
        return false;
    }
    *val = rest.get_u8();
    true
}

fn get_bool_if_set(rest: &mut &[u8], val: &mut bool, mask: &mut u64) -> bool {
    let set = (*mask & 1) != 0;
    *mask >>= 1;
    if !set {
        return true;
    }
    if rest.is_empty() {
        return false;
    }
    let b = rest.get_u8();
    if b > 1 {
        return false;
    }
    *val = b != 0;
    true
}

fn decode_player_delta(rest: &mut &[u8], p: &mut PlayerState, mask: &mut u64) -> bool {
    let ok = get_u64_if_set(rest, &mut p.id, mask)
        && get_f64_if_set(rest, &mut p.pos[0], mask)
        && get_f64_if_set(rest, &mut p.pos[1], mask)
        && get_f64_if_set(rest, &mut p.pos[2], mask)
        && get_f64_if_set(rest, &mut p.vel[0], mask)
        && get_f64_if_set(rest, &mut p.vel[1], mask)
        && get_f64_if_set(rest, &mut p.vel[2], mask)
        && get_f64_if_set(rest, &mut p.yaw, mask)
        && get_f64_if_set(rest, &mut p.pitch, mask)
        && get_f64_if_set(rest, &mut p.crouch_amount, mask)
        && get_bool_if_set(rest, &mut p.grounded, mask)
        && get_u64_if_set(rest, &mut p.stationary_ticks, mask)
        && get_f64_if_set(rest, &mut p.jump_start_y, mask)
        && get_f64_if_set(rest, &mut p.jump_high_y, mask)
        && get_f64_if_set(rest, &mut p.land_slow_elapsed, mask)
        && get_f64_if_set(rest, &mut p.land_slow_intensity, mask)
        && get_bool_if_set(rest, &mut p.in_kill_volume, mask)
        && get_u8_if_set(rest, &mut p.weapon.stance, mask)
        && get_u8_if_set(rest, &mut p.weapon.slot, mask)
        && get_u8_if_set(rest, &mut p.weapon.zoom, mask)
        && get_u8_if_set(rest, &mut p.weapon.burst, mask)
        && get_u16_if_set(rest, &mut p.weapon.magazine, mask)
        && get_u16_if_set(rest, &mut p.weapon.ads, mask)
        && get_u16_if_set(rest, &mut p.weapon.reload, mask)
        && get_u16_if_set(rest, &mut p.weapon.equip, mask)
        && get_u16_if_set(rest, &mut p.weapon.zoom_lock, mask)
        && get_u16_if_set(rest, &mut p.weapon.health, mask)
        && get_u16_if_set(rest, &mut p.weapon.armor, mask)
        && get_u32_if_set(rest, &mut p.weapon.magazines, mask)
        && get_u16_if_set(rest, &mut p.weapon.fire_age, mask);
    ok && p.weapon.slot <= 3 && !(p.id == 0 && *p != PlayerState::default())
}

pub fn encode_snapshot(
    snapshot: &Snapshot,
    mut baseline: u64,
    prior: Option<&Snapshot>,
    event_through: u64,
    events: &[RoomEvent],
) -> (Vec<u8>, usize) {
    let default_snap = Snapshot::default();
    let prior_ref = match prior {
        Some(p) if baseline != 0 && p.generation == snapshot.generation => p,
        _ => {
            baseline = 0;
            &default_snap
        }
    };

    let mut body = BytesMut::with_capacity(512);
    let mask_index = body.len();
    body.put_u64_le(0);

    let mut mask = 0u64;
    let mut bit = 1u64;
    for i in 0..ROOM_CAPACITY {
        encode_player_delta(
            &mut body,
            &snapshot.players[i],
            &prior_ref.players[i],
            &mut mask,
            &mut bit,
        );
    }
    body[mask_index..mask_index + 8].copy_from_slice(&mask.to_le_bytes());

    if let Some(d) = &snapshot.duel {
        body.put_u8(d.phase as u8);
        body.put_u32_le(d.round);
        body.put_u64_le(d.deadline);
        body.put_u8(d.slot);
        body.put_u8(u8::from(d.attacker));
        for v in d.peek {
            body.put_i32_le(v);
        }
        for v in d.enemy_pulse {
            body.put_i32_le(v);
        }
        for v in d.score {
            body.put_u32_le(v);
        }
        body.put_u32_le(d.result.round);
        body.put_u16_le(d.result.setup);
        body.put_u8(d.result.winner);
        for v in d.result.damage {
            body.put_u16_le(v);
        }
        for v in d.result.reaction {
            body.put_u32_le(v);
        }
        body.put_u32_le(d.result.duration);
        for s in &d.result.shots {
            body.put_u8(u8::from(s.fired));
            body.put_u8(u8::from(s.hit));
            body.put_u8(u8::from(s.counter_strafe));
            for z in s.zone_hits {
                body.put_u16_le(z);
            }
        }
        body.put_u8(u8::from(d.paused));
        body.put_u8(d.votes);
        body.put_u8(d.flags);
        body.put_u8(d.flag_failures);
        body.put_u8(d.result.reason as u8);
        write_identity(&mut body, &d.result.scene, MAX_DUEL_SCENE_ID);
        write_identity(&mut body, &d.result.map, MAX_DUEL_MAP_ID);
        body.put_u32_le(d.result.map_generation);
        body.put_u32_le(d.map_generation);
        body.put_u32_le(d.load_id);
        body.put_u16_le(d.scene_limit);
        body.put_u64_le(d.death_tick);
        body.put_u64_le(d.next_freeze);
        write_identity(&mut body, &d.map, MAX_DUEL_MAP_ID);
        write_identity(&mut body, &d.loading_map, MAX_DUEL_MAP_ID);
        write_identity(&mut body, &d.weapon, MAX_DUEL_WEAPON_ID);
        body.put_u8(u8::from(d.any_loadout));
        write_identity(&mut body, &d.other_weapon, MAX_DUEL_WEAPON_ID);
    }

    const PREFIX_SIZE: usize = 8 + 8 + 4;
    const EVENT_HEADER: usize = 8 + 1;
    const RESERVED_BYTES: usize = 32;
    let base_size = PREFIX_SIZE + body.len() + EVENT_HEADER;
    let event_bytes = (MAX_SEALED_BODY - RESERVED_BYTES).saturating_sub(base_size);

    let mut out = BytesMut::with_capacity(PREFIX_SIZE + EVENT_HEADER + body.len() + event_bytes);
    out.put_u64_le(snapshot.tick);
    out.put_u64_le(baseline);
    out.put_u32_le(snapshot.generation);
    let written = write_events(&mut out, event_through, events, event_bytes);
    out.put_slice(&body);
    (out.to_vec(), written)
}

fn read_duel_shots(rest: &mut &[u8]) -> Option<[DuelShotStats; 2]> {
    let mut out = [DuelShotStats::default(); 2];
    for s in &mut out {
        if rest.len() < 9 {
            return None;
        }
        let fired = rest.get_u8();
        let hit = rest.get_u8();
        let counter_strafe = rest.get_u8();
        if fired > 1 || hit > 1 || counter_strafe > 1 {
            return None;
        }
        s.fired = fired != 0;
        s.hit = hit != 0;
        s.counter_strafe = counter_strafe != 0;
        for z in &mut s.zone_hits {
            *z = rest.get_u16_le();
        }
    }
    Some(out)
}

pub fn decode_snapshot<F>(
    mut rest: &[u8],
    lookup_baseline: F,
) -> Option<(Snapshot, EventBatch)>
where
    F: FnOnce(u64) -> Option<Snapshot>,
{
    if rest.len() < 20 {
        return None;
    }
    let tick = rest.get_u64_le();
    let baseline = rest.get_u64_le();
    let generation = rest.get_u32_le();
    let events = read_events(&mut rest, tick, generation)?;
    if rest.len() < 8 {
        return None;
    }
    let mut mask = rest.get_u64_le();
    if (mask >> (PLAYER_FIELD_COUNT * ROOM_CAPACITY)) != 0 {
        return None;
    }
    let prior = if baseline == 0 {
        Snapshot::default()
    } else {
        let p = lookup_baseline(baseline)?;
        if p.generation != generation {
            return None;
        }
        p
    };

    let mut players = prior.players;
    for player in &mut players {
        if !decode_player_delta(&mut rest, player, &mut mask) {
            return None;
        }
    }

    let duel = if !rest.is_empty() {
        if rest.len() < 73 {
            return None;
        }
        let phase = DuelPhase::from_u8(rest.get_u8())?;
        let round = rest.get_u32_le();
        let deadline = rest.get_u64_le();
        let slot = rest.get_u8();
        let attacker = rest.get_u8();
        if (slot as usize) >= ROOM_CAPACITY || attacker > 1 {
            return None;
        }
        let peek = [rest.get_i32_le(), rest.get_i32_le()];
        let enemy_pulse = [rest.get_i32_le(), rest.get_i32_le()];
        let score = [rest.get_u32_le(), rest.get_u32_le()];
        let res_round = rest.get_u32_le();
        let res_setup = rest.get_u16_le();
        let res_winner = rest.get_u8();
        if res_round > round || (res_winner as usize) > ROOM_CAPACITY {
            return None;
        }
        let res_damage = [rest.get_u16_le(), rest.get_u16_le()];
        let res_reaction = [rest.get_u32_le(), rest.get_u32_le()];
        let res_duration = rest.get_u32_le();
        let res_shots = read_duel_shots(&mut rest)?;
        if rest.len() < 5 {
            return None;
        }
        let paused = rest.get_u8();
        let votes = rest.get_u8();
        let flags = rest.get_u8();
        let flag_failures = rest.get_u8();
        let reason = DuelEnd::from_u8(rest.get_u8())?;
        if paused > 1 || votes > 3 || flags > 3 || flag_failures > 3 {
            return None;
        }
        let res_scene = read_identity(&mut rest, MAX_DUEL_SCENE_ID)?;
        let res_map = read_identity(&mut rest, MAX_DUEL_MAP_ID)?;
        if rest.len() < 30 {
            return None;
        }
        let res_map_generation = rest.get_u32_le();
        let map_generation = rest.get_u32_le();
        let load_id = rest.get_u32_le();
        let scene_limit = rest.get_u16_le();
        let death_tick = rest.get_u64_le();
        let next_freeze = rest.get_u64_le();
        let map = read_identity(&mut rest, MAX_DUEL_MAP_ID)?;
        let loading_map = read_identity(&mut rest, MAX_DUEL_MAP_ID)?;
        let weapon = read_identity(&mut rest, MAX_DUEL_WEAPON_ID)?;
        if rest.is_empty() {
            return None;
        }
        let any_loadout = rest.get_u8();
        if any_loadout > 1 {
            return None;
        }
        let other_weapon = read_identity(&mut rest, MAX_DUEL_WEAPON_ID)?;

        Some(DuelState {
            phase,
            round,
            deadline,
            slot,
            attacker: attacker != 0,
            peek,
            enemy_pulse,
            score,
            result: DuelResult {
                round: res_round,
                setup: res_setup,
                winner: res_winner,
                damage: res_damage,
                reaction: res_reaction,
                duration: res_duration,
                reason,
                scene: res_scene,
                shots: res_shots,
                map: res_map,
                map_generation: res_map_generation,
            },
            paused: paused != 0,
            votes,
            flags,
            map_generation,
            load_id,
            scene_limit,
            death_tick,
            next_freeze,
            map,
            loading_map,
            weapon,
            flag_failures,
            any_loadout: any_loadout != 0,
            other_weapon,
        })
    } else {
        None
    };

    if !rest.is_empty() {
        return None;
    }

    Some((
        Snapshot {
            tick,
            players,
            duel,
            generation,
        },
        events,
    ))
}
