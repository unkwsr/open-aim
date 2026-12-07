#![allow(clippy::missing_safety_doc)]

use std::ffi::c_void;
use std::slice;

use bytes::BytesMut;

use crate::events::{
    read_events, read_slot_skins, write_events, write_slot_skins, DuelEnd, DuelPhase, EventBatch,
    EventPayload, FoleyCue, FoleyEvent, HitEvent, KillEvent, RoomEvent, ShotEvent,
    MAX_EVENTS_PER_SNAPSHOT,
};
use crate::moves::{
    decode_moves, encode_moves, MoveBatch, PlayerInput, ShotView, MAX_SHOTS_PER_MOVE,
    MOVE_REDUNDANCY,
};
use crate::snapshots::{
    decode_snapshot, encode_snapshot, DuelResult, DuelShotStats, DuelState, PlayerState, Snapshot,
    WeaponSnapshot, ROOM_CAPACITY,
};
use crate::transport::{
    hello, issue_cookie, mac, message, open, read_challenge, read_kind, same_tag, seal,
    verify_cookie, Header, Kind, ReceiveWindow,
};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct AvBytes {
    pub data: *mut u8,
    pub len: usize,
    pub cap: usize,
}

impl AvBytes {
    fn from_vec(mut v: Vec<u8>) -> Self {
        let ptr = v.as_mut_ptr();
        let len = v.len();
        let cap = v.capacity();
        std::mem::forget(v);
        Self {
            data: ptr,
            len,
            cap,
        }
    }

    fn empty() -> Self {
        Self {
            data: std::ptr::null_mut(),
            len: 0,
            cap: 0,
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct AvSlice {
    pub data: *const u8,
    pub len: usize,
}

impl AvSlice {
    unsafe fn as_slice<'a>(self) -> &'a [u8] {
        if self.data.is_null() || self.len == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.len) }
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvTag {
    pub bytes: [u8; 16],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvHeader {
    pub session: u64,
    pub sequence: u64,
    pub ack: u64,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvChallenge {
    pub nonce: AvTag,
    pub cookie: AvTag,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvReceiveWindow {
    pub newest: u64,
    pub seen: u64,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvStr24 {
    pub data: [u8; 24],
    pub len: u8,
}

impl AvStr24 {
    fn from_slice(s: &[u8]) -> Self {
        let mut out = Self::default();
        let n = s.len().min(24);
        out.data[..n].copy_from_slice(&s[..n]);
        out.len = n as u8;
        out
    }

    fn as_slice(&self) -> &[u8] {
        &self.data[..(self.len as usize).min(24)]
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvStr32 {
    pub data: [u8; 32],
    pub len: u8,
}

impl AvStr32 {
    fn from_slice(s: &[u8]) -> Self {
        let mut out = Self::default();
        let n = s.len().min(32);
        out.data[..n].copy_from_slice(&s[..n]);
        out.len = n as u8;
        out
    }

    fn as_slice(&self) -> &[u8] {
        &self.data[..(self.len as usize).min(32)]
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct AvStr48 {
    pub data: [u8; 48],
    pub len: u8,
}

impl Default for AvStr48 {
    fn default() -> Self {
        Self {
            data: [0; 48],
            len: 0,
        }
    }
}

impl AvStr48 {
    fn from_slice(s: &[u8]) -> Self {
        let mut out = Self::default();
        let n = s.len().min(48);
        out.data[..n].copy_from_slice(&s[..n]);
        out.len = n as u8;
        out
    }

    fn as_slice(&self) -> &[u8] {
        &self.data[..(self.len as usize).min(48)]
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct AvStr64 {
    pub data: [u8; 64],
    pub len: u8,
}

impl Default for AvStr64 {
    fn default() -> Self {
        Self {
            data: [0; 64],
            len: 0,
        }
    }
}

impl AvStr64 {
    fn from_slice(s: &[u8]) -> Self {
        let mut out = Self::default();
        let n = s.len().min(64);
        out.data[..n].copy_from_slice(&s[..n]);
        out.len = n as u8;
        out
    }

    fn as_slice(&self) -> &[u8] {
        &self.data[..(self.len as usize).min(64)]
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvShotEvent {
    pub shot: u32,
    pub shooter: u8,
    pub slot: u8,
    pub origin: [f32; 3],
    pub direction: [f32; 3],
    pub impact: [f32; 3],
    pub normal: [f32; 3],
    pub surface: u8,
    pub contact: bool,
    pub contact_only: bool,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvHitEvent {
    pub shot: u32,
    pub shooter: u8,
    pub victim: u8,
    pub zone: u8,
    pub damage: u16,
    pub absorbed: u16,
    pub point: [f32; 3],
    pub origin: [f32; 3],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvKillEvent {
    pub killer: u8,
    pub victim: u8,
    pub health: u16,
    pub armor: u16,
    pub headshot: bool,
    pub weapon: AvStr32,
    pub skin: AvStr32,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvFoleyEvent {
    pub seat: u8,
    pub cue: u8,
    pub position: [f32; 3],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvFlagEvent {
    pub seats: u8,
    pub scene: AvStr64,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvSkinsEvent {
    pub seat: u8,
    pub skins: [AvStr48; 3],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub union AvEventPayload {
    pub shot: AvShotEvent,
    pub hit: AvHitEvent,
    pub kill: AvKillEvent,
    pub phase: u8,
    pub paused: bool,
    pub vote_seats: u8,
    pub flag: AvFlagEvent,
    pub foley: AvFoleyEvent,
    pub skins: AvSkinsEvent,
}

impl Default for AvEventPayload {
    fn default() -> Self {
        Self { phase: 0 }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvRoomEvent {
    pub id: u64,
    pub tick: u64,
    pub expiry: u64,
    pub generation: u32,
    pub kind: u8,
    pub payload: AvEventPayload,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvEventBatch {
    pub through: u64,
    pub count: u8,
    pub events: [AvRoomEvent; MAX_EVENTS_PER_SNAPSHOT],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvShotView {
    pub tick: u64,
    pub fraction: u16,
    pub snapshot_sequence: u64,
    pub previous_sequence: u64,
    pub present: bool,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvPlayerInput {
    pub tick: u64,
    pub buttons: u32,
    pub move_axes: [i8; 2],
    pub yaw: u16,
    pub pitch: i16,
    pub shot_fractions: [u16; MAX_SHOTS_PER_MOVE],
    pub shot_count: u8,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvMoveBatch {
    pub moves: [AvPlayerInput; MOVE_REDUNDANCY],
    pub count: u8,
    pub views: [[AvShotView; MAX_SHOTS_PER_MOVE]; MOVE_REDUNDANCY],
    pub event_ack: u64,
    pub control: u8,
    pub has_skins: bool,
    pub skins: [AvStr48; 3],
    pub map: AvStr32,
    pub weapon: AvStr24,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvWeaponSnapshot {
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

#[repr(C)]
#[derive(Clone, Copy)]
pub struct AvPlayerState {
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
    pub weapon: AvWeaponSnapshot,
}

impl Default for AvPlayerState {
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
            weapon: AvWeaponSnapshot::default(),
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvDuelShotStats {
    pub fired: bool,
    pub hit: bool,
    pub counter_strafe: bool,
    pub zone_hits: [u16; 3],
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvDuelResult {
    pub round: u32,
    pub setup: u16,
    pub winner: u8,
    pub damage: [u16; 2],
    pub reaction: [u32; 2],
    pub duration: u32,
    pub reason: u8,
    pub scene: AvStr64,
    pub shots: [AvDuelShotStats; 2],
    pub map: AvStr32,
    pub map_generation: u32,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvDuelState {
    pub phase: u8,
    pub round: u32,
    pub deadline: u64,
    pub slot: u8,
    pub attacker: bool,
    pub peek: [i32; 2],
    pub enemy_pulse: [i32; 2],
    pub score: [u32; 2],
    pub result: AvDuelResult,
    pub paused: bool,
    pub votes: u8,
    pub flags: u8,
    pub map_generation: u32,
    pub load_id: u32,
    pub scene_limit: u16,
    pub death_tick: u64,
    pub next_freeze: u64,
    pub map: AvStr32,
    pub loading_map: AvStr32,
    pub weapon: AvStr24,
    pub flag_failures: u8,
    pub any_loadout: bool,
    pub other_weapon: AvStr24,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct AvSnapshot {
    pub tick: u64,
    pub players: [AvPlayerState; ROOM_CAPACITY],
    pub has_duel: bool,
    pub duel: AvDuelState,
    pub generation: u32,
}

pub type AvSnapshotLookupFn =
    Option<unsafe extern "C" fn(ctx: *const c_void, sequence: u64, out: *mut AvSnapshot) -> bool>;

// Conversion helpers

unsafe fn room_event_from_c(e: &AvRoomEvent) -> Option<RoomEvent> {
    let payload = match e.kind {
        0 => {
            let s = unsafe { e.payload.shot };
            EventPayload::Shot(ShotEvent {
                shot: s.shot,
                shooter: s.shooter,
                slot: s.slot,
                origin: s.origin,
                direction: s.direction,
                impact: s.impact,
                normal: s.normal,
                surface: s.surface,
                contact: s.contact,
                contact_only: s.contact_only,
            })
        }
        1 => {
            let h = unsafe { e.payload.hit };
            EventPayload::Hit(HitEvent {
                shot: h.shot,
                shooter: h.shooter,
                victim: h.victim,
                zone: h.zone,
                damage: h.damage,
                absorbed: h.absorbed,
                point: h.point,
                origin: h.origin,
            })
        }
        2 => {
            let k = unsafe { e.payload.kill };
            EventPayload::Kill(KillEvent {
                killer: k.killer,
                victim: k.victim,
                health: k.health,
                armor: k.armor,
                headshot: k.headshot,
                weapon: k.weapon.as_slice().to_vec(),
                skin: k.skin.as_slice().to_vec(),
            })
        }
        3 => EventPayload::Phase(DuelPhase::from_u8(unsafe { e.payload.phase })?),
        4 => EventPayload::Pause(unsafe { e.payload.paused }),
        5 => EventPayload::Vote(unsafe { e.payload.vote_seats }),
        6 => {
            let f = unsafe { e.payload.flag };
            EventPayload::Flag {
                seats: f.seats,
                scene: f.scene.as_slice().to_vec(),
            }
        }
        7 => {
            let f = unsafe { e.payload.foley };
            EventPayload::Foley(FoleyEvent {
                seat: f.seat,
                cue: FoleyCue::from_u8(f.cue)?,
                position: f.position,
            })
        }
        8 => {
            let s = unsafe { e.payload.skins };
            EventPayload::Skins {
                seat: s.seat,
                skins: [
                    s.skins[0].as_slice().to_vec(),
                    s.skins[1].as_slice().to_vec(),
                    s.skins[2].as_slice().to_vec(),
                ],
            }
        }
        _ => return None,
    };
    Some(RoomEvent {
        id: e.id,
        tick: e.tick,
        expiry: e.expiry,
        generation: e.generation,
        payload,
    })
}

fn room_event_to_c(e: &RoomEvent) -> AvRoomEvent {
    let (kind, payload) = match &e.payload {
        EventPayload::Shot(s) => (
            0,
            AvEventPayload {
                shot: AvShotEvent {
                    shot: s.shot,
                    shooter: s.shooter,
                    slot: s.slot,
                    origin: s.origin,
                    direction: s.direction,
                    impact: s.impact,
                    normal: s.normal,
                    surface: s.surface,
                    contact: s.contact,
                    contact_only: s.contact_only,
                },
            },
        ),
        EventPayload::Hit(h) => (
            1,
            AvEventPayload {
                hit: AvHitEvent {
                    shot: h.shot,
                    shooter: h.shooter,
                    victim: h.victim,
                    zone: h.zone,
                    damage: h.damage,
                    absorbed: h.absorbed,
                    point: h.point,
                    origin: h.origin,
                },
            },
        ),
        EventPayload::Kill(k) => (
            2,
            AvEventPayload {
                kill: AvKillEvent {
                    killer: k.killer,
                    victim: k.victim,
                    health: k.health,
                    armor: k.armor,
                    headshot: k.headshot,
                    weapon: AvStr32::from_slice(&k.weapon),
                    skin: AvStr32::from_slice(&k.skin),
                },
            },
        ),
        EventPayload::Phase(p) => (3, AvEventPayload { phase: *p as u8 }),
        EventPayload::Pause(p) => (4, AvEventPayload { paused: *p }),
        EventPayload::Vote(v) => (5, AvEventPayload { vote_seats: *v }),
        EventPayload::Flag { seats, scene } => (
            6,
            AvEventPayload {
                flag: AvFlagEvent {
                    seats: *seats,
                    scene: AvStr64::from_slice(scene),
                },
            },
        ),
        EventPayload::Foley(f) => (
            7,
            AvEventPayload {
                foley: AvFoleyEvent {
                    seat: f.seat,
                    cue: f.cue as u8,
                    position: f.position,
                },
            },
        ),
        EventPayload::Skins { seat, skins } => (
            8,
            AvEventPayload {
                skins: AvSkinsEvent {
                    seat: *seat,
                    skins: [
                        AvStr48::from_slice(&skins[0]),
                        AvStr48::from_slice(&skins[1]),
                        AvStr48::from_slice(&skins[2]),
                    ],
                },
            },
        ),
    };
    AvRoomEvent {
        id: e.id,
        tick: e.tick,
        expiry: e.expiry,
        generation: e.generation,
        kind,
        payload,
    }
}

fn event_batch_to_c(b: &EventBatch) -> AvEventBatch {
    let mut out = AvEventBatch {
        through: b.through,
        count: b.events.len().min(MAX_EVENTS_PER_SNAPSHOT) as u8,
        events: [AvRoomEvent::default(); MAX_EVENTS_PER_SNAPSHOT],
    };
    for (i, e) in b.events.iter().take(MAX_EVENTS_PER_SNAPSHOT).enumerate() {
        out.events[i] = room_event_to_c(e);
    }
    out
}

fn player_from_c(p: &AvPlayerState) -> PlayerState {
    PlayerState {
        id: p.id,
        pos: p.pos,
        vel: p.vel,
        yaw: p.yaw,
        pitch: p.pitch,
        crouch_amount: p.crouch_amount,
        grounded: p.grounded,
        stationary_ticks: p.stationary_ticks,
        jump_start_y: p.jump_start_y,
        jump_high_y: p.jump_high_y,
        land_slow_elapsed: p.land_slow_elapsed,
        land_slow_intensity: p.land_slow_intensity,
        in_kill_volume: p.in_kill_volume,
        weapon: WeaponSnapshot {
            stance: p.weapon.stance,
            slot: p.weapon.slot,
            zoom: p.weapon.zoom,
            burst: p.weapon.burst,
            magazine: p.weapon.magazine,
            ads: p.weapon.ads,
            reload: p.weapon.reload,
            equip: p.weapon.equip,
            zoom_lock: p.weapon.zoom_lock,
            health: p.weapon.health,
            armor: p.weapon.armor,
            magazines: p.weapon.magazines,
            fire_age: p.weapon.fire_age,
        },
    }
}

fn player_to_c(p: &PlayerState) -> AvPlayerState {
    AvPlayerState {
        id: p.id,
        pos: p.pos,
        vel: p.vel,
        yaw: p.yaw,
        pitch: p.pitch,
        crouch_amount: p.crouch_amount,
        grounded: p.grounded,
        stationary_ticks: p.stationary_ticks,
        jump_start_y: p.jump_start_y,
        jump_high_y: p.jump_high_y,
        land_slow_elapsed: p.land_slow_elapsed,
        land_slow_intensity: p.land_slow_intensity,
        in_kill_volume: p.in_kill_volume,
        weapon: AvWeaponSnapshot {
            stance: p.weapon.stance,
            slot: p.weapon.slot,
            zoom: p.weapon.zoom,
            burst: p.weapon.burst,
            magazine: p.weapon.magazine,
            ads: p.weapon.ads,
            reload: p.weapon.reload,
            equip: p.weapon.equip,
            zoom_lock: p.weapon.zoom_lock,
            health: p.weapon.health,
            armor: p.weapon.armor,
            magazines: p.weapon.magazines,
            fire_age: p.weapon.fire_age,
        },
    }
}

fn snapshot_from_c(s: &AvSnapshot) -> Option<Snapshot> {
    let duel = if s.has_duel {
        let d = &s.duel;
        Some(DuelState {
            phase: DuelPhase::from_u8(d.phase)?,
            round: d.round,
            deadline: d.deadline,
            slot: d.slot,
            attacker: d.attacker,
            peek: d.peek,
            enemy_pulse: d.enemy_pulse,
            score: d.score,
            result: DuelResult {
                round: d.result.round,
                setup: d.result.setup,
                winner: d.result.winner,
                damage: d.result.damage,
                reaction: d.result.reaction,
                duration: d.result.duration,
                reason: DuelEnd::from_u8(d.result.reason)?,
                scene: d.result.scene.as_slice().to_vec(),
                shots: [
                    DuelShotStats {
                        fired: d.result.shots[0].fired,
                        hit: d.result.shots[0].hit,
                        counter_strafe: d.result.shots[0].counter_strafe,
                        zone_hits: d.result.shots[0].zone_hits,
                    },
                    DuelShotStats {
                        fired: d.result.shots[1].fired,
                        hit: d.result.shots[1].hit,
                        counter_strafe: d.result.shots[1].counter_strafe,
                        zone_hits: d.result.shots[1].zone_hits,
                    },
                ],
                map: d.result.map.as_slice().to_vec(),
                map_generation: d.result.map_generation,
            },
            paused: d.paused,
            votes: d.votes,
            flags: d.flags,
            map_generation: d.map_generation,
            load_id: d.load_id,
            scene_limit: d.scene_limit,
            death_tick: d.death_tick,
            next_freeze: d.next_freeze,
            map: d.map.as_slice().to_vec(),
            loading_map: d.loading_map.as_slice().to_vec(),
            weapon: d.weapon.as_slice().to_vec(),
            flag_failures: d.flag_failures,
            any_loadout: d.any_loadout,
            other_weapon: d.other_weapon.as_slice().to_vec(),
        })
    } else {
        None
    };
    Some(Snapshot {
        tick: s.tick,
        players: [player_from_c(&s.players[0]), player_from_c(&s.players[1])],
        duel,
        generation: s.generation,
    })
}

fn snapshot_to_c(s: &Snapshot) -> AvSnapshot {
    let (has_duel, duel) = match &s.duel {
        Some(d) => (
            true,
            AvDuelState {
                phase: d.phase as u8,
                round: d.round,
                deadline: d.deadline,
                slot: d.slot,
                attacker: d.attacker,
                peek: d.peek,
                enemy_pulse: d.enemy_pulse,
                score: d.score,
                result: AvDuelResult {
                    round: d.result.round,
                    setup: d.result.setup,
                    winner: d.result.winner,
                    damage: d.result.damage,
                    reaction: d.result.reaction,
                    duration: d.result.duration,
                    reason: d.result.reason as u8,
                    scene: AvStr64::from_slice(&d.result.scene),
                    shots: [
                        AvDuelShotStats {
                            fired: d.result.shots[0].fired,
                            hit: d.result.shots[0].hit,
                            counter_strafe: d.result.shots[0].counter_strafe,
                            zone_hits: d.result.shots[0].zone_hits,
                        },
                        AvDuelShotStats {
                            fired: d.result.shots[1].fired,
                            hit: d.result.shots[1].hit,
                            counter_strafe: d.result.shots[1].counter_strafe,
                            zone_hits: d.result.shots[1].zone_hits,
                        },
                    ],
                    map: AvStr32::from_slice(&d.result.map),
                    map_generation: d.result.map_generation,
                },
                paused: d.paused,
                votes: d.votes,
                flags: d.flags,
                map_generation: d.map_generation,
                load_id: d.load_id,
                scene_limit: d.scene_limit,
                death_tick: d.death_tick,
                next_freeze: d.next_freeze,
                map: AvStr32::from_slice(&d.map),
                loading_map: AvStr32::from_slice(&d.loading_map),
                weapon: AvStr24::from_slice(&d.weapon),
                flag_failures: d.flag_failures,
                any_loadout: d.any_loadout,
                other_weapon: AvStr24::from_slice(&d.other_weapon),
            },
        ),
        None => (false, AvDuelState::default()),
    };
    AvSnapshot {
        tick: s.tick,
        players: [player_to_c(&s.players[0]), player_to_c(&s.players[1])],
        has_duel,
        duel,
        generation: s.generation,
    }
}

// Exported FFI functions

#[no_mangle]
pub extern "C" fn av_net_bytes_free(bytes: AvBytes) {
    if !bytes.data.is_null() && bytes.cap > 0 {
        unsafe {
            drop(Vec::from_raw_parts(bytes.data, bytes.len, bytes.cap));
        }
    }
}

#[no_mangle]
pub extern "C" fn av_net_mac(key: AvSlice, data: AvSlice) -> AvTag {
    let k = unsafe { key.as_slice() };
    let d = unsafe { data.as_slice() };
    AvTag { bytes: mac(k, d) }
}

#[no_mangle]
pub extern "C" fn av_net_same_tag(a: AvTag, b: AvTag) -> bool {
    same_tag(&a.bytes, &b.bytes)
}

#[no_mangle]
pub extern "C" fn av_net_message(kind: u8) -> AvBytes {
    match Kind::from_u8(kind) {
        Some(k) => AvBytes::from_vec(message(k)),
        None => AvBytes::empty(),
    }
}

#[no_mangle]
pub unsafe extern "C" fn av_net_read_kind(
    packet: AvSlice,
    out_kind: *mut u8,
    out_consumed: *mut usize,
) -> bool {
    let data = unsafe { packet.as_slice() };
    match read_kind(data) {
        Some((kind, rest)) => {
            if !out_kind.is_null() {
                unsafe { *out_kind = kind as u8 };
            }
            if !out_consumed.is_null() {
                unsafe { *out_consumed = data.len() - rest.len() };
            }
            true
        }
        None => false,
    }
}

#[no_mangle]
pub extern "C" fn av_net_hello(kind: u8, nonce: AvTag) -> AvBytes {
    match Kind::from_u8(kind) {
        Some(k) => AvBytes::from_vec(hello(k, &nonce.bytes)),
        None => AvBytes::empty(),
    }
}

#[no_mangle]
pub unsafe extern "C" fn av_net_read_challenge(body: AvSlice, out_challenge: *mut AvChallenge) -> bool {
    let data = unsafe { body.as_slice() };
    match read_challenge(data) {
        Some(c) => {
            if !out_challenge.is_null() {
                unsafe {
                    *out_challenge = AvChallenge {
                        nonce: AvTag { bytes: c.nonce },
                        cookie: AvTag { bytes: c.cookie },
                    };
                }
            }
            true
        }
        None => false,
    }
}

#[no_mangle]
pub extern "C" fn av_net_cookies_issue(
    key: AvSlice,
    ipv4: u32,
    port: u16,
    nonce: AvTag,
    now: u64,
    kind: u8,
) -> AvTag {
    let k = unsafe { key.as_slice() };
    let Some(parsed) = Kind::from_u8(kind) else {
        return AvTag::default();
    };
    AvTag {
        bytes: issue_cookie(k, ipv4, port, &nonce.bytes, now, parsed),
    }
}

#[no_mangle]
pub extern "C" fn av_net_cookies_verify(
    key: AvSlice,
    ipv4: u32,
    port: u16,
    nonce: AvTag,
    cookie: AvTag,
    now: u64,
    kind: u8,
) -> bool {
    let k = unsafe { key.as_slice() };
    let Some(parsed) = Kind::from_u8(kind) else {
        return false;
    };
    verify_cookie(k, ipv4, port, &nonce.bytes, &cookie.bytes, now, parsed)
}

#[no_mangle]
pub unsafe extern "C" fn av_net_seal(
    kind: u8,
    header: AvHeader,
    body: AvSlice,
    key: AvTag,
    out_packet: *mut AvBytes,
) -> bool {
    let Some(parsed) = Kind::from_u8(kind) else {
        return false;
    };
    let data = unsafe { body.as_slice() };
    let Some(packet) = seal(
        parsed,
        Header {
            session: header.session,
            sequence: header.sequence,
            ack: header.ack,
        },
        data,
        &key.bytes,
    ) else {
        return false;
    };
    if !out_packet.is_null() {
        unsafe { *out_packet = AvBytes::from_vec(packet) };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_open(
    kind: u8,
    packet: AvSlice,
    key: AvTag,
    out_header: *mut AvHeader,
    out_body_offset: *mut usize,
    out_body_len: *mut usize,
) -> bool {
    let Some(parsed) = Kind::from_u8(kind) else {
        return false;
    };
    let data = unsafe { packet.as_slice() };
    let Some((hdr, rest)) = open(parsed, data, &key.bytes) else {
        return false;
    };
    if !out_header.is_null() {
        unsafe {
            *out_header = AvHeader {
                session: hdr.session,
                sequence: hdr.sequence,
                ack: hdr.ack,
            };
        }
    }
    if !out_body_offset.is_null() {
        let offset = (rest.as_ptr() as usize) - (data.as_ptr() as usize);
        unsafe { *out_body_offset = offset };
    }
    if !out_body_len.is_null() {
        unsafe { *out_body_len = rest.len() };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_receive_window_accept(
    window: *mut AvReceiveWindow,
    sequence: u64,
) -> bool {
    if window.is_null() {
        return false;
    }
    let w = unsafe { &mut *window };
    let mut rw = ReceiveWindow {
        newest: w.newest,
        seen: w.seen,
    };
    let accepted = rw.accept(sequence);
    w.newest = rw.newest;
    w.seen = rw.seen;
    accepted
}

#[no_mangle]
pub extern "C" fn av_net_write_slot_skins(s0: AvSlice, s1: AvSlice, s2: AvSlice) -> AvBytes {
    let mut buf = BytesMut::with_capacity(160);
    let refs = unsafe { [s0.as_slice(), s1.as_slice(), s2.as_slice()] };
    write_slot_skins(&mut buf, &refs);
    AvBytes::from_vec(buf.to_vec())
}

#[no_mangle]
pub unsafe extern "C" fn av_net_read_slot_skins(
    data: AvSlice,
    out_skins: *mut [AvStr48; 3],
    out_consumed: *mut usize,
) -> bool {
    let raw = unsafe { data.as_slice() };
    let mut rest = raw;
    let Some(skins) = read_slot_skins(&mut rest) else {
        return false;
    };
    if !out_skins.is_null() {
        unsafe {
            *out_skins = [
                AvStr48::from_slice(&skins[0]),
                AvStr48::from_slice(&skins[1]),
                AvStr48::from_slice(&skins[2]),
            ];
        }
    }
    if !out_consumed.is_null() {
        unsafe { *out_consumed = raw.len() - rest.len() };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_write_events(
    through: u64,
    events: *const AvRoomEvent,
    event_count: usize,
    event_bytes: usize,
    out_written: *mut usize,
) -> AvBytes {
    let mut rust_events = Vec::with_capacity(event_count.min(MAX_EVENTS_PER_SNAPSHOT));
    if !events.is_null() && event_count > 0 {
        let slice_events = unsafe { slice::from_raw_parts(events, event_count) };
        for e in slice_events {
            if let Some(re) = unsafe { room_event_from_c(e) } {
                rust_events.push(re);
            } else {
                break;
            }
        }
    }
    let mut buf = BytesMut::with_capacity(256);
    let written = write_events(&mut buf, through, &rust_events, event_bytes);
    if !out_written.is_null() {
        unsafe { *out_written = written };
    }
    AvBytes::from_vec(buf.to_vec())
}

#[no_mangle]
pub unsafe extern "C" fn av_net_read_events(
    data: AvSlice,
    tick: u64,
    generation: u32,
    out_batch: *mut AvEventBatch,
    out_consumed: *mut usize,
) -> bool {
    let raw = unsafe { data.as_slice() };
    let mut rest = raw;
    let Some(batch) = read_events(&mut rest, tick, generation) else {
        return false;
    };
    if !out_batch.is_null() {
        unsafe { *out_batch = event_batch_to_c(&batch) };
    }
    if !out_consumed.is_null() {
        unsafe { *out_consumed = raw.len() - rest.len() };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_encode_moves(batch: *const AvMoveBatch, out_bytes: *mut AvBytes) -> bool {
    if batch.is_null() {
        return false;
    }
    let b = unsafe { &*batch };
    let mut moves = [PlayerInput::default(); MOVE_REDUNDANCY];
    let mut views = [[None; MAX_SHOTS_PER_MOVE]; MOVE_REDUNDANCY];
    for i in 0..MOVE_REDUNDANCY {
        let m = &b.moves[i];
        moves[i] = PlayerInput {
            tick: m.tick,
            buttons: m.buttons,
            move_axes: m.move_axes,
            yaw: m.yaw,
            pitch: m.pitch,
            shot_fractions: m.shot_fractions,
            shot_count: m.shot_count,
        };
        for j in 0..MAX_SHOTS_PER_MOVE {
            let v = &b.views[i][j];
            if v.present {
                views[i][j] = Some(ShotView {
                    tick: v.tick,
                    fraction: v.fraction,
                    snapshot_sequence: v.snapshot_sequence,
                    previous_sequence: v.previous_sequence,
                });
            }
        }
    }
    let skins = if b.has_skins {
        Some([
            b.skins[0].as_slice().to_vec(),
            b.skins[1].as_slice().to_vec(),
            b.skins[2].as_slice().to_vec(),
        ])
    } else {
        None
    };
    let rust_batch = MoveBatch {
        moves,
        count: b.count,
        views,
        event_ack: b.event_ack,
        control: b.control,
        skins,
        map: b.map.as_slice().to_vec(),
        weapon: b.weapon.as_slice().to_vec(),
    };
    let Some(encoded) = encode_moves(&rust_batch) else {
        return false;
    };
    if !out_bytes.is_null() {
        unsafe { *out_bytes = AvBytes::from_vec(encoded) };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_decode_moves(
    body: AvSlice,
    out_batch: *mut AvMoveBatch,
    out_consumed: *mut usize,
) -> bool {
    let raw = unsafe { body.as_slice() };
    let Some(decoded) = decode_moves(raw) else {
        return false;
    };
    if !out_batch.is_null() {
        let mut out = AvMoveBatch {
            count: decoded.count,
            event_ack: decoded.event_ack,
            control: decoded.control,
            has_skins: decoded.skins.is_some(),
            map: AvStr32::from_slice(&decoded.map),
            weapon: AvStr24::from_slice(&decoded.weapon),
            ..AvMoveBatch::default()
        };
        if let Some(skins) = &decoded.skins {
            out.skins = [
                AvStr48::from_slice(&skins[0]),
                AvStr48::from_slice(&skins[1]),
                AvStr48::from_slice(&skins[2]),
            ];
        }
        for i in 0..MOVE_REDUNDANCY {
            let m = &decoded.moves[i];
            out.moves[i] = AvPlayerInput {
                tick: m.tick,
                buttons: m.buttons,
                move_axes: m.move_axes,
                yaw: m.yaw,
                pitch: m.pitch,
                shot_fractions: m.shot_fractions,
                shot_count: m.shot_count,
            };
            for j in 0..MAX_SHOTS_PER_MOVE {
                if let Some(v) = decoded.views[i][j] {
                    out.views[i][j] = AvShotView {
                        tick: v.tick,
                        fraction: v.fraction,
                        snapshot_sequence: v.snapshot_sequence,
                        previous_sequence: v.previous_sequence,
                        present: true,
                    };
                }
            }
        }
        unsafe { *out_batch = out };
    }
    if !out_consumed.is_null() {
        unsafe { *out_consumed = raw.len() };
    }
    true
}

#[no_mangle]
pub unsafe extern "C" fn av_net_encode_snapshot(
    snapshot: *const AvSnapshot,
    baseline: u64,
    lookup: AvSnapshotLookupFn,
    lookup_ctx: *const c_void,
    event_through: u64,
    events: *const AvRoomEvent,
    event_count: usize,
    out_written: *mut usize,
) -> AvBytes {
    if snapshot.is_null() {
        return AvBytes::empty();
    }
    let Some(rust_snap) = (unsafe { snapshot_from_c(&*snapshot) }) else {
        return AvBytes::empty();
    };
    let prior = if baseline != 0 {
        if let Some(cb) = lookup {
            let mut c_prior = AvSnapshot::default();
            if unsafe { cb(lookup_ctx, baseline, &mut c_prior) } {
                snapshot_from_c(&c_prior)
            } else {
                None
            }
        } else {
            None
        }
    } else {
        None
    };

    let mut rust_events = Vec::with_capacity(event_count.min(MAX_EVENTS_PER_SNAPSHOT));
    if !events.is_null() && event_count > 0 {
        let slice_events = unsafe { slice::from_raw_parts(events, event_count) };
        for e in slice_events {
            if let Some(re) = unsafe { room_event_from_c(e) } {
                rust_events.push(re);
            } else {
                break;
            }
        }
    }

    let (encoded, written) = encode_snapshot(
        &rust_snap,
        baseline,
        prior.as_ref(),
        event_through,
        &rust_events,
    );
    if !out_written.is_null() {
        unsafe { *out_written = written };
    }
    AvBytes::from_vec(encoded)
}

#[no_mangle]
pub unsafe extern "C" fn av_net_decode_snapshot(
    body: AvSlice,
    lookup: AvSnapshotLookupFn,
    lookup_ctx: *const c_void,
    out_snapshot: *mut AvSnapshot,
    out_events: *mut AvEventBatch,
    out_consumed: *mut usize,
) -> bool {
    let raw = unsafe { body.as_slice() };
    let Some((snap, batch)) = decode_snapshot(raw, |seq| {
        let cb = lookup?;
        let mut c_prior = AvSnapshot::default();
        if unsafe { cb(lookup_ctx, seq, &mut c_prior) } {
            snapshot_from_c(&c_prior)
        } else {
            None
        }
    }) else {
        return false;
    };
    if !out_snapshot.is_null() {
        unsafe { *out_snapshot = snapshot_to_c(&snap) };
    }
    if !out_events.is_null() {
        unsafe { *out_events = event_batch_to_c(&batch) };
    }
    if !out_consumed.is_null() {
        unsafe { *out_consumed = raw.len() };
    }
    true
}
