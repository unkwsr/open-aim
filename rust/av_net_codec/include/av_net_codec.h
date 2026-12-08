#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AvBytes {
    uint8_t* data;
    size_t len;
    size_t cap;
} AvBytes;

typedef struct AvSlice {
    const uint8_t* data;
    size_t len;
} AvSlice;

typedef struct AvTag {
    uint8_t bytes[16];
} AvTag;

typedef struct AvHeader {
    uint64_t session;
    uint64_t sequence;
    uint64_t ack;
} AvHeader;

typedef struct AvChallenge {
    AvTag nonce;
    AvTag cookie;
} AvChallenge;

typedef struct AvReceiveWindow {
    uint64_t newest;
    uint64_t seen;
} AvReceiveWindow;

typedef struct AvStr24 {
    uint8_t data[24];
    uint8_t len;
} AvStr24;

typedef struct AvStr32 {
    uint8_t data[32];
    uint8_t len;
} AvStr32;

typedef struct AvStr48 {
    uint8_t data[48];
    uint8_t len;
} AvStr48;

typedef struct AvStr64 {
    uint8_t data[64];
    uint8_t len;
} AvStr64;

typedef struct AvShotEvent {
    uint32_t shot;
    uint8_t shooter;
    uint8_t slot;
    float origin[3];
    float direction[3];
    float impact[3];
    float normal[3];
    uint8_t surface;
    bool contact;
    bool contact_only;
} AvShotEvent;

typedef struct AvHitEvent {
    uint32_t shot;
    uint8_t shooter;
    uint8_t victim;
    uint8_t zone;
    uint16_t damage;
    uint16_t absorbed;
    float point[3];
    float origin[3];
} AvHitEvent;

typedef struct AvKillEvent {
    uint8_t killer;
    uint8_t victim;
    uint16_t health;
    uint16_t armor;
    bool headshot;
    AvStr32 weapon;
    AvStr32 skin;
} AvKillEvent;

typedef struct AvFoleyEvent {
    uint8_t seat;
    uint8_t cue;
    float position[3];
} AvFoleyEvent;

typedef struct AvFlagEvent {
    uint8_t seats;
    AvStr64 scene;
} AvFlagEvent;

typedef struct AvSkinsEvent {
    uint8_t seat;
    AvStr48 skins[3];
} AvSkinsEvent;

typedef union AvEventPayload {
    AvShotEvent shot;
    AvHitEvent hit;
    AvKillEvent kill;
    uint8_t phase;
    bool paused;
    uint8_t vote_seats;
    AvFlagEvent flag;
    AvFoleyEvent foley;
    AvSkinsEvent skins;
} AvEventPayload;

typedef struct AvRoomEvent {
    uint64_t id;
    uint64_t tick;
    uint64_t expiry;
    uint32_t generation;
    uint8_t kind;
    AvEventPayload payload;
} AvRoomEvent;

typedef struct AvEventBatch {
    uint64_t through;
    uint8_t count;
    AvRoomEvent events[6];
} AvEventBatch;

typedef struct AvShotView {
    uint64_t tick;
    uint16_t fraction;
    uint64_t snapshot_sequence;
    uint64_t previous_sequence;
    bool present;
} AvShotView;

typedef struct AvPlayerInput {
    uint64_t tick;
    uint32_t buttons;
    int8_t move_axes[2];
    uint16_t yaw;
    int16_t pitch;
    uint16_t shot_fractions[4];
    uint8_t shot_count;
} AvPlayerInput;

typedef struct AvMoveBatch {
    AvPlayerInput moves[4];
    uint8_t count;
    AvShotView views[4][4];
    uint64_t event_ack;
    uint8_t control;
    bool has_skins;
    AvStr48 skins[3];
    AvStr32 map;
    AvStr24 weapon;
} AvMoveBatch;

typedef struct AvWeaponSnapshot {
    uint8_t stance;
    uint8_t slot;
    uint8_t zoom;
    uint8_t burst;
    uint16_t magazine;
    uint16_t ads;
    uint16_t reload;
    uint16_t equip;
    uint16_t zoom_lock;
    uint16_t health;
    uint16_t armor;
    uint32_t magazines;
    uint16_t fire_age;
} AvWeaponSnapshot;

typedef struct AvPlayerState {
    uint64_t id;
    double pos[3];
    double vel[3];
    double yaw;
    double pitch;
    double crouch_amount;
    bool grounded;
    uint64_t stationary_ticks;
    double jump_start_y;
    double jump_high_y;
    double land_slow_elapsed;
    double land_slow_intensity;
    bool in_kill_volume;
    AvWeaponSnapshot weapon;
} AvPlayerState;

typedef struct AvDuelShotStats {
    bool fired;
    bool hit;
    bool counter_strafe;
    uint16_t zone_hits[3];
} AvDuelShotStats;

typedef struct AvDuelResult {
    uint32_t round;
    uint16_t setup;
    uint8_t winner;
    uint16_t damage[2];
    uint32_t reaction[2];
    uint32_t duration;
    uint8_t reason;
    AvStr64 scene;
    AvDuelShotStats shots[2];
    AvStr32 map;
    uint32_t map_generation;
} AvDuelResult;

typedef struct AvDuelState {
    uint8_t phase;
    uint32_t round;
    uint64_t deadline;
    uint8_t slot;
    bool attacker;
    int32_t peek[2];
    int32_t enemy_pulse[2];
    uint32_t score[2];
    AvDuelResult result;
    bool paused;
    uint8_t votes;
    uint8_t flags;
    uint32_t map_generation;
    uint32_t load_id;
    uint16_t scene_limit;
    uint64_t death_tick;
    uint64_t next_freeze;
    AvStr32 map;
    AvStr32 loading_map;
    AvStr24 weapon;
    uint8_t flag_failures;
    bool any_loadout;
    AvStr24 other_weapon;
} AvDuelState;

typedef struct AvSnapshot {
    uint64_t tick;
    AvPlayerState players[2];
    bool has_duel;
    AvDuelState duel;
    uint32_t generation;
} AvSnapshot;

typedef bool (*AvSnapshotLookupFn)(const void* ctx, uint64_t sequence, AvSnapshot* out_snapshot);

void av_net_bytes_free(AvBytes bytes);

AvTag av_net_mac(AvSlice key, AvSlice data);
bool av_net_same_tag(AvTag a, AvTag b);
AvBytes av_net_message(uint8_t kind);
bool av_net_read_kind(AvSlice packet, uint8_t* out_kind, size_t* out_consumed);
AvBytes av_net_hello(uint8_t kind, AvTag nonce);
bool av_net_read_challenge(AvSlice body, AvChallenge* out_challenge);
AvTag av_net_cookies_issue(AvSlice key, uint32_t ipv4, uint16_t port, AvTag nonce, uint64_t now, uint8_t kind);
bool av_net_cookies_verify(AvSlice key, uint32_t ipv4, uint16_t port, AvTag nonce, AvTag cookie, uint64_t now, uint8_t kind);
bool av_net_seal(uint8_t kind, AvHeader header, AvSlice body, AvTag key, AvBytes* out_packet);
bool av_net_open(uint8_t kind, AvSlice packet, AvTag key, AvHeader* out_header, size_t* out_body_offset, size_t* out_body_len);
bool av_net_receive_window_accept(AvReceiveWindow* window, uint64_t sequence);

AvBytes av_net_write_slot_skins(AvSlice s0, AvSlice s1, AvSlice s2);
bool av_net_read_slot_skins(AvSlice data, AvStr48 (*out_skins)[3], size_t* out_consumed);
AvBytes av_net_write_events(uint64_t through, const AvRoomEvent* events, size_t event_count, size_t event_bytes, size_t* out_written);
bool av_net_read_events(AvSlice data, uint64_t tick, uint32_t generation, AvEventBatch* out_batch, size_t* out_consumed);

bool av_net_encode_moves(const AvMoveBatch* batch, AvBytes* out_bytes);
bool av_net_decode_moves(AvSlice body, AvMoveBatch* out_batch, size_t* out_consumed);

AvBytes av_net_encode_snapshot(
    const AvSnapshot* snapshot,
    uint64_t baseline,
    AvSnapshotLookupFn lookup,
    const void* lookup_ctx,
    uint64_t event_through,
    const AvRoomEvent* events,
    size_t event_count,
    size_t* out_written);

bool av_net_decode_snapshot(
    AvSlice body,
    AvSnapshotLookupFn lookup,
    const void* lookup_ctx,
    AvSnapshot* out_snapshot,
    AvEventBatch* out_events,
    size_t* out_consumed);

#ifdef __cplusplus
}
#endif
