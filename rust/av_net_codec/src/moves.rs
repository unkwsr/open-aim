use crate::events::{read_slot_skins, write_slot_skins, SlotSkins, MAX_DUEL_MAP_ID, MAX_DUEL_WEAPON_ID};
use crate::transport::Tick;
use bytes::{Buf, BufMut, BytesMut};

pub const MOVE_REDUNDANCY: usize = 4;
pub const MAX_SHOTS_PER_MOVE: usize = 4;
pub const NO_VIEW: Tick = u64::MAX;
pub const MAX_DUEL_CONTROL: u8 = 13;
pub const DUEL_CONTROL_CHANGE_MAP: u8 = 11;
pub const DUEL_CONTROL_BUY_WEAPON: u8 = 13;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct ShotView {
    pub tick: Tick,
    pub fraction: u16,
    pub snapshot_sequence: u64,
    pub previous_sequence: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct PlayerInput {
    pub tick: Tick,
    pub buttons: u32,
    pub move_axes: [i8; 2],
    pub yaw: u16,
    pub pitch: i16,
    pub shot_fractions: [u16; MAX_SHOTS_PER_MOVE],
    pub shot_count: u8,
}

#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct MoveBatch {
    pub moves: [PlayerInput; MOVE_REDUNDANCY],
    pub count: u8,
    pub views: [[Option<ShotView>; MAX_SHOTS_PER_MOVE]; MOVE_REDUNDANCY],
    pub event_ack: u64,
    pub control: u8,
    pub skins: Option<SlotSkins>,
    pub map: Vec<u8>,
    pub weapon: Vec<u8>,
}

pub fn encode_moves(batch: &MoveBatch) -> Option<Vec<u8>> {
    if batch.count == 0 || (batch.count as usize) > MOVE_REDUNDANCY {
        return None;
    }
    let mut buf = BytesMut::with_capacity(256);
    buf.put_u64_le(batch.event_ack);
    buf.put_u8(batch.control);
    buf.put_u8(batch.count);
    buf.put_u64_le(batch.moves[0].tick);
    buf.put_u8(u8::from(batch.skins.is_some()));
    if let Some(skins) = &batch.skins {
        let refs = [skins[0].as_slice(), skins[1].as_slice(), skins[2].as_slice()];
        write_slot_skins(&mut buf, &refs);
    }
    for i in 0..(batch.count as usize) {
        let m = &batch.moves[i];
        if (m.shot_count as usize) > MAX_SHOTS_PER_MOVE {
            return None;
        }
        buf.put_u32_le(m.buttons);
        buf.put_i8(m.move_axes[0]);
        buf.put_i8(m.move_axes[1]);
        buf.put_u16_le(m.yaw);
        buf.put_i16_le(m.pitch);
        buf.put_u8(m.shot_count);
        for shot in 0..(m.shot_count as usize) {
            buf.put_u16_le(m.shot_fractions[shot]);
            match batch.views[i][shot] {
                Some(v) => {
                    buf.put_u64_le(v.tick);
                    buf.put_u16_le(v.fraction);
                    buf.put_u64_le(v.snapshot_sequence);
                    buf.put_u64_le(v.previous_sequence);
                }
                None => {
                    buf.put_u64_le(NO_VIEW);
                }
            }
        }
    }
    if batch.control == DUEL_CONTROL_CHANGE_MAP {
        if batch.map.is_empty() || batch.map.len() > MAX_DUEL_MAP_ID {
            return None;
        }
        buf.put_u8(batch.map.len() as u8);
        buf.put_slice(&batch.map);
    }
    if batch.control == DUEL_CONTROL_BUY_WEAPON {
        if batch.weapon.is_empty() || batch.weapon.len() > MAX_DUEL_WEAPON_ID {
            return None;
        }
        buf.put_u8(batch.weapon.len() as u8);
        buf.put_slice(&batch.weapon);
    }
    Some(buf.to_vec())
}

pub fn decode_moves(mut rest: &[u8]) -> Option<MoveBatch> {
    if rest.len() < 19 {
        return None;
    }
    let event_ack = rest.get_u64_le();
    let control = rest.get_u8();
    let count = rest.get_u8();
    let newest = rest.get_u64_le();
    if control > MAX_DUEL_CONTROL
        || count == 0
        || (count as usize) > MOVE_REDUNDANCY
        || newest < (count as u64) - 1
    {
        return None;
    }
    let has_skins = rest.get_u8();
    if has_skins > 1 {
        return None;
    }
    let skins = if has_skins == 1 {
        Some(read_slot_skins(&mut rest)?)
    } else {
        None
    };

    let mut batch = MoveBatch {
        event_ack,
        control,
        count,
        skins,
        ..MoveBatch::default()
    };

    for i in 0..(count as usize) {
        if rest.len() < 11 {
            return None;
        }
        let mut m = PlayerInput {
            tick: newest - (i as u64),
            buttons: rest.get_u32_le(),
            move_axes: [rest.get_i8(), rest.get_i8()],
            yaw: rest.get_u16_le(),
            pitch: rest.get_i16_le(),
            shot_count: rest.get_u8(),
            shot_fractions: [0; MAX_SHOTS_PER_MOVE],
        };
        if m.move_axes[0] < -127
            || m.move_axes[1] < -127
            || (m.shot_count as usize) > MAX_SHOTS_PER_MOVE
        {
            return None;
        }
        for shot in 0..(m.shot_count as usize) {
            if rest.len() < 10 {
                return None;
            }
            m.shot_fractions[shot] = rest.get_u16_le();
            let view_tick = rest.get_u64_le();
            if view_tick != NO_VIEW {
                if rest.len() < 18 {
                    return None;
                }
                let fraction = rest.get_u16_le();
                let snapshot_sequence = rest.get_u64_le();
                let previous_sequence = rest.get_u64_le();
                batch.views[i][shot] = Some(ShotView {
                    tick: view_tick,
                    fraction,
                    snapshot_sequence,
                    previous_sequence,
                });
            }
        }
        batch.moves[i] = m;
    }

    if control == DUEL_CONTROL_CHANGE_MAP {
        if rest.is_empty() {
            return None;
        }
        let length = rest.get_u8() as usize;
        if length == 0 || length > MAX_DUEL_MAP_ID || length > rest.len() {
            return None;
        }
        batch.map = rest[..length].to_vec();
        rest.advance(length);
    }
    if control == DUEL_CONTROL_BUY_WEAPON {
        if rest.is_empty() {
            return None;
        }
        let length = rest.get_u8() as usize;
        if length == 0 || length > MAX_DUEL_WEAPON_ID || length > rest.len() {
            return None;
        }
        batch.weapon = rest[..length].to_vec();
        rest.advance(length);
    }

    if !rest.is_empty() {
        return None;
    }
    Some(batch)
}
