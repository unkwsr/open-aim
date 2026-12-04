use crate::transport::{Tick, TICK_RATE};
use bytes::{Buf, BufMut, BytesMut};

pub const MAX_EVENTS_PER_SNAPSHOT: usize = 6;
pub const EFFECT_LIFETIME: Tick = TICK_RATE / 4;
pub const MAX_EVENT_IDENTITY: usize = 32;
pub const MAX_SKIN_IDENTITY: usize = 48;
pub const MAX_DUEL_SCENE_ID: usize = 64;
pub const MAX_DUEL_MAP_ID: usize = 32;
pub const MAX_DUEL_WEAPON_ID: usize = 24;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum DuelPhase {
    Waiting = 0,
    Loading = 1,
    Freeze = 2,
    Fight = 3,
    Death = 4,
    Result = 5,
    Paused = 6,
    Complete = 7,
}

impl DuelPhase {
    pub fn from_u8(v: u8) -> Option<Self> {
        match v {
            0 => Some(Self::Waiting),
            1 => Some(Self::Loading),
            2 => Some(Self::Freeze),
            3 => Some(Self::Fight),
            4 => Some(Self::Death),
            5 => Some(Self::Result),
            6 => Some(Self::Paused),
            7 => Some(Self::Complete),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum DuelEnd {
    Timeout = 0,
    Elimination = 1,
    Skipped = 2,
    Abandoned = 3,
}

impl DuelEnd {
    pub fn from_u8(v: u8) -> Option<Self> {
        match v {
            0 => Some(Self::Timeout),
            1 => Some(Self::Elimination),
            2 => Some(Self::Skipped),
            3 => Some(Self::Abandoned),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum FoleyCue {
    Jump = 0,
    Land = 1,
    Reload = 2,
    Equip = 3,
    Footstep = 4,
}

impl FoleyCue {
    pub fn from_u8(v: u8) -> Option<Self> {
        match v {
            0 => Some(Self::Jump),
            1 => Some(Self::Land),
            2 => Some(Self::Reload),
            3 => Some(Self::Equip),
            4 => Some(Self::Footstep),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
enum WireEvent {
    Shot = 0,
    Hit = 1,
    Kill = 2,
    Phase = 3,
    Pause = 4,
    Vote = 5,
    Flag = 6,
    Foley = 7,
    Skins = 8,
}

impl WireEvent {
    fn from_u8(v: u8) -> Option<Self> {
        match v {
            0 => Some(Self::Shot),
            1 => Some(Self::Hit),
            2 => Some(Self::Kill),
            3 => Some(Self::Phase),
            4 => Some(Self::Pause),
            5 => Some(Self::Vote),
            6 => Some(Self::Flag),
            7 => Some(Self::Foley),
            8 => Some(Self::Skins),
            _ => None,
        }
    }
}

pub type EventPoint = [f32; 3];
pub type SlotSkins = [Vec<u8>; 3];

#[derive(Debug, Clone, PartialEq)]
pub struct ShotEvent {
    pub shot: u32,
    pub shooter: u8,
    pub slot: u8,
    pub origin: EventPoint,
    pub direction: EventPoint,
    pub impact: EventPoint,
    pub normal: EventPoint,
    pub surface: u8,
    pub contact: bool,
    pub contact_only: bool,
}

#[derive(Debug, Clone, PartialEq)]
pub struct HitEvent {
    pub shot: u32,
    pub shooter: u8,
    pub victim: u8,
    pub zone: u8,
    pub damage: u16,
    pub absorbed: u16,
    pub point: EventPoint,
    pub origin: EventPoint,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct KillEvent {
    pub killer: u8,
    pub victim: u8,
    pub health: u16,
    pub armor: u16,
    pub headshot: bool,
    pub weapon: Vec<u8>,
    pub skin: Vec<u8>,
}

#[derive(Debug, Clone, PartialEq)]
pub struct FoleyEvent {
    pub seat: u8,
    pub cue: FoleyCue,
    pub position: EventPoint,
}

#[derive(Debug, Clone, PartialEq)]
pub enum EventPayload {
    Shot(ShotEvent),
    Hit(HitEvent),
    Kill(KillEvent),
    Phase(DuelPhase),
    Pause(bool),
    Vote(u8),
    Flag { seats: u8, scene: Vec<u8> },
    Foley(FoleyEvent),
    Skins { seat: u8, skins: SlotSkins },
}

#[derive(Debug, Clone, PartialEq)]
pub struct RoomEvent {
    pub id: u64,
    pub tick: Tick,
    pub expiry: Tick,
    pub generation: u32,
    pub payload: EventPayload,
}

#[derive(Debug, Clone, PartialEq, Default)]
pub struct EventBatch {
    pub through: u64,
    pub events: Vec<RoomEvent>,
}

pub fn write_identity(buf: &mut BytesMut, id: &[u8], limit: usize) {
    let n = id.len().min(limit);
    buf.put_u8(n as u8);
    buf.put_slice(&id[..n]);
}

pub fn read_identity(rest: &mut &[u8], limit: usize) -> Option<Vec<u8>> {
    if rest.is_empty() {
        return None;
    }
    let len = rest.get_u8() as usize;
    if len > limit || len > rest.len() {
        return None;
    }
    let out = rest[..len].to_vec();
    rest.advance(len);
    Some(out)
}

pub fn write_slot_skins(buf: &mut BytesMut, skins: &[&[u8]; 3]) {
    for skin in skins {
        write_identity(buf, skin, MAX_SKIN_IDENTITY);
    }
}

pub fn read_slot_skins(rest: &mut &[u8]) -> Option<SlotSkins> {
    let s0 = read_identity(rest, MAX_SKIN_IDENTITY)?;
    let s1 = read_identity(rest, MAX_SKIN_IDENTITY)?;
    let s2 = read_identity(rest, MAX_SKIN_IDENTITY)?;
    Some([s0, s1, s2])
}

fn write_point(buf: &mut BytesMut, p: &EventPoint) {
    for &v in p {
        buf.put_u32_le(v.to_bits());
    }
}

fn read_point(rest: &mut &[u8]) -> Option<EventPoint> {
    if rest.len() < 12 {
        return None;
    }
    let mut out = [0.0f32; 3];
    for slot in &mut out {
        let v = f32::from_bits(rest.get_u32_le());
        if !v.is_finite() {
            return None;
        }
        *slot = v;
    }
    Some(out)
}

fn read_bool(rest: &mut &[u8]) -> Option<bool> {
    if rest.is_empty() {
        return None;
    }
    let b = rest.get_u8();
    if b > 1 {
        return None;
    }
    Some(b != 0)
}

fn write_payload(buf: &mut BytesMut, payload: &EventPayload) {
    match payload {
        EventPayload::Shot(s) => {
            buf.put_u8(WireEvent::Shot as u8);
            buf.put_u32_le(s.shot);
            buf.put_u8(s.shooter);
            buf.put_u8(s.slot);
            write_point(buf, &s.origin);
            write_point(buf, &s.direction);
            write_point(buf, &s.impact);
            write_point(buf, &s.normal);
            buf.put_u8(s.surface);
            let contact_byte = if s.contact_only {
                3
            } else if s.contact {
                1
            } else {
                0
            };
            buf.put_u8(contact_byte);
        }
        EventPayload::Hit(h) => {
            buf.put_u8(WireEvent::Hit as u8);
            buf.put_u32_le(h.shot);
            buf.put_u8(h.shooter);
            buf.put_u8(h.victim);
            buf.put_u8(h.zone);
            buf.put_u16_le(h.damage);
            buf.put_u16_le(h.absorbed);
            write_point(buf, &h.point);
            write_point(buf, &h.origin);
        }
        EventPayload::Kill(k) => {
            buf.put_u8(WireEvent::Kill as u8);
            buf.put_u8(k.killer);
            buf.put_u8(k.victim);
            buf.put_u16_le(k.health);
            buf.put_u16_le(k.armor);
            buf.put_u8(u8::from(k.headshot));
            write_identity(buf, &k.weapon, MAX_EVENT_IDENTITY);
            write_identity(buf, &k.skin, MAX_EVENT_IDENTITY);
        }
        EventPayload::Phase(phase) => {
            buf.put_u8(WireEvent::Phase as u8);
            buf.put_u8(*phase as u8);
        }
        EventPayload::Pause(paused) => {
            buf.put_u8(WireEvent::Pause as u8);
            buf.put_u8(u8::from(*paused));
        }
        EventPayload::Vote(seats) => {
            buf.put_u8(WireEvent::Vote as u8);
            buf.put_u8(*seats);
        }
        EventPayload::Flag { seats, scene } => {
            buf.put_u8(WireEvent::Flag as u8);
            buf.put_u8(*seats);
            write_identity(buf, scene, MAX_DUEL_SCENE_ID);
        }
        EventPayload::Foley(f) => {
            buf.put_u8(WireEvent::Foley as u8);
            buf.put_u8(f.seat);
            buf.put_u8(f.cue as u8);
            write_point(buf, &f.position);
        }
        EventPayload::Skins { seat, skins } => {
            buf.put_u8(WireEvent::Skins as u8);
            buf.put_u8(*seat);
            let refs = [skins[0].as_slice(), skins[1].as_slice(), skins[2].as_slice()];
            write_slot_skins(buf, &refs);
        }
    }
}

fn read_payload(rest: &mut &[u8], tick: Tick, expiry: Tick) -> Option<EventPayload> {
    if rest.is_empty() {
        return None;
    }
    let kind = WireEvent::from_u8(rest.get_u8())?;
    let short_lived = kind == WireEvent::Shot || kind == WireEvent::Foley;
    let valid_expiry = if short_lived {
        expiry > tick && expiry - tick <= EFFECT_LIFETIME
    } else {
        expiry == 0
    };
    if !valid_expiry {
        return None;
    }
    match kind {
        WireEvent::Shot => {
            if rest.len() < 8 {
                return None;
            }
            let shot = rest.get_u32_le();
            let shooter = rest.get_u8();
            let slot = rest.get_u8();
            if shot == 0 || shooter >= 2 || !(1..=3).contains(&slot) {
                return None;
            }
            let origin = read_point(rest)?;
            let direction = read_point(rest)?;
            let impact = read_point(rest)?;
            let normal = read_point(rest)?;
            if rest.len() < 2 {
                return None;
            }
            let surface = rest.get_u8();
            let contact_byte = rest.get_u8();
            if surface > 7 || !matches!(contact_byte, 0 | 1 | 3) {
                return None;
            }
            Some(EventPayload::Shot(ShotEvent {
                shot,
                shooter,
                slot,
                origin,
                direction,
                impact,
                normal,
                surface,
                contact: (contact_byte & 1) != 0,
                contact_only: (contact_byte & 2) != 0,
            }))
        }
        WireEvent::Hit => {
            if rest.len() < 11 {
                return None;
            }
            let shot = rest.get_u32_le();
            let shooter = rest.get_u8();
            let victim = rest.get_u8();
            let zone = rest.get_u8();
            let damage = rest.get_u16_le();
            let absorbed = rest.get_u16_le();
            if shot == 0 || shooter >= 2 || victim != 1 - shooter || zone > 2 || absorbed > damage {
                return None;
            }
            let point = read_point(rest)?;
            let origin = read_point(rest)?;
            Some(EventPayload::Hit(HitEvent {
                shot,
                shooter,
                victim,
                zone,
                damage,
                absorbed,
                point,
                origin,
            }))
        }
        WireEvent::Kill => {
            if rest.len() < 6 {
                return None;
            }
            let killer = rest.get_u8();
            let victim = rest.get_u8();
            let health = rest.get_u16_le();
            let armor = rest.get_u16_le();
            let headshot = read_bool(rest)?;
            if killer >= 2 || victim != 1 - killer {
                return None;
            }
            let weapon = read_identity(rest, MAX_EVENT_IDENTITY)?;
            let skin = read_identity(rest, MAX_EVENT_IDENTITY)?;
            Some(EventPayload::Kill(KillEvent {
                killer,
                victim,
                health,
                armor,
                headshot,
                weapon,
                skin,
            }))
        }
        WireEvent::Phase => {
            if rest.is_empty() {
                return None;
            }
            let phase = DuelPhase::from_u8(rest.get_u8())?;
            Some(EventPayload::Phase(phase))
        }
        WireEvent::Pause => Some(EventPayload::Pause(read_bool(rest)?)),
        WireEvent::Vote => {
            if rest.is_empty() {
                return None;
            }
            let seats = rest.get_u8();
            if seats > 3 {
                return None;
            }
            Some(EventPayload::Vote(seats))
        }
        WireEvent::Flag => {
            if rest.is_empty() {
                return None;
            }
            let seats = rest.get_u8();
            if seats > 3 {
                return None;
            }
            let scene = read_identity(rest, MAX_DUEL_SCENE_ID)?;
            Some(EventPayload::Flag { seats, scene })
        }
        WireEvent::Foley => {
            if rest.len() < 2 {
                return None;
            }
            let seat = rest.get_u8();
            let cue = FoleyCue::from_u8(rest.get_u8())?;
            if seat >= 2 {
                return None;
            }
            let position = read_point(rest)?;
            Some(EventPayload::Foley(FoleyEvent {
                seat,
                cue,
                position,
            }))
        }
        WireEvent::Skins => {
            if rest.is_empty() {
                return None;
            }
            let seat = rest.get_u8();
            if seat >= 2 {
                return None;
            }
            let skins = read_slot_skins(rest)?;
            Some(EventPayload::Skins { seat, skins })
        }
    }
}

pub fn write_events(
    buf: &mut BytesMut,
    through: u64,
    events: &[RoomEvent],
    mut event_bytes: usize,
) -> usize {
    buf.put_u64_le(through);
    let count_index = buf.len();
    buf.put_u8(0);
    let mut count = 0usize;
    for event in events {
        if count == MAX_EVENTS_PER_SNAPSHOT || event_bytes == 0 {
            break;
        }
        if event.id <= through || event.id - through != (count as u64) + 1 {
            break;
        }
        let start = buf.len();
        buf.put_u64_le(event.tick);
        buf.put_u32_le(event.generation);
        let lifetime = if event.expiry != 0 {
            event.expiry.saturating_sub(event.tick).min(u8::MAX as u64) as u8
        } else {
            0
        };
        buf.put_u8(lifetime);
        write_payload(buf, &event.payload);
        let size = buf.len() - start;
        if size > event_bytes {
            buf.truncate(start);
            break;
        }
        event_bytes -= size;
        count += 1;
    }
    buf[count_index] = count as u8;
    count
}

pub fn read_events(rest: &mut &[u8], tick: Tick, generation: u32) -> Option<EventBatch> {
    if rest.len() < 9 {
        return None;
    }
    let through = rest.get_u64_le();
    let count = rest.get_u8();
    if (count as usize) > MAX_EVENTS_PER_SNAPSHOT || (count as u64) > u64::MAX - through {
        return None;
    }
    let mut events = Vec::with_capacity(count as usize);
    for i in 0..count {
        if rest.len() < 13 {
            return None;
        }
        let id = through + (i as u64) + 1;
        let event_tick = rest.get_u64_le();
        let event_gen = rest.get_u32_le();
        let lifetime = rest.get_u8() as u64;
        if event_tick > tick || event_gen > generation || lifetime > u64::MAX - event_tick {
            return None;
        }
        let expiry = if lifetime != 0 {
            event_tick + lifetime
        } else {
            0
        };
        let payload = read_payload(rest, event_tick, expiry)?;
        events.push(RoomEvent {
            id,
            tick: event_tick,
            expiry,
            generation: event_gen,
            payload,
        });
    }
    Some(EventBatch { through, events })
}
