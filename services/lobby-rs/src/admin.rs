use hmac::{Hmac, Mac};
use rand::RngCore;
use serde::{Deserialize, Serialize};
use sha2::Sha256;
use std::io::ErrorKind;
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use tokio::net::UdpSocket;

pub const ADMIN_PROTOCOL_VERSION: &str = "AV3";
const EMPTY_ID: [u8; 16] = [0u8; 16];
const RANKS: &[&str] = &[
    "iron",
    "bronze",
    "silver",
    "gold",
    "platinum",
    "diamond",
    "ascendant",
    "immortal",
    "radiant",
];

type HmacSha256 = Hmac<Sha256>;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum AdminError {
    InvalidConfig(String),
    NoPlayableScenes,
    RoomLimit,
    Timeout,
    Protocol(String),
    Io(String),
}

impl std::fmt::Display for AdminError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::InvalidConfig(msg) => write!(f, "{msg}"),
            Self::NoPlayableScenes => write!(f, "No playable scenes on this map"),
            Self::RoomLimit => write!(f, "Room capacity reached or map unavailable"),
            Self::Timeout => write!(f, "AimVal room admin timed out"),
            Self::Protocol(msg) => write!(f, "{msg}"),
            Self::Io(msg) => write!(f, "{msg}"),
        }
    }
}

impl std::error::Error for AdminError {}

#[derive(Debug, Clone, Default, Serialize, Deserialize, PartialEq, Eq)]
pub struct SeatReport {
    pub wins: u32,
    pub losses: u32,
    pub draws: u32,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct SessionReport {
    pub active: bool,
    pub map_generation: u32,
    pub seats: [SeatReport; 2],
    pub scene_count: u32,
    pub reservation_ticks: Option<u32>,
}

#[derive(Debug, Clone)]
pub struct AdminConfig {
    pub host: String,
    pub port: u16,
    pub secret: String,
}

#[derive(Debug, Clone)]
pub struct CreateRoomParams<'a> {
    pub map: &'a str,
    pub mode: &'a str,
    pub bot: Option<&'a str>,
    pub weapon: Option<&'a str>,
    pub scenes: Option<u32>,
    pub seats: Option<[&'a str; 2]>,
    pub solo_seat: Option<&'a str>,
    pub freeze_seconds: Option<f64>,
    pub time_limit_seconds: Option<f64>,
}

pub fn valid_room_bot(mode: &str, bot: Option<&str>) -> bool {
    match bot {
        None => true,
        Some(rank) => mode == "duels" && RANKS.contains(&rank),
    }
}

pub fn valid_room_weapon(mode: &str, weapon: Option<&str>) -> bool {
    match weapon {
        None => true,
        Some(w) => {
            mode == "duels"
                && ((1..=24).contains(&w.len())
                    && w.bytes()
                        .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit())
                    || matches!(w, "random-early" | "random-mid" | "random-end"))
        }
    }
}

pub fn valid_room_scenes(mode: &str, scenes: Option<u32>) -> bool {
    match scenes {
        None | Some(0) => true,
        Some(50 | 100 | 200) => mode == "duels",
        Some(_) => false,
    }
}

pub fn validate_secret(secret: &str) -> Result<(), AdminError> {
    let len = secret.len();
    if !(32..=1024).contains(&len) {
        return Err(AdminError::InvalidConfig(
            "AIMVAL_LOBBY_SECRET must contain 32 to 1024 bytes".to_string(),
        ));
    }
    Ok(())
}

pub fn is_hex32(value: &str) -> bool {
    value.len() == 32
        && value
            .bytes()
            .all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'))
}

pub fn hex_encode(bytes: &[u8]) -> String {
    const HEX: &[u8; 16] = b"0123456789abcdef";
    let mut out = String::with_capacity(bytes.len() * 2);
    for &b in bytes {
        out.push(HEX[(b >> 4) as usize] as char);
        out.push(HEX[(b & 0x0f) as usize] as char);
    }
    out
}

pub fn hex_decode_16(s: &str) -> Option<[u8; 16]> {
    if !is_hex32(s) {
        return None;
    }
    let mut out = [0u8; 16];
    let bytes = s.as_bytes();
    for i in 0..16 {
        let hi = hex_nibble(bytes[i * 2])?;
        let lo = hex_nibble(bytes[i * 2 + 1])?;
        out[i] = (hi << 4) | lo;
    }
    Some(out)
}

fn hex_nibble(b: u8) -> Option<u8> {
    match b {
        b'0'..=b'9' => Some(b - b'0'),
        b'a'..=b'f' => Some(b - b'a' + 10),
        _ => None,
    }
}

fn prefix(kind: u8) -> [u8; 4] {
    [b'A', b'V', b'3', kind]
}

pub fn tag(secret: &[u8], message: &[u8]) -> [u8; 16] {
    let mut mac = HmacSha256::new_from_slice(secret).expect("HMAC accepts any key length");
    mac.update(message);
    let digest = mac.finalize().into_bytes();
    let mut out = [0u8; 16];
    out.copy_from_slice(&digest[..16]);
    out
}

pub fn constant_time_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    let mut diff = 0u8;
    for (&x, &y) in a.iter().zip(b.iter()) {
        diff |= x ^ y;
    }
    diff == 0
}

pub fn room_seat(secret: &[u8], ticket: &str) -> [u8; 16] {
    let msg = format!("AimVal duel seat v2 {ticket}");
    tag(secret, msg.as_bytes())
}

pub fn issue_room_token(
    secret: &str,
    room: &str,
    lifetime_seconds: u64,
    seat: Option<&str>,
) -> Result<String, AdminError> {
    validate_secret(secret)?;
    let room_bytes = hex_decode_16(room).ok_or_else(|| {
        AdminError::InvalidConfig("Invalid room ID or token lifetime".to_string())
    })?;
    if !(1..=60).contains(&lifetime_seconds) {
        return Err(AdminError::InvalidConfig(
            "Invalid room ID or token lifetime".to_string(),
        ));
    }
    if let Some(s) = seat {
        if !is_hex32(s) {
            return Err(AdminError::InvalidConfig(
                "Invalid room ID or token lifetime".to_string(),
            ));
        }
    }

    let mut claims = [0u8; 40];
    claims[0..16].copy_from_slice(&room_bytes);
    let mut nonce = [0u8; 16];
    rand::thread_rng().fill_bytes(&mut nonce);
    if let Some(s) = seat {
        let seat_key = room_seat(secret.as_bytes(), s);
        let seat_tag = tag(&seat_key, &nonce[0..8]);
        nonce[8..16].copy_from_slice(&seat_tag[0..8]);
    }
    claims[16..32].copy_from_slice(&nonce);

    let now_secs = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap_or_default()
        .as_secs();
    claims[32..40].copy_from_slice(&(now_secs + lifetime_seconds).to_le_bytes());

    let mut sig_input = Vec::with_capacity(20 + 40);
    sig_input.extend_from_slice(b"AimVal room token v1");
    sig_input.extend_from_slice(&claims);
    let signature = tag(secret.as_bytes(), &sig_input);

    let mut full = Vec::with_capacity(56);
    full.extend_from_slice(&claims);
    full.extend_from_slice(&signature);
    Ok(hex_encode(&full))
}

fn is_valid_label(s: &str) -> bool {
    (1..=32).contains(&s.len())
        && s.bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}

fn ticks(seconds: Option<f64>, max: f64, mode: &str) -> Result<u32, AdminError> {
    match seconds {
        None => Ok(u32::MAX),
        Some(s) => {
            if mode != "duels" || !s.is_finite() || s < 0.0 || s > max {
                return Err(AdminError::InvalidConfig("Invalid duel timing".to_string()));
            }
            Ok((s * 128.0).round() as u32)
        }
    }
}

pub fn build_create_room_payload(
    secret: &[u8],
    params: &CreateRoomParams<'_>,
) -> Result<Vec<u8>, AdminError> {
    if !is_valid_label(params.map) || !is_valid_label(params.mode) {
        return Err(AdminError::InvalidConfig("Invalid map or mode".to_string()));
    }
    if !valid_room_bot(params.mode, params.bot) {
        return Err(AdminError::InvalidConfig(
            "Invalid duel bot rank".to_string(),
        ));
    }
    if !valid_room_weapon(params.mode, params.weapon) {
        return Err(AdminError::InvalidConfig("Invalid duel weapon".to_string()));
    }
    if !valid_room_scenes(params.mode, params.scenes) {
        return Err(AdminError::InvalidConfig(
            "Invalid duel scene count".to_string(),
        ));
    }

    let server_mode = if params.mode == "duels" && params.scenes.unwrap_or(0) != 0 {
        format!(
            "duels-{}-{}",
            params.weapon.unwrap_or("vandal"),
            params.scenes.unwrap()
        )
    } else if let Some(w) = params.weapon.filter(|w| *w != "vandal") {
        format!("duels-{w}")
    } else {
        params.mode.to_string()
    };

    let freeze_ticks = ticks(params.freeze_seconds, 60.0, params.mode)?;
    let time_limit_ticks = ticks(params.time_limit_seconds, 600.0, params.mode)?;

    let mut labels = Vec::new();
    labels.push(params.map.len() as u8);
    labels.extend_from_slice(params.map.as_bytes());
    labels.push(server_mode.len() as u8);
    labels.extend_from_slice(server_mode.as_bytes());
    labels.extend_from_slice(&freeze_ticks.to_le_bytes());
    labels.extend_from_slice(&time_limit_ticks.to_le_bytes());

    if let Some(bot) = params.bot {
        labels.push(bot.len() as u8);
        labels.extend_from_slice(bot.as_bytes());
    }

    if let Some(s0) = params.solo_seat {
        if !is_hex32(s0) || params.bot.is_none() {
            return Err(AdminError::InvalidConfig("Invalid room seats".to_string()));
        }
        labels.push(0);
        labels.extend_from_slice(&room_seat(secret, s0));
        labels.extend_from_slice(&EMPTY_ID);
    } else if let Some([s0, s1]) = params.seats {
        if !is_hex32(s0) || !is_hex32(s1) || s0 == s1 || params.bot.is_some() {
            return Err(AdminError::InvalidConfig("Invalid room seats".to_string()));
        }
        labels.push(0);
        labels.extend_from_slice(&room_seat(secret, s0));
        labels.extend_from_slice(&room_seat(secret, s1));
    }

    Ok(labels)
}

pub fn parse_session_report(data: &[u8]) -> Result<SessionReport, AdminError> {
    if data.len() < 37 {
        return Err(AdminError::Protocol(
            "Session report shorter than 37 bytes".to_string(),
        ));
    }
    let read_u32 =
        |offset: usize| -> u32 { u32::from_le_bytes(data[offset..offset + 4].try_into().unwrap()) };
    let seats = [
        SeatReport {
            wins: read_u32(5),
            losses: read_u32(9),
            draws: read_u32(13),
        },
        SeatReport {
            wins: read_u32(17),
            losses: read_u32(21),
            draws: read_u32(25),
        },
    ];
    let deadline = read_u32(33);
    Ok(SessionReport {
        active: data[0] == 1,
        map_generation: read_u32(1),
        seats,
        scene_count: read_u32(29),
        reservation_ticks: if deadline == u32::MAX {
            None
        } else {
            Some(deadline)
        },
    })
}

enum AdminResponse {
    Body(Vec<u8>),
    Hex(Option<String>),
}

async fn send_pkt(socket: &UdpSocket, pkt: &[u8]) -> Result<(), AdminError> {
    match socket.send(pkt).await {
        Ok(_) => Ok(()),
        Err(e) if e.kind() == ErrorKind::ConnectionRefused => Ok(()),
        Err(e) => Err(AdminError::Io(e.to_string())),
    }
}

async fn admin_request(
    config: &AdminConfig,
    kind: u8,
    reply_kind: u8,
    data: &[u8],
    timeout: Duration,
) -> Result<AdminResponse, AdminError> {
    validate_secret(&config.secret)?;
    if config.port == 0 {
        return Err(AdminError::InvalidConfig("Invalid admin port".to_string()));
    }

    let mut nonce = [0u8; 16];
    rand::thread_rng().fill_bytes(&mut nonce);

    let reply_size = if reply_kind == 15 { 73 } else { 52 };
    let valid_length = |len: usize| -> bool {
        if reply_kind == 21 {
            len > 36 && len <= 1024
        } else {
            len == reply_size
        }
    };

    let mut hello = Vec::with_capacity(36);
    hello.extend_from_slice(&prefix(8));
    hello.extend_from_slice(&nonce);
    hello.extend_from_slice(&[0u8; 16]);
    let mut request = hello.clone();

    let socket = UdpSocket::bind("0.0.0.0:0")
        .await
        .map_err(|e| AdminError::Io(e.to_string()))?;
    socket
        .connect((config.host.as_str(), config.port))
        .await
        .map_err(|e| AdminError::Io(e.to_string()))?;

    send_pkt(&socket, &request).await?;

    let deadline = tokio::time::Instant::now() + timeout;
    let mut retry_interval = tokio::time::interval(Duration::from_millis(150));
    retry_interval.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
    // Skip the immediate first tick since we just sent `request`.
    retry_interval.tick().await;

    let mut attempts: u64 = 0;
    let mut buf = [0u8; 1500];
    let secret_bytes = config.secret.as_bytes();

    loop {
        tokio::select! {
            _ = tokio::time::sleep_until(deadline) => {
                return Err(AdminError::Timeout);
            }
            _ = retry_interval.tick() => {
                attempts += 1;
                let pkt = if attempts.is_multiple_of(10) { &hello } else { &request };
                send_pkt(&socket, pkt).await?;
            }
            recv = socket.recv(&mut buf) => {
                let len = match recv {
                    Ok(n) => n,
                    Err(e) if e.kind() == ErrorKind::ConnectionRefused => continue,
                    Err(e) => return Err(AdminError::Io(e.to_string())),
                };
                let packet = &buf[..len];
                if packet.len() < 20 || packet[4..20] != nonce {
                    continue;
                }
                if packet.len() == 36 && packet[0..4] == prefix(9) {
                    let mut claims = Vec::with_capacity(36 + data.len());
                    claims.extend_from_slice(&prefix(kind));
                    claims.extend_from_slice(&nonce);
                    claims.extend_from_slice(&packet[20..36]);
                    claims.extend_from_slice(data);
                    let sig = tag(secret_bytes, &claims);
                    claims.extend_from_slice(&sig);
                    if claims != request {
                        request = claims;
                        send_pkt(&socket, &request).await?;
                    }
                } else if request[3] == kind
                    && valid_length(packet.len())
                    && packet[0..4] == prefix(reply_kind)
                    && constant_time_eq(
                        &tag(secret_bytes, &packet[..packet.len() - 16]),
                        &packet[packet.len() - 16..],
                    )
                {
                    let body = &packet[20..packet.len() - 16];
                    if reply_kind == 15 || reply_kind == 21 {
                        return Ok(AdminResponse::Body(body.to_vec()));
                    } else if body == EMPTY_ID {
                        return Ok(AdminResponse::Hex(None));
                    } else {
                        return Ok(AdminResponse::Hex(Some(hex_encode(body))));
                    }
                } else if request[3] == kind
                    && kind == 10
                    && packet.len() == 37
                    && packet[0..4] == prefix(19)
                    && constant_time_eq(
                        &tag(secret_bytes, &packet[..packet.len() - 16]),
                        &packet[packet.len() - 16..],
                    )
                {
                    let code = packet[20];
                    if code == 1 {
                        return Err(AdminError::NoPlayableScenes);
                    }
                    return Err(AdminError::RoomLimit);
                }
            }
        }
    }
}

pub async fn create_room(
    config: &AdminConfig,
    params: &CreateRoomParams<'_>,
) -> Result<String, AdminError> {
    let labels = build_create_room_payload(config.secret.as_bytes(), params)?;
    match admin_request(config, 10, 11, &labels, Duration::from_secs(240)).await? {
        AdminResponse::Hex(Some(id)) => Ok(id),
        AdminResponse::Hex(None) => Err(AdminError::RoomLimit),
        AdminResponse::Body(_) => Err(AdminError::Protocol("Unexpected binary reply".to_string())),
    }
}

pub async fn room_exists(config: &AdminConfig, room: &str) -> Result<bool, AdminError> {
    let room_bytes = hex_decode_16(room)
        .ok_or_else(|| AdminError::InvalidConfig("Invalid room ID".to_string()))?;
    match admin_request(config, 12, 13, &room_bytes, Duration::from_secs(3)).await? {
        AdminResponse::Hex(Some(id)) => Ok(id == room),
        AdminResponse::Hex(None) => Ok(false),
        AdminResponse::Body(_) => Err(AdminError::Protocol("Unexpected binary reply".to_string())),
    }
}

pub async fn room_session_status(
    config: &AdminConfig,
    room: &str,
) -> Result<SessionReport, AdminError> {
    session_request(config, room, 14).await
}

pub async fn end_room_session(
    config: &AdminConfig,
    room: &str,
) -> Result<SessionReport, AdminError> {
    session_request(config, room, 16).await
}

async fn session_request(
    config: &AdminConfig,
    room: &str,
    kind: u8,
) -> Result<SessionReport, AdminError> {
    let room_bytes = hex_decode_16(room)
        .ok_or_else(|| AdminError::InvalidConfig("Invalid room ID".to_string()))?;
    match admin_request(config, kind, 15, &room_bytes, Duration::from_secs(3)).await? {
        AdminResponse::Body(body) => parse_session_report(&body),
        AdminResponse::Hex(_) => Err(AdminError::Protocol("Unexpected hex reply".to_string())),
    }
}

pub async fn room_session_scene(
    config: &AdminConfig,
    room: &str,
    index: u32,
) -> Result<serde_json::Value, AdminError> {
    let room_bytes = hex_decode_16(room)
        .ok_or_else(|| AdminError::InvalidConfig("Invalid room ID".to_string()))?;
    let mut data = [0u8; 20];
    data[..16].copy_from_slice(&room_bytes);
    data[16..20].copy_from_slice(&index.to_le_bytes());
    match admin_request(config, 20, 21, &data, Duration::from_secs(3)).await? {
        AdminResponse::Body(body) => serde_json::from_slice(&body)
            .map_err(|e| AdminError::Protocol(format!("Invalid scene JSON: {e}"))),
        AdminResponse::Hex(_) => Err(AdminError::Protocol("Unexpected hex reply".to_string())),
    }
}

pub async fn query_game_status(host: &str, port: u16) -> Result<serde_json::Value, AdminError> {
    let mut req = [0u8; 1024];
    let magic = b"AIMVAL_STATUS v1";
    req[..magic.len()].copy_from_slice(magic);

    let socket = UdpSocket::bind("0.0.0.0:0")
        .await
        .map_err(|e| AdminError::Io(e.to_string()))?;
    socket
        .connect((host, port))
        .await
        .map_err(|e| AdminError::Io(e.to_string()))?;
    if let Err(e) = socket.send(&req).await {
        if e.kind() != ErrorKind::ConnectionRefused {
            return Err(AdminError::Io(e.to_string()));
        }
    }

    let deadline = tokio::time::Instant::now() + Duration::from_secs(3);
    let mut buf = [0u8; 2048];
    loop {
        tokio::select! {
            _ = tokio::time::sleep_until(deadline) => {
                return Err(AdminError::Timeout);
            }
            recv = socket.recv(&mut buf) => {
                match recv {
                    Ok(n) => {
                        return serde_json::from_slice(&buf[..n])
                            .map_err(|e| AdminError::Protocol(format!("Invalid status JSON: {e}")));
                    }
                    Err(e) if e.kind() == ErrorKind::ConnectionRefused => continue,
                    Err(e) => return Err(AdminError::Io(e.to_string())),
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[tokio::test]
    async fn av3_signs_session_status_end_and_existence() {
        let server = UdpSocket::bind("127.0.0.1:0").await.unwrap();
        let port = server.local_addr().unwrap().port();
        let secret = "test fixture secret used only in this process".to_string();
        let room_bytes = [1u8; 16];
        let room_hex = hex_encode(&room_bytes);
        let cookie = [2u8; 16];
        let secret_clone = secret.clone();

        let task = tokio::spawn(async move {
            let mut active = true;
            let mut buf = [0u8; 1024];
            for _ in 0..8 {
                let Ok((n, from)) = server.recv_from(&mut buf).await else {
                    break;
                };
                let req = &buf[..n];
                assert_eq!(&req[0..3], b"AV3");
                let kind = req[3];
                let nonce = &req[4..20];
                if kind == 8 {
                    let mut resp = Vec::new();
                    resp.extend_from_slice(b"AV3\x09");
                    resp.extend_from_slice(nonce);
                    resp.extend_from_slice(&cookie);
                    server.send_to(&resp, from).await.unwrap();
                    continue;
                }
                assert_eq!(&req[20..36], &cookie);
                assert_eq!(&req[36..52], &room_bytes);
                let expected_sig = tag(secret_clone.as_bytes(), &req[..52]);
                assert_eq!(&req[52..], &expected_sig);
                if kind == 16 {
                    active = false;
                }
                assert!(matches!(kind, 12 | 14 | 16));
                let mut claims = Vec::new();
                claims.extend_from_slice(&[b'A', b'V', b'3', if kind == 12 { 13 } else { 15 }]);
                claims.extend_from_slice(nonce);
                if kind == 12 {
                    if active {
                        claims.extend_from_slice(&room_bytes);
                    } else {
                        claims.extend_from_slice(&EMPTY_ID);
                    }
                } else {
                    let mut body = [0u8; 37];
                    body[0] = u8::from(active);
                    let counts = [3u32, 10, 2, 1, 2, 10, 1];
                    for (i, c) in counts.iter().enumerate() {
                        body[1 + i * 4..5 + i * 4].copy_from_slice(&c.to_le_bytes());
                    }
                    body[29..33].copy_from_slice(&13u32.to_le_bytes());
                    body[33..37].copy_from_slice(&u32::MAX.to_le_bytes());
                    claims.extend_from_slice(&body);
                }
                let sig = tag(secret_clone.as_bytes(), &claims);
                claims.extend_from_slice(&sig);
                server.send_to(&claims, from).await.unwrap();
            }
        });

        let cfg = AdminConfig {
            host: "127.0.0.1".to_string(),
            port,
            secret,
        };
        assert!(room_exists(&cfg, &room_hex).await.unwrap());
        let status = room_session_status(&cfg, &room_hex).await.unwrap();
        assert_eq!(
            status,
            SessionReport {
                active: true,
                map_generation: 3,
                seats: [
                    SeatReport {
                        wins: 10,
                        losses: 2,
                        draws: 1
                    },
                    SeatReport {
                        wins: 2,
                        losses: 10,
                        draws: 1
                    }
                ],
                scene_count: 13,
                reservation_ticks: None,
            }
        );
        let ended = end_room_session(&cfg, &room_hex).await.unwrap();
        assert!(!ended.active);
        assert!(!room_exists(&cfg, &room_hex).await.unwrap());
        task.abort();
    }

    #[tokio::test]
    async fn create_room_sends_timing_ticks_and_reports_no_playable_scenes() {
        let server = UdpSocket::bind("127.0.0.1:0").await.unwrap();
        let port = server.local_addr().unwrap().port();
        let secret = "test fixture secret used only in this process".to_string();
        let cookie = [3u8; 16];
        let secret_clone = secret.clone();

        let task = tokio::spawn(async move {
            let mut buf = [0u8; 1024];
            let mut timings = Vec::new();
            loop {
                let (n, from) = server.recv_from(&mut buf).await.unwrap();
                let req = &buf[..n];
                let kind = req[3];
                let nonce = &req[4..20];
                if kind == 8 {
                    let mut resp = Vec::new();
                    resp.extend_from_slice(b"AV3\x09");
                    resp.extend_from_slice(nonce);
                    resp.extend_from_slice(&cookie);
                    server.send_to(&resp, from).await.unwrap();
                    continue;
                }
                assert_eq!(kind, 10);
                let mode_offset = 37 + req[36] as usize;
                let timing_offset = mode_offset + 1 + req[mode_offset] as usize;
                let freeze =
                    u32::from_le_bytes(req[timing_offset..timing_offset + 4].try_into().unwrap());
                let limit = u32::from_le_bytes(
                    req[timing_offset + 4..timing_offset + 8]
                        .try_into()
                        .unwrap(),
                );
                timings.push((freeze, limit));
                assert_eq!(timings[0], (320, 76_800));

                let mut claims = Vec::new();
                claims.extend_from_slice(b"AV3\x13");
                claims.extend_from_slice(nonce);
                claims.push(1);
                let sig = tag(secret_clone.as_bytes(), &claims);
                claims.extend_from_slice(&sig);
                server.send_to(&claims, from).await.unwrap();
            }
        });

        let cfg = AdminConfig {
            host: "127.0.0.1".to_string(),
            port,
            secret,
        };
        let err = create_room(
            &cfg,
            &CreateRoomParams {
                map: "ascent",
                mode: "duels",
                bot: None,
                weapon: None,
                scenes: None,
                seats: None,
                solo_seat: None,
                freeze_seconds: Some(2.5),
                time_limit_seconds: Some(600.0),
            },
        )
        .await
        .unwrap_err();
        assert_eq!(err, AdminError::NoPlayableScenes);
        task.abort();
    }

    #[test]
    fn room_token_format_and_seat_binding() {
        let secret = "test fixture secret used only in this process";
        let room = "00000000000000000000000000000001";
        let seat = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        let tok1 = issue_room_token(secret, room, 30, Some(seat)).unwrap();
        let tok2 = issue_room_token(secret, room, 30, Some(seat)).unwrap();
        assert_eq!(tok1.len(), 112);
        assert!(tok1.starts_with(room));
        assert_ne!(&tok1[32..64], &tok2[32..64]);
        assert_ne!(&tok1[32..64], seat);
    }
}
