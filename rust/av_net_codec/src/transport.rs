use bytes::{Buf, BufMut, BytesMut};
use hmac::{Hmac, Mac};
use sha2::Sha256;
use subtle::ConstantTimeEq;

pub const MAX_DATAGRAM: usize = 1024;
pub const TICK_RATE: u64 = 128;
pub const COOKIE_PERIOD: u64 = TICK_RATE * 4;
pub const GAME_UDP_VERSION: &[u8] = b"AV12";
pub const ADMIN_PROTOCOL_VERSION: &[u8] = b"AV3";
pub const SEALED_OVERHEAD: usize = 4 + 1 + 3 * 8 + 16;
pub const MAX_SEALED_BODY: usize = MAX_DATAGRAM - SEALED_OVERHEAD;

pub type Tick = u64;
pub type Tag = [u8; 16];

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum Kind {
    Hello = 1,
    Challenge = 2,
    Connect = 3,
    Welcome = 4,
    Input = 5,
    Snapshot = 6,
    Leave = 7,
    AdminHello = 8,
    AdminChallenge = 9,
    CreateRoom = 10,
    RoomCreated = 11,
    LookupRoom = 12,
    RoomStatus = 13,
    SessionStatus = 14,
    SessionReport = 15,
    EndSession = 16,
    LoadRoomMap = 17,
    RefreshScenes = 18,
    RoomError = 19,
    SessionScene = 20,
    SceneReport = 21,
}

impl Kind {
    pub fn from_u8(v: u8) -> Option<Self> {
        match v {
            1 => Some(Self::Hello),
            2 => Some(Self::Challenge),
            3 => Some(Self::Connect),
            4 => Some(Self::Welcome),
            5 => Some(Self::Input),
            6 => Some(Self::Snapshot),
            7 => Some(Self::Leave),
            8 => Some(Self::AdminHello),
            9 => Some(Self::AdminChallenge),
            10 => Some(Self::CreateRoom),
            11 => Some(Self::RoomCreated),
            12 => Some(Self::LookupRoom),
            13 => Some(Self::RoomStatus),
            14 => Some(Self::SessionStatus),
            15 => Some(Self::SessionReport),
            16 => Some(Self::EndSession),
            17 => Some(Self::LoadRoomMap),
            18 => Some(Self::RefreshScenes),
            19 => Some(Self::RoomError),
            20 => Some(Self::SessionScene),
            21 => Some(Self::SceneReport),
            _ => None,
        }
    }

    pub fn is_admin(self) -> bool {
        (self as u8) >= (Self::AdminHello as u8)
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Challenge {
    pub nonce: Tag,
    pub cookie: Tag,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct Header {
    pub session: u64,
    pub sequence: u64,
    pub ack: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub struct ReceiveWindow {
    pub newest: u64,
    pub seen: u64,
}

impl ReceiveWindow {
    pub fn accept(&mut self, sequence: u64) -> bool {
        if sequence == 0 {
            return false;
        }
        if sequence > self.newest {
            let advance = sequence - self.newest;
            self.seen = if advance < 64 {
                (self.seen << advance) | 1
            } else {
                1
            };
            self.newest = sequence;
            return true;
        }
        let age = self.newest - sequence;
        if age >= 64 || (self.seen & (1u64 << age)) != 0 {
            return false;
        }
        self.seen |= 1u64 << age;
        true
    }
}

pub fn mac(key: &[u8], data: &[u8]) -> Tag {
    let mut hasher = Hmac::<Sha256>::new_from_slice(key).expect("HMAC accepts any key size");
    hasher.update(data);
    let result = hasher.finalize().into_bytes();
    let mut tag = [0u8; 16];
    tag.copy_from_slice(&result[..16]);
    tag
}

pub fn same_tag(a: &Tag, b: &Tag) -> bool {
    bool::from(a.ct_eq(b))
}

pub fn write_message_header(buf: &mut BytesMut, kind: Kind) {
    let prefix = if kind.is_admin() {
        ADMIN_PROTOCOL_VERSION
    } else {
        GAME_UDP_VERSION
    };
    buf.put_slice(prefix);
    buf.put_u8(kind as u8);
}

pub fn message(kind: Kind) -> Vec<u8> {
    let mut buf = BytesMut::with_capacity(8);
    write_message_header(&mut buf, kind);
    buf.to_vec()
}

pub fn read_kind(data: &[u8]) -> Option<(Kind, &[u8])> {
    if data.len() > MAX_DATAGRAM {
        return None;
    }
    let parse = |version: &[u8], expect_admin: bool| -> Option<(Kind, &[u8])> {
        if data.len() < version.len() + 1 || !data.starts_with(version) {
            return None;
        }
        let kind_byte = data[version.len()];
        let kind = Kind::from_u8(kind_byte)?;
        if kind.is_admin() != expect_admin {
            return None;
        }
        Some((kind, &data[version.len() + 1..]))
    };
    parse(GAME_UDP_VERSION, false).or_else(|| parse(ADMIN_PROTOCOL_VERSION, true))
}

pub fn hello(kind: Kind, nonce: &Tag) -> Vec<u8> {
    let mut buf = BytesMut::with_capacity(5 + 32);
    write_message_header(&mut buf, kind);
    buf.put_slice(nonce);
    buf.put_slice(&[0u8; 16]);
    buf.to_vec()
}

pub fn read_challenge(body: &[u8]) -> Option<Challenge> {
    if body.len() != 32 {
        return None;
    }
    let mut nonce = [0u8; 16];
    let mut cookie = [0u8; 16];
    nonce.copy_from_slice(&body[..16]);
    cookie.copy_from_slice(&body[16..32]);
    Some(Challenge { nonce, cookie })
}

pub fn issue_cookie(
    key: &[u8],
    ipv4: u32,
    port: u16,
    nonce: &Tag,
    now: Tick,
    kind: Kind,
) -> Tag {
    let mut buf = BytesMut::with_capacity(5 + 4 + 2 + 16 + 8);
    write_message_header(&mut buf, kind);
    buf.put_u32_le(ipv4);
    buf.put_u16_le(port);
    buf.put_slice(nonce);
    buf.put_u64_le(now / COOKIE_PERIOD);
    mac(key, &buf)
}

pub fn verify_cookie(
    key: &[u8],
    ipv4: u32,
    port: u16,
    nonce: &Tag,
    cookie: &Tag,
    now: Tick,
    kind: Kind,
) -> bool {
    same_tag(cookie, &issue_cookie(key, ipv4, port, nonce, now, kind))
        || (now >= COOKIE_PERIOD
            && same_tag(
                cookie,
                &issue_cookie(key, ipv4, port, nonce, now - COOKIE_PERIOD, kind),
            ))
}

pub fn seal(kind: Kind, header: Header, body: &[u8], key: &Tag) -> Option<Vec<u8>> {
    if body.len() > MAX_SEALED_BODY {
        return None;
    }
    let mut buf = BytesMut::with_capacity(SEALED_OVERHEAD + body.len());
    write_message_header(&mut buf, kind);
    buf.put_u64_le(header.session);
    buf.put_u64_le(header.sequence);
    buf.put_u64_le(header.ack);
    buf.put_slice(body);
    let tag = mac(key, &buf);
    buf.put_slice(&tag);
    Some(buf.to_vec())
}

pub fn open<'a>(kind: Kind, packet: &'a [u8], key: &Tag) -> Option<(Header, &'a [u8])> {
    if packet.len() < 16 || packet.len() > MAX_DATAGRAM {
        return None;
    }
    let split = packet.len() - 16;
    let (signed_data, tag_slice) = packet.split_at(split);
    let mut expected = [0u8; 16];
    expected.copy_from_slice(tag_slice);

    let (parsed_kind, mut rest) = read_kind(signed_data)?;
    if parsed_kind != kind || rest.len() < 24 {
        return None;
    }
    let session = rest.get_u64_le();
    let sequence = rest.get_u64_le();
    let ack = rest.get_u64_le();
    if session == 0 || sequence == 0 {
        return None;
    }
    if !same_tag(&expected, &mac(key, signed_data)) {
        return None;
    }
    Some((
        Header {
            session,
            sequence,
            ack,
        },
        rest,
    ))
}
