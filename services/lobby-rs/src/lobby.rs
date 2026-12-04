use crate::admin::{
    create_room, end_room_session, issue_room_token, query_game_status, room_session_scene,
    room_session_status, valid_room_bot, valid_room_scenes, valid_room_weapon, validate_secret,
    AdminConfig, AdminError, CreateRoomParams, SeatReport, SessionReport, ADMIN_PROTOCOL_VERSION,
};
use crate::catalog::{map_info, random_map_id, random_weapon_id, weapon_info};
use axum::body::{to_bytes, Body};
use axum::extract::{ConnectInfo, State};
use axum::http::{header, HeaderMap, HeaderValue, Method, Request, StatusCode};
use axum::response::Response;
use axum::routing::any;
use axum::Router;
use rand::{Rng, RngCore};
use serde_json::{json, Map, Value};
use std::borrow::Borrow;
use std::collections::HashMap;
use std::future::Future;
use std::net::{IpAddr, SocketAddr};
use std::path::PathBuf;
use std::pin::Pin;
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime, UNIX_EPOCH};
use tokio::sync::{watch, Mutex as AsyncMutex};

const ALPHABET: &[u8] = b"23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
const BODY_LIMIT: usize = 2048;
const RATE_WINDOW_MS: u64 = 60_000;
const MAX_ADDRESSES: usize = 2048;
const MAX_PENDING: usize = 32;
const SEAT_LEASE_MS: u64 = 45_000;
const SUMMARY_RETENTION_MS: u64 = 60_000;
const LOBBY_API_VERSION: u64 = 2;

pub type BoxFuture<'a, T> = Pin<Box<dyn Future<Output = T> + Send + 'a>>;

pub trait LobbyBackend: Send + Sync + 'static {
    fn create_room<'a>(
        &'a self,
        params: CreateRoomParams<'a>,
    ) -> BoxFuture<'a, Result<String, AdminError>>;
    fn status<'a>(&'a self, room: &'a str) -> BoxFuture<'a, Result<SessionReport, AdminError>>;
    fn end<'a>(&'a self, room: &'a str) -> BoxFuture<'a, Result<SessionReport, AdminError>>;
    fn scene<'a>(&'a self, room: &'a str, index: u32) -> BoxFuture<'a, Result<Value, AdminError>>;
    fn query_status<'a>(&'a self) -> BoxFuture<'a, Result<Value, AdminError>>;
}

pub struct UdpBackend {
    pub admin: AdminConfig,
    pub game_address: String,
    pub game_port: u16,
}

impl LobbyBackend for UdpBackend {
    fn create_room<'a>(
        &'a self,
        params: CreateRoomParams<'a>,
    ) -> BoxFuture<'a, Result<String, AdminError>> {
        Box::pin(async move { create_room(&self.admin, &params).await })
    }

    fn status<'a>(&'a self, room: &'a str) -> BoxFuture<'a, Result<SessionReport, AdminError>> {
        Box::pin(async move { room_session_status(&self.admin, room).await })
    }

    fn end<'a>(&'a self, room: &'a str) -> BoxFuture<'a, Result<SessionReport, AdminError>> {
        Box::pin(async move { end_room_session(&self.admin, room).await })
    }

    fn scene<'a>(&'a self, room: &'a str, index: u32) -> BoxFuture<'a, Result<Value, AdminError>> {
        Box::pin(async move { room_session_scene(&self.admin, room, index).await })
    }

    fn query_status<'a>(&'a self) -> BoxFuture<'a, Result<Value, AdminError>> {
        Box::pin(async move { query_game_status(&self.game_address, self.game_port).await })
    }
}

pub struct LobbyConfig {
    pub secret: String,
    pub address: String,
    pub game_port: u16,
    pub max_codes: usize,
    pub rate_limit: usize,
    pub sweep_ms: u64,
    pub state_directory: Option<PathBuf>,
    pub now: Arc<dyn Fn() -> u64 + Send + Sync>,
}

impl LobbyConfig {
    pub fn system_now() -> u64 {
        SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .unwrap_or_default()
            .as_millis() as u64
    }
}

#[derive(Debug)]
struct RequestError {
    status: StatusCode,
    message: String,
}

impl RequestError {
    fn new(status: StatusCode, message: impl Into<String>) -> Self {
        Self {
            status,
            message: message.into(),
        }
    }
}

/// Insertion-ordered map backed by a Vec, matching JS `Map` iteration and eviction order.
#[derive(Clone, Debug)]
struct OrderedMap<K, V> {
    entries: Vec<(K, V)>,
}

impl<K, V> Default for OrderedMap<K, V> {
    fn default() -> Self {
        Self {
            entries: Vec::new(),
        }
    }
}

impl<K: PartialEq, V> OrderedMap<K, V> {
    fn len(&self) -> usize {
        self.entries.len()
    }

    fn is_empty(&self) -> bool {
        self.entries.is_empty()
    }

    fn contains_key<Q>(&self, key: &Q) -> bool
    where
        K: Borrow<Q>,
        Q: PartialEq + ?Sized,
    {
        self.entries.iter().any(|(k, _)| k.borrow() == key)
    }

    fn get<Q>(&self, key: &Q) -> Option<&V>
    where
        K: Borrow<Q>,
        Q: PartialEq + ?Sized,
    {
        self.entries
            .iter()
            .find(|(k, _)| k.borrow() == key)
            .map(|(_, v)| v)
    }

    fn get_mut<Q>(&mut self, key: &Q) -> Option<&mut V>
    where
        K: Borrow<Q>,
        Q: PartialEq + ?Sized,
    {
        self.entries
            .iter_mut()
            .find(|(k, _)| k.borrow() == key)
            .map(|(_, v)| v)
    }

    fn insert(&mut self, key: K, value: V) {
        if let Some(existing) = self.get_mut(&key) {
            *existing = value;
        } else {
            self.entries.push((key, value));
        }
    }

    fn remove<Q>(&mut self, key: &Q) -> Option<V>
    where
        K: Borrow<Q>,
        Q: PartialEq + ?Sized,
    {
        let idx = self.entries.iter().position(|(k, _)| k.borrow() == key)?;
        Some(self.entries.remove(idx).1)
    }

    fn first_key(&self) -> Option<&K> {
        self.entries.first().map(|(k, _)| k)
    }

    fn pop_first(&mut self) -> Option<(K, V)> {
        if self.entries.is_empty() {
            None
        } else {
            Some(self.entries.remove(0))
        }
    }
}

#[derive(Clone)]
struct Player {
    name: String,
    color: u8,
    ready: bool,
    until: u64,
}

#[derive(Clone)]
struct PartySummary {
    map_generation: u32,
    tickets: Vec<String>,
    results: Vec<SeatReport>,
}

#[derive(Clone)]
struct RoomEntry {
    is_party: bool,
    room: Option<String>,
    last_room: Option<String>,
    map: String,
    room_map: Option<String>,
    mode: String,
    weapon: String,
    room_weapon: Option<String>,
    scenes: u32,
    freeze_seconds: Option<f64>,
    time_limit_seconds: Option<f64>,
    bot: Option<String>,
    players: OrderedMap<String, Player>,
    revision: u64,
    host_ticket: Option<String>,
    launching: bool,
    report: Option<SessionReport>,
    summary: Option<PartySummary>,
    counted: Option<[SeatReport; 2]>,
}

#[derive(Clone)]
struct ClosedSummary {
    tickets: Vec<String>,
    map_generation: u32,
    seats: Vec<SeatReport>,
    until: u64,
}

#[derive(Clone)]
struct Session {
    code: String,
    tickets: Vec<String>,
    until: Option<u64>,
    report: Option<SessionReport>,
}

struct RateBucket {
    until: u64,
    requests: usize,
}

#[derive(Clone, Default, serde::Serialize, serde::Deserialize)]
struct LeaderTotals {
    wins: u64,
    losses: u64,
    draws: u64,
}

struct LobbyState {
    codes: OrderedMap<String, RoomEntry>,
    summaries: OrderedMap<String, ClosedSummary>,
    sessions: HashMap<String, Session>,
    addresses: HashMap<String, RateBucket>,
    totals: HashMap<String, LeaderTotals>,
    pending: usize,
    creating: usize,
    cursor_index: usize,
    lookups: HashMap<String, watch::Receiver<Option<Result<bool, AdminError>>>>,
}

type StatusFlightRx = watch::Receiver<Option<Result<Value, AdminError>>>;

pub struct LobbyApp {
    secret: String,
    address: String,
    game_port: u16,
    max_codes: usize,
    rate_limit: usize,
    leaderboard_file: Option<PathBuf>,
    now: Arc<dyn Fn() -> u64 + Send + Sync>,
    backend: Arc<dyn LobbyBackend>,
    state: Mutex<LobbyState>,
    status_flight: AsyncMutex<Option<StatusFlightRx>>,
}

struct PendingGuard(Arc<LobbyApp>);
impl Drop for PendingGuard {
    fn drop(&mut self) {
        let mut s = self.0.state.lock().unwrap();
        s.pending = s.pending.saturating_sub(1);
    }
}

struct CreatingGuard(Arc<LobbyApp>);
impl Drop for CreatingGuard {
    fn drop(&mut self) {
        let mut s = self.0.state.lock().unwrap();
        s.creating = s.creating.saturating_sub(1);
    }
}

pub fn build_router(
    config: LobbyConfig,
    backend: Arc<dyn LobbyBackend>,
) -> Result<(Router, Arc<LobbyApp>), AdminError> {
    validate_secret(&config.secret)?;
    if config.game_port == 0 || config.address.is_empty() {
        return Err(AdminError::InvalidConfig(
            "Invalid game address or port".to_string(),
        ));
    }

    let leaderboard_file = config
        .state_directory
        .filter(|p| !p.as_os_str().is_empty())
        .map(|d| d.join("leaderboard.json"));

    let mut totals = HashMap::new();
    if let Some(ref file) = leaderboard_file {
        match std::fs::read_to_string(file) {
            Ok(contents) => match parse_leaderboard(&contents) {
                Ok(parsed) => totals = parsed,
                Err(reason) => {
                    let mut rand_bytes = [0u8; 8];
                    rand::thread_rng().fill_bytes(&mut rand_bytes);
                    let suffix = crate::admin::hex_encode(&rand_bytes);
                    let backup = PathBuf::from(format!("{}.corrupt.{suffix}", file.display()));
                    if let Err(e) = std::fs::rename(file, &backup) {
                        eprintln!("Failed to move corrupt leaderboard: {e}");
                    } else {
                        eprintln!(
                            "Corrupt leaderboard moved to {}: {reason}",
                            backup.display()
                        );
                    }
                }
            },
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
            Err(e) => return Err(AdminError::Io(e.to_string())),
        }
    }

    let app = Arc::new(LobbyApp {
        secret: config.secret,
        address: config.address,
        game_port: config.game_port,
        max_codes: config.max_codes,
        rate_limit: config.rate_limit,
        leaderboard_file,
        now: config.now,
        backend,
        state: Mutex::new(LobbyState {
            codes: OrderedMap::default(),
            summaries: OrderedMap::default(),
            sessions: HashMap::new(),
            addresses: HashMap::new(),
            totals,
            pending: 0,
            creating: 0,
            cursor_index: 0,
            lookups: HashMap::new(),
        }),
        status_flight: AsyncMutex::new(None),
    });

    spawn_sweep(Arc::clone(&app), config.sweep_ms);

    let router = Router::new()
        .route("/aimval/lobby/health", any(handle_request))
        .route("/aimval/lobby/rooms", any(handle_request))
        .route("/aimval/lobby/join", any(handle_request))
        .route("/aimval/lobby/party", any(handle_request))
        .fallback(handle_request)
        .with_state(Arc::clone(&app));

    Ok((router, app))
}

fn parse_leaderboard(contents: &str) -> Result<HashMap<String, LeaderTotals>, String> {
    let val: Value = serde_json::from_str(contents).map_err(|e| e.to_string())?;
    let obj = val
        .as_object()
        .ok_or_else(|| "Expected leaderboard totals by name".to_string())?;
    let mut out = HashMap::new();
    for (name, total) in obj {
        let t_obj = total
            .as_object()
            .ok_or_else(|| "Invalid leaderboard counters".to_string())?;
        let get_u64 = |k: &str| -> Result<u64, String> {
            t_obj
                .get(k)
                .and_then(|v| v.as_u64())
                .ok_or_else(|| "Invalid leaderboard counters".to_string())
        };
        out.insert(
            name.clone(),
            LeaderTotals {
                wins: get_u64("wins")?,
                losses: get_u64("losses")?,
                draws: get_u64("draws")?,
            },
        );
    }
    Ok(out)
}

fn spawn_sweep(app: Arc<LobbyApp>, sweep_ms: u64) {
    let weak = Arc::downgrade(&app);
    tokio::spawn(async move {
        let mut interval = tokio::time::interval(Duration::from_millis(sweep_ms.max(1)));
        interval.set_missed_tick_behavior(tokio::time::MissedTickBehavior::Delay);
        interval.tick().await;
        loop {
            interval.tick().await;
            let Some(app) = weak.upgrade() else {
                break;
            };
            let to_probe = {
                let mut s = app.state.lock().unwrap();
                let time = (app.now)();
                s.addresses.retain(|_, b| b.until > time);
                s.summaries.entries.retain(|(_, sum)| sum.until > time);
                s.sessions
                    .retain(|_, sess| sess.until.is_none_or(|u| u > time));

                let mut probes = Vec::new();
                for _ in 0..8 {
                    if s.lookups.len() >= MAX_PENDING {
                        break;
                    }
                    if s.cursor_index >= s.codes.len() {
                        s.cursor_index = 0;
                        break;
                    }
                    let (code, is_party, has_room) = {
                        let (c, e) = &s.codes.entries[s.cursor_index];
                        (c.clone(), e.is_party, e.room.is_some())
                    };
                    if is_party {
                        let len_before = s.codes.len();
                        expire_party_in_state(&mut s, &code, time);
                        if s.codes.len() < len_before {
                            // Element at cursor_index was removed; keep cursor_index.
                            continue;
                        }
                    }
                    s.cursor_index += 1;
                    if s.codes.contains_key(&code) && has_room {
                        probes.push(code);
                    }
                }
                probes
            };

            for code in to_probe {
                let app_clone = Arc::clone(&app);
                tokio::spawn(async move {
                    let _ = check_room(&app_clone, &code).await;
                });
            }
        }
    });
}

fn json_response(status: StatusCode, body: Value) -> Response {
    let bytes = serde_json::to_vec(&body).unwrap_or_else(|_| b"{}".to_vec());
    let mut resp = Response::new(Body::from(bytes));
    *resp.status_mut() = status;
    let headers = resp.headers_mut();
    headers.insert(
        header::CONTENT_TYPE,
        HeaderValue::from_static("application/json"),
    );
    headers.insert(header::CACHE_CONTROL, HeaderValue::from_static("no-store"));
    headers.insert(
        header::X_CONTENT_TYPE_OPTIONS,
        HeaderValue::from_static("nosniff"),
    );
    if status == StatusCode::PAYLOAD_TOO_LARGE {
        headers.insert(header::CONNECTION, HeaderValue::from_static("close"));
    }
    resp
}

fn peer_ip(connect_info: Option<SocketAddr>, headers: &HeaderMap) -> String {
    let peer = connect_info.map(|c| c.ip());
    if let Some(ip) = peer {
        if ip.is_loopback() {
            if let Some(real) = headers.get("x-real-ip").and_then(|v| v.to_str().ok()) {
                if let Ok(parsed) = real.parse::<IpAddr>() {
                    return parsed.to_string();
                }
            }
        }
        return ip.to_string();
    }
    "unknown".to_string()
}

fn rate_allowed(app: &LobbyApp, ip_str: &str, route: &str) -> bool {
    let key = format!("{route}:{ip_str}");
    let time = (app.now)();
    let mut s = app.state.lock().unwrap();
    let max_req = match route {
        "party" => app.rate_limit * 12,
        "health" => app.rate_limit * 4,
        _ => app.rate_limit,
    };
    let expired = s.addresses.get(&key).is_none_or(|b| b.until <= time);
    if expired {
        if s.addresses.len() >= MAX_ADDRESSES && !s.addresses.contains_key(&key) {
            return false;
        }
        s.addresses.insert(
            key.clone(),
            RateBucket {
                until: time + RATE_WINDOW_MS,
                requests: 0,
            },
        );
    }
    let bucket = s.addresses.get_mut(&key).unwrap();
    bucket.requests += 1;
    bucket.requests <= max_req
}

async fn handle_request(State(app): State<Arc<LobbyApp>>, request: Request<Body>) -> Response {
    let method = request.method().clone();
    let path = request.uri().path().to_string();
    let headers = request.headers().clone();
    let connect_info = request
        .extensions()
        .get::<ConnectInfo<SocketAddr>>()
        .map(|c| c.0);

    let party_route = path == "/aimval/lobby/party";
    let health_route = method == Method::GET && path == "/aimval/lobby/health";
    let create_route = path == "/aimval/lobby/rooms";
    let join_route = path == "/aimval/lobby/join";

    let route_bucket = if health_route {
        "health"
    } else if party_route {
        "party"
    } else {
        "room"
    };
    let ip = peer_ip(connect_info, &headers);
    if !rate_allowed(&app, &ip, route_bucket) {
        return json_response(
            StatusCode::TOO_MANY_REQUESTS,
            json!({ "error": "Too many requests" }),
        );
    }

    if health_route {
        return handle_health(&app).await;
    }

    if method != Method::POST || (!create_route && !party_route && !join_route) {
        return json_response(StatusCode::NOT_FOUND, json!({ "error": "Route not found" }));
    }

    {
        let mut s = app.state.lock().unwrap();
        if s.pending >= MAX_PENDING {
            return json_response(
                StatusCode::SERVICE_UNAVAILABLE,
                json!({ "error": "Lobby busy" }),
            );
        }
        s.pending += 1;
    }
    let _pending_guard = PendingGuard(Arc::clone(&app));

    let body = match read_json_object(request).await {
        Ok(obj) => obj,
        Err(err) => return json_response(err.status, json!({ "error": err.message })),
    };

    let result = if party_route {
        handle_party(&app, body).await
    } else if create_route {
        handle_create_room(&app, body).await
    } else {
        handle_join(&app, body).await
    };

    match result {
        Ok((status, val)) => json_response(status, val),
        Err(err) => json_response(err.status, json!({ "error": err.message })),
    }
}

async fn handle_health(app: &LobbyApp) -> Response {
    let mut rx_opt = None;
    let tx_opt = {
        let mut flight = app.status_flight.lock().await;
        if let Some(rx) = flight.as_ref() {
            rx_opt = Some(rx.clone());
            None
        } else {
            let (tx, rx) = watch::channel(None);
            *flight = Some(rx);
            Some(tx)
        }
    };

    let result = if let Some(mut rx) = rx_opt {
        loop {
            if let Some(val) = rx.borrow().clone() {
                break val;
            }
            if rx.changed().await.is_err() {
                break Err(AdminError::Timeout);
            }
        }
    } else {
        let tx = tx_opt.unwrap();
        let res = app.backend.query_status().await;
        {
            let mut flight = app.status_flight.lock().await;
            *flight = None;
        }
        let _ = tx.send(Some(res.clone()));
        res
    };

    match result {
        Ok(status) => {
            let game_udp_version = status
                .get("gameUdpVersion")
                .and_then(|v| v.as_str())
                .map(|s| Value::String(s.to_string()))
                .unwrap_or(Value::Null);
            let admin_protocol_version = status
                .get("adminProtocolVersion")
                .and_then(|v| v.as_str())
                .filter(|&s| s == ADMIN_PROTOCOL_VERSION)
                .map(|s| Value::String(s.to_string()))
                .unwrap_or(Value::Null);
            json_response(
                StatusCode::OK,
                json!({
                    "ok": true,
                    "lobbyApiVersion": LOBBY_API_VERSION,
                    "gameUdpVersion": game_udp_version,
                    "adminProtocolVersion": admin_protocol_version
                }),
            )
        }
        Err(_) => json_response(
            StatusCode::SERVICE_UNAVAILABLE,
            json!({
                "ok": false,
                "lobbyApiVersion": LOBBY_API_VERSION,
                "gameUdpVersion": Value::Null,
                "adminProtocolVersion": Value::Null,
                "error": "Game server unavailable"
            }),
        ),
    }
}

async fn read_json_object(request: Request<Body>) -> Result<Map<String, Value>, RequestError> {
    if let Some(len) = request
        .headers()
        .get(header::CONTENT_LENGTH)
        .and_then(|v| v.to_str().ok())
        .and_then(|s| s.parse::<usize>().ok())
    {
        if len > BODY_LIMIT {
            return Err(RequestError::new(
                StatusCode::PAYLOAD_TOO_LARGE,
                "Request too large",
            ));
        }
    }
    let bytes = to_bytes(request.into_body(), BODY_LIMIT)
        .await
        .map_err(|_| RequestError::new(StatusCode::PAYLOAD_TOO_LARGE, "Request too large"))?;
    if let Ok(Value::Object(map)) = serde_json::from_slice::<Value>(&bytes) {
        return Ok(map);
    }
    Err(RequestError::new(
        StatusCode::BAD_REQUEST,
        "Expected a JSON object",
    ))
}

fn next_code(s: &LobbyState) -> String {
    let mut rng = rand::thread_rng();
    loop {
        let code: String = (0..6)
            .map(|_| ALPHABET[rng.gen_range(0..ALPHABET.len())] as char)
            .collect();
        if !s.codes.contains_key(&code) && !s.summaries.contains_key(&code) {
            return code;
        }
    }
}

fn parse_room_code(body: &Map<String, Value>) -> Result<String, RequestError> {
    let raw = body
        .get("code")
        .and_then(|v| v.as_str())
        .ok_or_else(|| RequestError::new(StatusCode::BAD_REQUEST, "Invalid room code"))?;
    let trimmed = raw.trim();
    let code_str = if trimmed.len() == "aimval://join/".len() + 6
        && trimmed[..14].eq_ignore_ascii_case("aimval://join/")
    {
        &trimmed[14..]
    } else {
        raw
    };
    if code_str.len() != 6
        || !code_str
            .bytes()
            .all(|b| ALPHABET.contains(&b.to_ascii_uppercase()))
    {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid room code",
        ));
    }
    Ok(code_str.to_ascii_uppercase())
}

fn valid_color(value: Option<&Value>) -> Result<u8, RequestError> {
    match value {
        None => Ok(0),
        Some(v) => {
            if let Some(n) = v.as_u64() {
                if n <= 7 {
                    return Ok(n as u8);
                }
            }
            Err(RequestError::new(
                StatusCode::BAD_REQUEST,
                "Invalid player color",
            ))
        }
    }
}

fn valid_seconds(
    value: Option<&Value>,
    maximum: f64,
    name: &str,
) -> Result<Option<f64>, RequestError> {
    match value {
        None | Some(Value::Null) => Ok(None),
        Some(Value::Number(n)) => {
            if let Some(f) = n.as_f64() {
                if f.is_finite() && f >= 0.0 && f <= maximum {
                    return Ok(Some((f * 10.0).round() / 10.0));
                }
            }
            Err(RequestError::new(
                StatusCode::BAD_REQUEST,
                format!("Invalid {name}"),
            ))
        }
        Some(_) => Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            format!("Invalid {name}"),
        )),
    }
}

fn admin_err_to_request(err: AdminError) -> RequestError {
    match err {
        AdminError::NoPlayableScenes => RequestError::new(
            StatusCode::SERVICE_UNAVAILABLE,
            "No playable scenes on this map",
        ),
        AdminError::RoomLimit => RequestError::new(
            StatusCode::SERVICE_UNAVAILABLE,
            "Room unavailable. Check map, loadout and room capacity.",
        ),
        _ => RequestError::new(StatusCode::BAD_GATEWAY, "Game server unavailable"),
    }
}

fn retain_summary(s: &mut LobbyState, code: &str, entry: &RoomEntry, max_codes: usize, time: u64) {
    let Some(ref summary) = entry.summary else {
        return;
    };
    if s.summaries.contains_key(code) {
        return;
    }
    if s.summaries.len() >= max_codes {
        s.summaries.pop_first();
    }
    s.summaries.insert(
        code.to_string(),
        ClosedSummary {
            tickets: summary.tickets.clone(),
            map_generation: summary.map_generation,
            seats: summary.results.clone(),
            until: time + SUMMARY_RETENTION_MS,
        },
    );
}

fn expire_party_in_state(s: &mut LobbyState, code: &str, time: u64) {
    let Some(entry) = s.codes.get_mut(code) else {
        return;
    };
    if !entry.is_party || entry.room.is_some() {
        return;
    }
    let before = entry.players.len();
    entry.players.entries.retain(|(_, p)| p.until > time);
    let after = entry.players.len();
    if after == 0 {
        let entry_clone = entry.clone();
        retain_summary(s, code, &entry_clone, usize::MAX, time);
        s.codes.remove(code);
        return;
    }
    if before != after {
        let has_host = entry
            .host_ticket
            .as_ref()
            .is_some_and(|h| entry.players.contains_key(h));
        if !has_host {
            entry.host_ticket = entry.players.first_key().cloned();
        }
        bump_revision(entry);
    }
}

fn expire_party_with_max(s: &mut LobbyState, code: &str, max_codes: usize, time: u64) {
    let Some(entry) = s.codes.get_mut(code) else {
        return;
    };
    if !entry.is_party || entry.room.is_some() {
        return;
    }
    let before = entry.players.len();
    entry.players.entries.retain(|(_, p)| p.until > time);
    let after = entry.players.len();
    if after == 0 {
        let entry_clone = entry.clone();
        retain_summary(s, code, &entry_clone, max_codes, time);
        s.codes.remove(code);
        return;
    }
    if before != after {
        let has_host = entry
            .host_ticket
            .as_ref()
            .is_some_and(|h| entry.players.contains_key(h));
        if !has_host {
            entry.host_ticket = entry.players.first_key().cloned();
        }
        bump_revision(entry);
    }
}

fn add_player(entry: &mut RoomEntry, name: String, color: u8, time: u64) -> String {
    let mut bytes = [0u8; 16];
    rand::thread_rng().fill_bytes(&mut bytes);
    let ticket = crate::admin::hex_encode(&bytes);
    entry.players.insert(
        ticket.clone(),
        Player {
            name,
            color,
            ready: false,
            until: time + SEAT_LEASE_MS,
        },
    );
    ticket
}

fn bump_revision(entry: &mut RoomEntry) {
    entry.revision += 1;
    for (_, p) in &mut entry.players.entries {
        p.ready = false;
    }
}

fn check_revision(body: &Map<String, Value>, entry: &RoomEntry) -> Result<(), RequestError> {
    let rev = body.get("revision").and_then(|v| v.as_u64());
    if rev != Some(entry.revision) {
        return Err(RequestError::new(
            StatusCode::CONFLICT,
            "Lobby settings changed. Ready again.",
        ));
    }
    Ok(())
}

fn party_summary_json(entry: &RoomEntry, ticket: &str) -> Option<Value> {
    let summary = entry.summary.as_ref()?;
    let seat = summary.tickets.iter().position(|t| t == ticket)?;
    let results = summary.results.get(seat)?;
    Some(json!({
        "mapGeneration": summary.map_generation,
        "results": results
    }))
}

fn party_state_json(code: &str, entry: &RoomEntry, ticket: &str) -> Value {
    let info = map_info(&entry.map).unwrap_or_else(|| crate::catalog::MapInfo {
        id: entry.map.clone(),
        name: entry.map.clone(),
        image: None,
    });
    let players: Vec<Value> = entry
        .players
        .entries
        .iter()
        .map(|(seat, p)| {
            json!({
                "name": p.name,
                "color": p.color,
                "ready": p.ready,
                "you": seat == ticket
            })
        })
        .collect();
    let mut obj = Map::new();
    obj.insert("code".into(), json!(code));
    obj.insert("ticket".into(), json!(ticket));
    obj.insert("map".into(), json!(info.id));
    obj.insert("mapName".into(), json!(info.name));
    obj.insert("mapImage".into(), json!(info.image));
    obj.insert("weapon".into(), json!(entry.weapon));
    obj.insert("scenes".into(), json!(entry.scenes));
    obj.insert("freezeSeconds".into(), json!(entry.freeze_seconds));
    obj.insert("timeLimitSeconds".into(), json!(entry.time_limit_seconds));
    obj.insert("bot".into(), json!(entry.bot));
    obj.insert("revision".into(), json!(entry.revision));
    obj.insert("started".into(), json!(entry.room.is_some()));
    obj.insert(
        "host".into(),
        json!(entry.host_ticket.as_deref() == Some(ticket)),
    );
    obj.insert("players".into(), Value::Array(players));
    if let Some(summary) = party_summary_json(entry, ticket) {
        obj.insert("summary".into(), summary);
    }
    Value::Object(obj)
}

fn closed_party_json(s: &LobbyState, code: &str, ticket: Option<&str>, time: u64) -> Value {
    let Some(summary) = s.summaries.get(&code.to_string()) else {
        return json!({ "closed": true });
    };
    if summary.until <= time {
        return json!({ "closed": true });
    }
    let Some(t) = ticket else {
        return json!({ "closed": true });
    };
    let Some(seat) = summary.tickets.iter().position(|x| x == t) else {
        return json!({ "closed": true });
    };
    let Some(results) = summary.seats.get(seat) else {
        return json!({ "closed": true });
    };
    json!({
        "closed": true,
        "mapGeneration": summary.map_generation,
        "results": results
    })
}

fn update_room_in_state(
    app: &LobbyApp,
    s: &mut LobbyState,
    code: &str,
    report: &SessionReport,
    room: &str,
    time: u64,
) -> bool {
    let Some(entry) = s.codes.get(&code.to_string()) else {
        return false;
    };
    if entry.room.as_deref() != Some(room) {
        return entry.room.is_some();
    }

    if let Some(session) = s.sessions.get_mut(room) {
        session.report = Some(report.clone());
        if !report.active {
            session.until = Some(time + SUMMARY_RETENTION_MS);
        }
    }

    let entry = s.codes.get_mut(&code.to_string()).unwrap();
    if entry.is_party && report.map_generation != 0 && entry.players.len() == 2 {
        let mut next = s.totals.clone();
        let mut counted_vec = Vec::with_capacity(2);
        let mut changed = false;
        for (index, (_, player)) in entry.players.entries.iter().enumerate() {
            let prev = entry
                .counted
                .as_ref()
                .map(|c| c[index].clone())
                .unwrap_or_default();
            let mut total = next.get(&player.name).cloned().unwrap_or_default();
            let r_seat = &report.seats[index];
            let seat = SeatReport {
                wins: prev.wins.max(r_seat.wins),
                losses: prev.losses.max(r_seat.losses),
                draws: prev.draws.max(r_seat.draws),
            };
            if seat != prev {
                changed = true;
            }
            total.wins += u64::from(seat.wins - prev.wins);
            total.losses += u64::from(seat.losses - prev.losses);
            total.draws += u64::from(seat.draws - prev.draws);
            if total.wins + total.losses + total.draws > 0 {
                next.insert(player.name.clone(), total);
            }
            counted_vec.push(seat);
        }
        if changed {
            if let Some(ref file) = app.leaderboard_file {
                let tmp = PathBuf::from(format!("{}.tmp", file.display()));
                if let Ok(json_str) = serde_json::to_string(&next) {
                    if write_private_file(&tmp, json_str.as_bytes()).is_ok() {
                        let _ = std::fs::rename(&tmp, file);
                    }
                }
            }
            s.totals = next;
            entry.counted = Some([counted_vec[0].clone(), counted_vec[1].clone()]);
        }
    }

    if report.active {
        entry.report = Some(report.clone());
        return true;
    }

    if entry.is_party {
        let final_report = if !report.seats.is_empty() {
            report.clone()
        } else {
            entry.report.clone().unwrap_or_else(|| report.clone())
        };
        entry.summary = Some(PartySummary {
            map_generation: final_report.map_generation,
            tickets: entry
                .players
                .entries
                .iter()
                .map(|(t, _)| t.clone())
                .collect(),
            results: final_report.seats.to_vec(),
        });
        entry.last_room = Some(room.to_string());
        entry.room = None;
        entry.report = None;
        entry.counted = None;
        entry.revision += 1;
        for (_, p) in &mut entry.players.entries {
            p.ready = false;
            p.until = time + SEAT_LEASE_MS;
        }
        return !entry.players.is_empty();
    }

    let tickets: Vec<String> = entry
        .players
        .entries
        .iter()
        .map(|(t, _)| t.clone())
        .collect();
    let final_report = if report.map_generation != 0 {
        report.clone()
    } else {
        entry.report.clone().unwrap_or_else(|| report.clone())
    };
    if s.summaries.len() >= app.max_codes {
        s.summaries.pop_first();
    }
    s.summaries.insert(
        code.to_string(),
        ClosedSummary {
            tickets,
            map_generation: final_report.map_generation,
            seats: final_report.seats.to_vec(),
            until: time + SUMMARY_RETENTION_MS,
        },
    );
    s.codes.remove(&code.to_string());
    false
}

fn write_private_file(path: &std::path::Path, bytes: &[u8]) -> std::io::Result<()> {
    #[cfg(unix)]
    {
        use std::io::Write;
        use std::os::unix::fs::OpenOptionsExt;
        let mut f = std::fs::OpenOptions::new()
            .write(true)
            .create(true)
            .truncate(true)
            .mode(0o600)
            .open(path)?;
        f.write_all(bytes)?;
        return Ok(());
    }
    #[cfg(not(unix))]
    {
        std::fs::write(path, bytes)
    }
}

async fn check_room(app: &LobbyApp, code: &str) -> Result<bool, AdminError> {
    let (room, rx_opt, tx_opt) = {
        let mut s = app.state.lock().unwrap();
        let Some(entry) = s.codes.get(&code.to_string()) else {
            return Ok(false);
        };
        let Some(ref room) = entry.room else {
            return Ok(false);
        };
        let room = room.clone();
        if let Some(rx) = s.lookups.get(&room) {
            (room, Some(rx.clone()), None)
        } else {
            let (tx, rx) = watch::channel(None);
            s.lookups.insert(room.clone(), rx);
            (room, None, Some(tx))
        }
    };

    if let Some(mut rx) = rx_opt {
        loop {
            if let Some(res) = rx.borrow().clone() {
                return res;
            }
            if rx.changed().await.is_err() {
                return Err(AdminError::Timeout);
            }
        }
    }

    let tx = tx_opt.unwrap();
    let status_res = app.backend.status(&room).await;
    let final_res = {
        let mut s = app.state.lock().unwrap();
        s.lookups.remove(&room);
        match status_res {
            Ok(report) => {
                let time = (app.now)();
                Ok(update_room_in_state(
                    app, &mut s, code, &report, &room, time,
                ))
            }
            Err(e) => Err(e),
        }
    };
    let _ = tx.send(Some(final_res.clone()));
    final_res
}

async fn handle_create_room(
    app: &Arc<LobbyApp>,
    body: Map<String, Value>,
) -> Result<(StatusCode, Value), RequestError> {
    let map = body
        .get("map")
        .and_then(|v| v.as_str())
        .and_then(map_info)
        .filter(|m| m.id != "random");
    let mode = body.get("mode").and_then(|v| v.as_str());
    let (Some(map), Some(mode)) = (map, mode) else {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid map or mode",
        ));
    };
    if !matches!(mode, "pvp" | "duel" | "duels") {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid map or mode",
        ));
    }

    {
        let s = app.state.lock().unwrap();
        if s.codes.len() + s.creating >= app.max_codes {
            return Err(RequestError::new(
                StatusCode::SERVICE_UNAVAILABLE,
                "Lobby room limit reached",
            ));
        }
    }

    let bot =
        match body.get("bot") {
            None => None,
            Some(v) => Some(v.as_str().ok_or_else(|| {
                RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel bot rank")
            })?),
        };
    if !valid_room_bot(mode, bot) {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid duel bot rank",
        ));
    }

    let weapon_raw = match body.get("weapon") {
        None => None,
        Some(v) => Some(
            v.as_str()
                .ok_or_else(|| RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel weapon"))?,
        ),
    };
    if !valid_room_weapon(mode, weapon_raw) {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid duel weapon",
        ));
    }

    let scenes = match body.get("scenes") {
        None => None,
        Some(v) => {
            let n = v
                .as_u64()
                .and_then(|x| u32::try_from(x).ok())
                .ok_or_else(|| {
                    RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel scene count")
                })?;
            Some(n)
        }
    };
    if !valid_room_scenes(mode, scenes) {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid duel scene count",
        ));
    }

    let resolved_weapon: Option<String> = if mode == "duels" {
        if let Some(w) = weapon_raw {
            if let Some(tier) = w.strip_prefix("random-") {
                Some(random_weapon_id(tier).ok_or_else(|| {
                    RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel weapon")
                })?)
            } else {
                Some(w.to_string())
            }
        } else {
            None
        }
    } else {
        weapon_raw.map(|s| s.to_string())
    };

    {
        let mut s = app.state.lock().unwrap();
        s.creating += 1;
    }
    let _creating_guard = CreatingGuard(Arc::clone(app));

    let room = app
        .backend
        .create_room(CreateRoomParams {
            map: &map.id,
            mode,
            bot,
            weapon: resolved_weapon.as_deref(),
            scenes,
            seats: None,
            solo_seat: None,
            freeze_seconds: None,
            time_limit_seconds: None,
        })
        .await
        .map_err(admin_err_to_request)?;

    let mut s = app.state.lock().unwrap();
    let code = next_code(&s);
    s.codes.insert(
        code.clone(),
        RoomEntry {
            is_party: false,
            room: Some(room),
            last_room: None,
            map: map.id,
            room_map: None,
            mode: mode.to_string(),
            weapon: resolved_weapon.unwrap_or_else(|| "vandal".to_string()),
            room_weapon: None,
            scenes: 0,
            freeze_seconds: None,
            time_limit_seconds: None,
            bot: bot.map(|b| b.to_string()),
            players: OrderedMap::default(),
            revision: 0,
            host_ticket: None,
            launching: false,
            report: None,
            summary: None,
            counted: None,
        },
    );
    Ok((StatusCode::CREATED, json!({ "code": code })))
}

async fn handle_join(
    app: &LobbyApp,
    body: Map<String, Value>,
) -> Result<(StatusCode, Value), RequestError> {
    let code = parse_room_code(&body)?;
    let ticket = body.get("ticket").and_then(|v| v.as_str());
    {
        let s = app.state.lock().unwrap();
        if let Some(entry) = s.codes.get(&code) {
            if entry.is_party
                && (!ticket.is_some_and(|t| entry.players.contains_key(&t.to_string()))
                    || entry.room.is_none())
            {
                return Err(RequestError::new(
                    StatusCode::CONFLICT,
                    "Join the duel lobby and ready up first",
                ));
            }
        }
    }

    let ok = check_room(app, &code).await.map_err(admin_err_to_request)?;
    if !ok {
        return Err(RequestError::new(
            StatusCode::NOT_FOUND,
            "Room closed or code unknown",
        ));
    }

    let s = app.state.lock().unwrap();
    let entry = s
        .codes
        .get(&code)
        .ok_or_else(|| RequestError::new(StatusCode::NOT_FOUND, "Room closed or code unknown"))?;
    let room = entry
        .room
        .as_deref()
        .ok_or_else(|| RequestError::new(StatusCode::NOT_FOUND, "Room closed or code unknown"))?;

    let map = entry.room_map.as_deref().unwrap_or(&entry.map);
    let weapon = entry.room_weapon.as_deref().unwrap_or(&entry.weapon);
    let describe = body.get("describe").and_then(|v| v.as_bool()) == Some(true);

    let mut out = Map::new();
    out.insert("address".into(), json!(app.address));
    out.insert("port".into(), json!(app.game_port));
    out.insert("map".into(), json!(map));
    out.insert("mode".into(), json!(entry.mode));
    out.insert("weapon".into(), json!(weapon));
    if let Some(ref bot) = entry.bot {
        out.insert("bot".into(), json!(bot));
    }
    if !describe {
        let seat = if entry.is_party { ticket } else { None };
        let token = issue_room_token(&app.secret, room, 30, seat)
            .map_err(|e| RequestError::new(StatusCode::BAD_GATEWAY, e.to_string()))?;
        out.insert("token".into(), json!(token));
    }
    Ok((StatusCode::OK, Value::Object(out)))
}

async fn handle_party(
    app: &LobbyApp,
    body: Map<String, Value>,
) -> Result<(StatusCode, Value), RequestError> {
    let op = body.get("op").and_then(|v| v.as_str()).unwrap_or("");
    if matches!(op, "finish" | "reconnect" | "results") {
        let val = session_action(app, &body, op).await?;
        return Ok((StatusCode::OK, val));
    }

    if op == "list" {
        let mut s = app.state.lock().unwrap();
        let time = (app.now)();
        let mut rooms = Vec::new();
        let codes_snapshot: Vec<String> = s.codes.entries.iter().map(|(c, _)| c.clone()).collect();
        for code in codes_snapshot {
            let skip = {
                let entry = s.codes.get(&code).unwrap();
                !entry.is_party || entry.room.is_some() || entry.launching || entry.bot.is_some()
            };
            if skip {
                continue;
            }
            expire_party_with_max(&mut s, &code, app.max_codes, time);
            if let Some(entry) = s.codes.get(&code) {
                if entry.players.len() == 1 {
                    let info = map_info(&entry.map).unwrap_or_else(|| crate::catalog::MapInfo {
                        id: entry.map.clone(),
                        name: entry.map.clone(),
                        image: None,
                    });
                    rooms.push(json!({
                        "code": code,
                        "map": info.id,
                        "name": info.name,
                        "image": info.image,
                        "weapon": entry.weapon,
                        "count": 1
                    }));
                }
            }
            if rooms.len() == 32 {
                break;
            }
        }
        let mut leaders: Vec<(&String, &LeaderTotals)> = s.totals.iter().collect();
        leaders.sort_by(|(a_name, a), (b_name, b)| {
            b.wins
                .cmp(&a.wins)
                .then_with(|| a.losses.cmp(&b.losses))
                .then_with(|| a_name.cmp(b_name))
        });
        let leaderboard: Vec<Value> = leaders
            .into_iter()
            .take(10)
            .map(|(name, t)| {
                let total = (t.wins + t.losses + t.draws) as f64;
                json!({
                    "name": name,
                    "wins": t.wins,
                    "losses": t.losses,
                    "winRate": t.wins as f64 / total
                })
            })
            .collect();
        return Ok((
            StatusCode::OK,
            json!({ "rooms": rooms, "leaderboard": leaderboard }),
        ));
    }

    let name = body
        .get("name")
        .and_then(|v| v.as_str())
        .map(|s| s.trim())
        .unwrap_or("");
    if matches!(op, "host" | "join" | "update")
        && (name.is_empty()
            || name.chars().count() > 24
            || name
                .chars()
                .any(|c| c.is_control() || c == '\u{2028}' || c == '\u{2029}'))
    {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Enter a display name of 1 to 24 characters",
        ));
    }

    if op == "host" {
        let map = body
            .get("map")
            .and_then(|v| v.as_str())
            .and_then(map_info)
            .ok_or_else(|| RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel map"))?;
        let weapon = match body.get("weapon") {
            None => "vandal".to_string(),
            Some(v) => {
                v.as_str()
                    .and_then(weapon_info)
                    .ok_or_else(|| {
                        RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel weapon")
                    })?
                    .id
            }
        };
        let scenes =
            match body.get("scenes") {
                None => None,
                Some(v) => Some(v.as_u64().and_then(|x| u32::try_from(x).ok()).ok_or_else(
                    || RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel scene count"),
                )?),
            };
        if !valid_room_scenes("duels", scenes) {
            return Err(RequestError::new(
                StatusCode::BAD_REQUEST,
                "Invalid duel scene count",
            ));
        }
        let bot = match body.get("bot") {
            None | Some(Value::Null) => None,
            Some(v) => Some(
                v.as_str()
                    .ok_or_else(|| {
                        RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel bot rank")
                    })?
                    .to_string(),
            ),
        };
        if !valid_room_bot("duels", bot.as_deref()) {
            return Err(RequestError::new(
                StatusCode::BAD_REQUEST,
                "Invalid duel bot rank",
            ));
        }
        let freeze_seconds = valid_seconds(body.get("freezeSeconds"), 60.0, "freeze override")?;
        let time_limit_seconds = valid_seconds(body.get("timeLimitSeconds"), 600.0, "time limit")?;
        let color = valid_color(body.get("color"))?;

        let mut s = app.state.lock().unwrap();
        if s.codes.len() + s.creating >= app.max_codes {
            return Err(RequestError::new(
                StatusCode::SERVICE_UNAVAILABLE,
                "Lobby room limit reached",
            ));
        }
        let time = (app.now)();
        let code = next_code(&s);
        let mut entry = RoomEntry {
            is_party: true,
            room: None,
            last_room: None,
            map: map.id,
            room_map: None,
            mode: "duels".to_string(),
            weapon,
            room_weapon: None,
            scenes: scenes.unwrap_or(0),
            freeze_seconds,
            time_limit_seconds,
            bot,
            players: OrderedMap::default(),
            revision: 0,
            host_ticket: None,
            launching: false,
            report: None,
            summary: None,
            counted: None,
        };
        let ticket = add_player(&mut entry, name.to_string(), color, time);
        entry.host_ticket = Some(ticket.clone());
        let state_json = party_state_json(&code, &entry, &ticket);
        s.codes.insert(code, entry);
        return Ok((StatusCode::OK, state_json));
    }

    let code = parse_room_code(&body)?;
    let ticket_opt = body
        .get("ticket")
        .and_then(|v| v.as_str())
        .map(|s| s.to_string());

    enum PartyStep {
        Done(Value),
        EndLeaveRoom(String, String),
        CheckRoom(String),
        UpdateAndLaunch(String),
    }

    let step = {
        let mut s = app.state.lock().unwrap();
        let time = (app.now)();
        if s.codes.get(&code).is_some_and(|e| e.is_party) {
            expire_party_with_max(&mut s, &code, app.max_codes, time);
        }
        if !s.codes.contains_key(&code) {
            if op == "poll" {
                return Ok((
                    StatusCode::OK,
                    closed_party_json(&s, &code, ticket_opt.as_deref(), time),
                ));
            }
            if op == "leave" {
                let summary = closed_party_json(&s, &code, ticket_opt.as_deref(), time);
                if summary.get("results").is_some() {
                    let mut obj = summary.as_object().unwrap().clone();
                    obj.insert("ok".into(), json!(true));
                    return Ok((StatusCode::OK, Value::Object(obj)));
                }
            }
            return Err(RequestError::new(
                StatusCode::NOT_FOUND,
                "Room closed or code unknown",
            ));
        }

        let entry = s.codes.get_mut(&code).unwrap();
        if !entry.is_party && op == "join" {
            return Ok((StatusCode::OK, json!({ "legacy": true, "code": code })));
        }
        if op == "join" {
            if entry.bot.is_some()
                || entry.players.len() >= 2
                || entry.room.is_some()
                || entry.launching
            {
                return Err(RequestError::new(
                    StatusCode::CONFLICT,
                    "Duel lobby is full or has started",
                ));
            }
            let color = valid_color(body.get("color"))?;
            let ticket = add_player(entry, name.to_string(), color, time);
            bump_revision(entry);
            return Ok((StatusCode::OK, party_state_json(&code, entry, &ticket)));
        }

        let Some(ticket) = ticket_opt else {
            if op == "poll" {
                return Ok((StatusCode::OK, json!({ "closed": true })));
            }
            return Err(RequestError::new(
                StatusCode::NOT_FOUND,
                "Duel lobby seat expired",
            ));
        };
        if !entry.players.contains_key(&ticket) {
            if op == "poll" {
                return Ok((StatusCode::OK, json!({ "closed": true })));
            }
            return Err(RequestError::new(
                StatusCode::NOT_FOUND,
                "Duel lobby seat expired",
            ));
        }

        if op == "leave" {
            if entry.launching {
                return Err(RequestError::new(StatusCode::CONFLICT, "Duel is starting"));
            }
            if let Some(room) = entry.room.clone() {
                PartyStep::EndLeaveRoom(ticket, room)
            } else {
                let summary = party_summary_json(entry, &ticket);
                entry.players.remove(&ticket);
                if entry.host_ticket.as_deref() == Some(&ticket) {
                    entry.host_ticket = entry.players.first_key().cloned();
                }
                bump_revision(entry);
                expire_party_with_max(&mut s, &code, app.max_codes, time);
                if let Some(sum) = summary {
                    let mut obj = sum.as_object().cloned().unwrap_or_default();
                    obj.insert("ok".into(), json!(true));
                    obj.insert("closed".into(), json!(true));
                    PartyStep::Done(Value::Object(obj))
                } else {
                    PartyStep::Done(json!({ "ok": true }))
                }
            }
        } else if op == "settings" {
            if entry.host_ticket.as_deref() != Some(&ticket) {
                return Err(RequestError::new(
                    StatusCode::FORBIDDEN,
                    "Only the host can change the lobby",
                ));
            }
            if entry.room.is_some() || entry.launching {
                return Err(RequestError::new(
                    StatusCode::CONFLICT,
                    "Duel is starting or in a session",
                ));
            }
            check_revision(&body, entry)?;
            let mut changed = false;
            let mut next_map = entry.map.clone();
            let mut next_weapon = entry.weapon.clone();
            let mut next_scenes = entry.scenes;
            let mut next_freeze = entry.freeze_seconds;
            let mut next_time_limit = entry.time_limit_seconds;
            let mut next_bot = entry.bot.clone();

            if let Some(v) = body.get("map") {
                let info = v.as_str().and_then(map_info).ok_or_else(|| {
                    RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel map")
                })?;
                if info.id != next_map {
                    changed = true;
                }
                next_map = info.id;
            }
            if let Some(v) = body.get("weapon") {
                let info = v.as_str().and_then(weapon_info).ok_or_else(|| {
                    RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel weapon")
                })?;
                if info.id != next_weapon {
                    changed = true;
                }
                next_weapon = info.id;
            }
            if let Some(v) = body.get("scenes") {
                let sc = v
                    .as_u64()
                    .and_then(|x| u32::try_from(x).ok())
                    .ok_or_else(|| {
                        RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel scene count")
                    })?;
                if !valid_room_scenes("duels", Some(sc)) {
                    return Err(RequestError::new(
                        StatusCode::BAD_REQUEST,
                        "Invalid duel scene count",
                    ));
                }
                if sc != next_scenes {
                    changed = true;
                }
                next_scenes = sc;
            }
            if body.contains_key("freezeSeconds") {
                let val = valid_seconds(body.get("freezeSeconds"), 60.0, "freeze override")?;
                if val != next_freeze {
                    changed = true;
                }
                next_freeze = val;
            }
            if body.contains_key("timeLimitSeconds") {
                let val = valid_seconds(body.get("timeLimitSeconds"), 600.0, "time limit")?;
                if val != next_time_limit {
                    changed = true;
                }
                next_time_limit = val;
            }
            if body.contains_key("bot") {
                let val = match body.get("bot") {
                    None | Some(Value::Null) => None,
                    Some(v) => Some(
                        v.as_str()
                            .ok_or_else(|| {
                                RequestError::new(StatusCode::BAD_REQUEST, "Invalid duel bot rank")
                            })?
                            .to_string(),
                    ),
                };
                if !valid_room_bot("duels", val.as_deref()) {
                    return Err(RequestError::new(
                        StatusCode::BAD_REQUEST,
                        "Invalid duel bot rank",
                    ));
                }
                if val.is_some() && entry.players.len() > 1 {
                    return Err(RequestError::new(
                        StatusCode::BAD_REQUEST,
                        "Solo bot rank needs an empty lobby",
                    ));
                }
                if val != next_bot {
                    changed = true;
                }
                next_bot = val;
            }

            if changed {
                entry.map = next_map;
                entry.weapon = next_weapon;
                entry.scenes = next_scenes;
                entry.freeze_seconds = next_freeze;
                entry.time_limit_seconds = next_time_limit;
                entry.bot = next_bot;
                entry.summary = None;
                bump_revision(entry);
            }
            PartyStep::Done(party_state_json(&code, entry, &ticket))
        } else if op == "kick" {
            if entry.host_ticket.as_deref() != Some(&ticket) {
                return Err(RequestError::new(
                    StatusCode::FORBIDDEN,
                    "Only the host can change the lobby",
                ));
            }
            if entry.room.is_some() || entry.launching {
                return Err(RequestError::new(
                    StatusCode::CONFLICT,
                    "Duel is starting or in a session",
                ));
            }
            check_revision(&body, entry)?;
            let mut target: Option<String> = None;
            if let Some(seat_idx) = body.get("seat").and_then(|v| v.as_u64()) {
                if let Some((t, _)) = entry.players.entries.get(seat_idx as usize) {
                    target = Some(t.clone());
                }
            }
            if let Some(target_name) = body.get("target").and_then(|v| v.as_str()) {
                target = entry
                    .players
                    .entries
                    .iter()
                    .find(|(_, p)| p.name == target_name)
                    .map(|(t, _)| t.clone());
            }
            let Some(target_ticket) = target else {
                return Err(RequestError::new(
                    StatusCode::BAD_REQUEST,
                    "Invalid kick target",
                ));
            };
            if target_ticket == ticket || !entry.players.contains_key(&target_ticket) {
                return Err(RequestError::new(
                    StatusCode::BAD_REQUEST,
                    "Invalid kick target",
                ));
            }
            entry.players.remove(&target_ticket);
            entry.summary = None;
            bump_revision(entry);
            PartyStep::Done(party_state_json(&code, entry, &ticket))
        } else {
            if op != "poll" && op != "update" {
                return Err(RequestError::new(
                    StatusCode::BAD_REQUEST,
                    "Invalid lobby action",
                ));
            }

            if op == "update" {
                check_revision(&body, entry)?;
            }

            if entry.room.is_some() {
                PartyStep::CheckRoom(ticket)
            } else {
                if let Some(p) = entry.players.get_mut(&ticket) {
                    p.until = time + SEAT_LEASE_MS;
                }
                if op == "update" && !entry.launching && entry.room.is_none() {
                    let ready = body.get("ready").and_then(|v| v.as_bool()).ok_or_else(|| {
                        RequestError::new(StatusCode::BAD_REQUEST, "Invalid ready state")
                    })?;
                    let current_color = entry.players.get(&ticket).unwrap().color;
                    let color = match body.get("color") {
                        None => current_color,
                        Some(v) => valid_color(Some(v))?,
                    };
                    let player = entry.players.get_mut(&ticket).unwrap();
                    player.name = name.to_string();
                    player.color = color;
                    player.ready = ready;
                    PartyStep::UpdateAndLaunch(ticket)
                } else {
                    PartyStep::Done(party_state_json(&code, entry, &ticket))
                }
            }
        }
    };

    match step {
        PartyStep::Done(val) => Ok((StatusCode::OK, val)),
        PartyStep::EndLeaveRoom(ticket, room) => {
            let report = app.backend.end(&room).await.map_err(admin_err_to_request)?;
            let mut s = app.state.lock().unwrap();
            let time = (app.now)();
            update_room_in_state(app, &mut s, &code, &report, &room, time);
            let summary = s
                .codes
                .get(&code)
                .and_then(|e| party_summary_json(e, &ticket));
            if let Some(entry) = s.codes.get_mut(&code) {
                entry.players.remove(&ticket);
                if entry.host_ticket.as_deref() == Some(&ticket) {
                    entry.host_ticket = entry.players.first_key().cloned();
                }
                bump_revision(entry);
                expire_party_with_max(&mut s, &code, app.max_codes, time);
            }
            let base = summary.unwrap_or_else(|| closed_party_json(&s, &code, Some(&ticket), time));
            let mut obj = base.as_object().cloned().unwrap_or_default();
            obj.insert("ok".into(), json!(true));
            obj.insert("closed".into(), json!(true));
            Ok((StatusCode::OK, Value::Object(obj)))
        }
        PartyStep::CheckRoom(ticket) => {
            let active = check_room(app, &code).await.map_err(admin_err_to_request)?;
            let s = app.state.lock().unwrap();
            let time = (app.now)();
            if !active {
                return Ok((
                    StatusCode::OK,
                    closed_party_json(&s, &code, Some(&ticket), time),
                ));
            }
            let entry = s.codes.get(&code).ok_or_else(|| {
                RequestError::new(StatusCode::NOT_FOUND, "Room closed or code unknown")
            })?;
            Ok((StatusCode::OK, party_state_json(&code, entry, &ticket)))
        }
        PartyStep::UpdateAndLaunch(ticket) => {
            let _ = launch(app, &code).await?;
            let s = app.state.lock().unwrap();
            let entry = s.codes.get(&code).ok_or_else(|| {
                RequestError::new(StatusCode::NOT_FOUND, "Room closed or code unknown")
            })?;
            Ok((StatusCode::OK, party_state_json(&code, entry, &ticket)))
        }
    }
}

async fn launch(app: &LobbyApp, code: &str) -> Result<bool, RequestError> {
    let (
        host_ticket,
        revision,
        map,
        weapon,
        scenes,
        bot,
        freeze_seconds,
        time_limit_seconds,
        player_tickets,
    ) = {
        let mut s = app.state.lock().unwrap();
        let Some(entry) = s.codes.get_mut(code) else {
            return Ok(false);
        };
        let solo_bot = entry.bot.is_some() && entry.players.len() == 1;
        if !(entry.players.len() == 2 || solo_bot)
            || !entry.players.entries.iter().all(|(_, p)| p.ready)
        {
            return Ok(false);
        }
        let map = if entry.map == "random" {
            random_map_id()
        } else {
            Some(entry.map.clone())
        };
        let weapon = if let Some(tier) = entry.weapon.strip_prefix("random-") {
            random_weapon_id(tier)
        } else {
            Some(entry.weapon.clone())
        };
        let (Some(map), Some(weapon)) = (map, weapon) else {
            return Err(RequestError::new(
                StatusCode::BAD_REQUEST,
                "Invalid duel setup",
            ));
        };
        entry.launching = true;
        let tickets: Vec<String> = entry
            .players
            .entries
            .iter()
            .map(|(t, _)| t.clone())
            .collect();
        (
            entry.host_ticket.clone(),
            entry.revision,
            map,
            weapon,
            entry.scenes,
            entry.bot.clone(),
            entry.freeze_seconds,
            entry.time_limit_seconds,
            tickets,
        )
    };

    let solo_seat = if bot.is_some() && player_tickets.len() == 1 {
        Some(player_tickets[0].as_str())
    } else {
        None
    };
    let seats = if solo_seat.is_none() && player_tickets.len() == 2 {
        Some([player_tickets[0].as_str(), player_tickets[1].as_str()])
    } else {
        None
    };

    let create_res = app
        .backend
        .create_room(CreateRoomParams {
            map: &map,
            mode: "duels",
            bot: bot.as_deref(),
            weapon: Some(&weapon),
            scenes: Some(scenes),
            seats,
            solo_seat,
            freeze_seconds,
            time_limit_seconds,
        })
        .await;

    let room = match create_res {
        Ok(r) => r,
        Err(e) => {
            let mut s = app.state.lock().unwrap();
            if let Some(entry) = s.codes.get_mut(code) {
                entry.launching = false;
                for (_, p) in &mut entry.players.entries {
                    p.ready = false;
                }
            }
            return Err(admin_err_to_request(e));
        }
    };

    let unchanged = {
        let mut s = app.state.lock().unwrap();
        let time = (app.now)();
        expire_party_with_max(&mut s, code, app.max_codes, time);
        if let Some(entry) = s.codes.get_mut(code) {
            entry.launching = false;
            if entry.host_ticket == host_ticket && entry.revision == revision {
                entry.room = Some(room.clone());
                entry.room_map = Some(map);
                entry.room_weapon = Some(weapon);
                entry.summary = None;
                entry.counted = None;
                s.sessions.insert(
                    room.clone(),
                    Session {
                        code: code.to_string(),
                        tickets: player_tickets,
                        until: None,
                        report: None,
                    },
                );
                true
            } else {
                for (_, p) in &mut entry.players.entries {
                    p.ready = false;
                }
                false
            }
        } else {
            false
        }
    };

    if !unchanged {
        let _ = app.backend.end(&room).await;
        return Err(RequestError::new(
            StatusCode::CONFLICT,
            "Lobby changed while starting. Ready again.",
        ));
    }

    Ok(true)
}

async fn session_action(
    app: &LobbyApp,
    body: &Map<String, Value>,
    op: &str,
) -> Result<Value, RequestError> {
    let code = parse_room_code(body)?;
    let session_id = body
        .get("session")
        .and_then(|v| v.as_str())
        .unwrap_or("")
        .to_string();
    let ticket = body
        .get("ticket")
        .and_then(|v| v.as_str())
        .unwrap_or("")
        .to_string();

    let (seat, active_room_matches) = {
        let s = app.state.lock().unwrap();
        let time = (app.now)();
        let Some(session) = s.sessions.get(&session_id) else {
            return Ok(json!({ "state": "expired" }));
        };
        let seat = session.tickets.iter().position(|t| t == &ticket);
        if session.code != code || seat.is_none() || session.until.is_some_and(|u| u <= time) {
            return Ok(json!({ "state": "expired" }));
        }
        let active_match =
            s.codes.get(&code).and_then(|e| e.room.as_deref()) == Some(session_id.as_str());
        (seat.unwrap(), active_match)
    };

    if active_room_matches {
        if op == "finish" {
            let report = app
                .backend
                .end(&session_id)
                .await
                .map_err(admin_err_to_request)?;
            let mut s = app.state.lock().unwrap();
            let time = (app.now)();
            update_room_in_state(app, &mut s, &code, &report, &session_id, time);
        } else {
            check_room(app, &code).await.map_err(admin_err_to_request)?;
        }
    }

    let (report, state_str) = {
        let mut s = app.state.lock().unwrap();
        let time = (app.now)();
        let sess_until = s.sessions.get(&session_id).and_then(|sess| sess.until);
        if op == "finish"
            && body.get("leave").and_then(|v| v.as_bool()) == Some(true)
            && sess_until.is_some()
        {
            let should_remove = s.codes.get(&code).is_some_and(|e| {
                e.last_room.as_deref() == Some(session_id.as_str()) && e.room.is_none()
            });
            if should_remove {
                let removed = s
                    .codes
                    .get_mut(&code)
                    .unwrap()
                    .players
                    .remove(&ticket)
                    .is_some();
                if removed {
                    let entry = s.codes.get_mut(&code).unwrap();
                    if entry.host_ticket.as_deref() == Some(ticket.as_str()) {
                        entry.host_ticket = entry.players.first_key().cloned();
                    }
                    bump_revision(entry);
                    expire_party_with_max(&mut s, &code, app.max_codes, time);
                }
            }
        }
        let session = s.sessions.get(&session_id).ok_or_else(|| {
            RequestError::new(StatusCode::NOT_FOUND, "Room closed or code unknown")
        })?;
        let state_str = if session.until.is_some() {
            "completed"
        } else {
            "active"
        };
        (session.report.clone(), state_str)
    };

    if op == "reconnect" && state_str == "active" {
        let token = issue_room_token(&app.secret, &session_id, 30, Some(&ticket))
            .map_err(|e| RequestError::new(StatusCode::BAD_GATEWAY, e.to_string()))?;
        return Ok(json!({
            "state": state_str,
            "seat": seat,
            "reservationTicks": report.as_ref().and_then(|r| r.reservation_ticks),
            "address": app.address,
            "port": app.game_port,
            "token": token
        }));
    }

    let count = report.as_ref().map(|r| r.scene_count).unwrap_or(0);
    let from = match body.get("from") {
        None => 0u32,
        Some(v) => v
            .as_u64()
            .and_then(|n| u32::try_from(n).ok())
            .ok_or_else(|| RequestError::new(StatusCode::BAD_REQUEST, "Invalid result index"))?,
    };
    if from > count {
        return Err(RequestError::new(
            StatusCode::BAD_REQUEST,
            "Invalid result index",
        ));
    }

    let take = (count - from).min(8);
    let mut futs = Vec::with_capacity(take as usize);
    for i in 0..take {
        futs.push(app.backend.scene(&session_id, from + i));
    }
    let mut rows = Vec::with_capacity(take as usize);
    for fut in futs {
        let row = fut.await.map_err(|_| {
            RequestError::new(StatusCode::SERVICE_UNAVAILABLE, "Duel results unavailable")
        })?;
        rows.push(row);
    }

    let totals = report.as_ref().and_then(|r| r.seats.get(seat));
    Ok(json!({
        "state": state_str,
        "seat": seat,
        "count": count,
        "rows": rows,
        "totals": totals
    }))
}
