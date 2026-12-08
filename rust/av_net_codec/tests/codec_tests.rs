use av_net_codec::events::{
    read_events, write_events, DuelPhase, EventPayload, FoleyCue, FoleyEvent, HitEvent,
    KillEvent, RoomEvent, ShotEvent, MAX_DUEL_MAP_ID, MAX_DUEL_SCENE_ID, MAX_DUEL_WEAPON_ID,
    MAX_EVENTS_PER_SNAPSHOT, MAX_SKIN_IDENTITY,
};
use av_net_codec::moves::{decode_moves, encode_moves, MoveBatch, ShotView, MOVE_REDUNDANCY};
use av_net_codec::snapshots::{
    decode_snapshot, encode_snapshot, DuelShotStats, DuelState, PlayerState, Snapshot,
    WeaponSnapshot,
};
use av_net_codec::transport::{
    hello, issue_cookie, open, read_challenge, read_kind, seal, verify_cookie, Header, Kind,
    ReceiveWindow, MAX_DATAGRAM, MAX_SEALED_BODY,
};
use bytes::BytesMut;

#[test]
fn transport_prefix_and_kind_validation() {
    let mut game_pkt = Vec::from(b"AV14".as_slice());
    game_pkt.push(Kind::Hello as u8);
    let (k, rest) = read_kind(&game_pkt).unwrap();
    assert_eq!(k, Kind::Hello);
    assert!(rest.is_empty());

    let mut admin_pkt = Vec::from(b"AV3".as_slice());
    admin_pkt.push(Kind::AdminHello as u8);
    let (k, rest) = read_kind(&admin_pkt).unwrap();
    assert_eq!(k, Kind::AdminHello);
    assert!(rest.is_empty());

    // Wrong protocol prefixes
    for bad in [b"AV8".as_slice(), b"AV9", b"AV10", b"AV11", b"AV13", b"AV2", b"XXXX"] {
        let mut p = bad.to_vec();
        p.push(Kind::Hello as u8);
        assert!(read_kind(&p).is_none());
    }

    // Admin kind under game prefix and vice versa
    let mut cross1 = b"AV14".to_vec();
    cross1.push(Kind::AdminHello as u8);
    assert!(read_kind(&cross1).is_none());

    let mut cross2 = b"AV3".to_vec();
    cross2.push(Kind::Hello as u8);
    assert!(read_kind(&cross2).is_none());

    // Out-of-range kind
    let mut bad_kind = b"AV14".to_vec();
    bad_kind.push(0);
    assert!(read_kind(&bad_kind).is_none());
    bad_kind[4] = 22;
    assert!(read_kind(&bad_kind).is_none());
}

#[test]
fn cookies_and_hello_challenge_and_truncation() {
    let key = [0x42u8; 32];
    let nonce = [0x11u8; 16];
    let h = hello(Kind::Hello, &nonce);
    assert_eq!(h.len(), 5 + 32);
    let (k, rest) = read_kind(&h).unwrap();
    assert_eq!(k, Kind::Hello);
    let ch = read_challenge(rest).unwrap();
    assert_eq!(ch.nonce, nonce);
    assert_eq!(ch.cookie, [0u8; 16]);

    for cut in 0..rest.len() {
        assert!(read_challenge(&rest[..cut]).is_none());
    }

    let ipv4 = 0x7f00_0001;
    let port = 5700;
    let issued = 511;
    let cookie = issue_cookie(&key, ipv4, port, &nonce, issued, Kind::Hello);
    assert!(verify_cookie(&key, ipv4, port, &nonce, &cookie, issued, Kind::Hello));
    assert!(verify_cookie(&key, ipv4, port, &nonce, &cookie, issued + 1, Kind::Hello));
    assert!(!verify_cookie(&key, ipv4, port, &nonce, &cookie, issued + 513, Kind::Hello));
    assert!(!verify_cookie(&key, ipv4, port, &nonce, &cookie, issued, Kind::AdminHello));
    assert!(!verify_cookie(&key, ipv4, 5701, &nonce, &cookie, issued, Kind::Hello));
    assert!(!verify_cookie(&[0x99u8; 32], ipv4, port, &nonce, &cookie, issued, Kind::Hello));
}

#[test]
fn seal_open_bad_hmac_and_every_truncation() {
    let key = [0xABu8; 16];
    let hdr = Header {
        session: 12,
        sequence: 100,
        ack: 75,
    };
    let pkt = seal(Kind::Input, hdr, b"inputs", &key).unwrap();
    let (out_hdr, body) = open(Kind::Input, &pkt, &key).unwrap();
    assert_eq!(out_hdr, hdr);
    assert_eq!(body, b"inputs");

    // Wrong kind
    assert!(open(Kind::Snapshot, &pkt, &key).is_none());

    // Bad HMAC tag
    let mut tampered = pkt.clone();
    *tampered.last_mut().unwrap() ^= 1;
    assert!(open(Kind::Input, &tampered, &key).is_none());

    // Wrong key
    assert!(open(Kind::Input, &pkt, &[0xCDu8; 16]).is_none());

    // Truncated at every byte length
    for cut in 0..pkt.len() {
        assert!(open(Kind::Input, &pkt[..cut], &key).is_none());
    }

    // Oversized body
    assert!(seal(Kind::Input, hdr, &vec![b'a'; MAX_SEALED_BODY + 1], &key).is_none());

    // ReceiveWindow
    let mut win = ReceiveWindow::default();
    assert!(!win.accept(0));
    assert!(win.accept(100));
    assert!(win.accept(98));
    assert!(!win.accept(98));
    assert!(win.accept(37));
    assert!(!win.accept(36));
    assert!(win.accept(164));
    assert!(!win.accept(100));
}

#[test]
fn moves_round_trip_and_truncation() {
    let mut batch = MoveBatch {
        count: MOVE_REDUNDANCY as u8,
        event_ack: 0x1_0000_0000,
        control: 11, // ChangeMap
        map: vec![b'm'; MAX_DUEL_MAP_ID],
        skins: Some([
            vec![b'a'; MAX_SKIN_IDENTITY],
            vec![b'b'; MAX_SKIN_IDENTITY],
            vec![b'c'; MAX_SKIN_IDENTITY],
        ]),
        ..MoveBatch::default()
    };
    for i in 0..MOVE_REDUNDANCY {
        batch.moves[i].tick = 100 - (i as u64);
        batch.moves[i].shot_count = 4;
        batch.moves[i].shot_fractions = [100, 200, 300, 400];
        batch.views[i].fill(Some(ShotView {
            tick: 81,
            fraction: 2,
            snapshot_sequence: 3,
            previous_sequence: 4,
        }));
    }
    let encoded = encode_moves(&batch).unwrap();
    let sealed = seal(
        Kind::Input,
        Header {
            session: 1,
            sequence: 2,
            ack: 3,
        },
        &encoded,
        &[0u8; 16],
    )
    .unwrap();
    assert!(sealed.len() <= MAX_DATAGRAM - 32);

    let decoded = decode_moves(&encoded).unwrap();
    assert_eq!(decoded, batch);

    for cut in 0..encoded.len() {
        assert!(decode_moves(&encoded[..cut]).is_none());
    }
}

#[test]
fn snapshot_delta_non_finite_and_truncation() {
    let mut before = Snapshot {
        tick: 510,
        generation: 1,
        ..Snapshot::default()
    };
    before.players[0] = PlayerState {
        id: 17,
        pos: [12.75, 4.001, -31.27],
        vel: [1.125, -3.5, 0.75],
        yaw: 1.25,
        pitch: -0.625,
        crouch_amount: 0.5,
        grounded: false,
        stationary_ticks: 41,
        jump_start_y: 4.001,
        jump_high_y: 5.0,
        land_slow_elapsed: 0.75,
        land_slow_intensity: 0.25,
        in_kill_volume: true,
        weapon: WeaponSnapshot {
            stance: 1,
            slot: 1,
            health: 10000,
            armor: 5000,
            magazine: 25,
            ..WeaponSnapshot::default()
        },
    };
    before.players[1] = PlayerState {
        id: 29,
        pos: [-4.2, 2.0, 0.0],
        ..PlayerState::default()
    };

    let (full, _) = encode_snapshot(&before, 0, None, 0, &[]);
    let (decoded_full, _) = decode_snapshot(&full, |_| None).unwrap();
    assert_eq!(decoded_full, before);

    let mut after = before.clone();
    after.tick += 1;
    after.players[0].pos[2] = -31.0;
    after.players[0].grounded = true;
    after.players[0].in_kill_volume = false;
    after.players[0].weapon.stance = 3;
    after.players[0].weapon.magazine = 24;
    after.players[1] = PlayerState::default();

    let (delta, _) = encode_snapshot(&after, 42, Some(&before), 0, &[]);
    assert!(delta.len() < full.len());
    let (decoded_delta, _) = decode_snapshot(&delta, |seq| {
        if seq == 42 {
            Some(before.clone())
        } else {
            None
        }
    })
    .unwrap();
    assert_eq!(decoded_delta, after);

    // Truncated at every byte length
    for cut in 0..delta.len() {
        assert!(decode_snapshot(&delta[..cut], |_| Some(before.clone())).is_none());
    }

    // Non-finite floats (Inf and NaN)
    for bad_val in [f64::INFINITY, f64::NEG_INFINITY, f64::NAN] {
        let mut bad = after.clone();
        bad.players[0].vel[1] = bad_val;
        let (invalid, _) = encode_snapshot(&bad, 42, Some(&before), 0, &[]);
        assert!(decode_snapshot(&invalid, |_| Some(before.clone())).is_none());
    }
}

#[test]
fn oversized_event_burst_respects_budget_and_round_trips_all_variants() {
    let mut snapshot = Snapshot {
        tick: 90,
        generation: 5,
        ..Snapshot::default()
    };
    for (i, player) in snapshot.players.iter_mut().enumerate() {
        *player = PlayerState {
            id: (i + 1) as u64,
            pos: [12.75, 4.001, -31.27],
            vel: [1.125, -3.5, 0.75],
            yaw: 1.25,
            pitch: -0.625,
            crouch_amount: 0.5,
            grounded: false,
            stationary_ticks: 41,
            jump_start_y: 4.001,
            jump_high_y: 5.0,
            land_slow_elapsed: 0.75,
            land_slow_intensity: 0.25,
            in_kill_volume: true,
            weapon: WeaponSnapshot {
                stance: 1,
                slot: 2,
                zoom: 3,
                burst: 4,
                magazine: 5,
                ads: 6,
                reload: 7,
                equip: 8,
                zoom_lock: 9,
                health: 10000,
                armor: 5000,
                magazines: 0x0000_0c19,
                fire_age: 133,
            },
        };
    }
    let mut duel = DuelState {
        phase: DuelPhase::Result,
        round: 5,
        deadline: 128,
        slot: 1,
        attacker: true,
        peek: [20, -60],
        enemy_pulse: [30, -40],
        score: [1, 2],
        paused: true,
        votes: 3,
        flags: 3,
        map_generation: 9,
        map: vec![b'm'; MAX_DUEL_MAP_ID],
        loading_map: vec![b'n'; MAX_DUEL_MAP_ID],
        weapon: vec![b'w'; MAX_DUEL_WEAPON_ID],
        ..DuelState::default()
    };
    duel.result.round = 5;
    duel.result.setup = 4;
    duel.result.winner = 2;
    duel.result.damage = [1800, 15000];
    duel.result.reaction = [12, 9];
    duel.result.duration = 76_800;
    duel.result.scene = vec![b's'; MAX_DUEL_SCENE_ID];
    duel.result.map = vec![b'o'; MAX_DUEL_MAP_ID];
    duel.result.map_generation = 9;
    duel.result.shots[0] = DuelShotStats {
        fired: true,
        hit: true,
        counter_strafe: true,
        zone_hits: [10, 20, 15],
    };
    snapshot.duel = Some(duel);

    let events: Vec<RoomEvent> = (0..MAX_EVENTS_PER_SNAPSHOT)
        .map(|i| RoomEvent {
            id: 10 + i as u64,
            tick: 90,
            expiry: 0,
            generation: 5,
            payload: EventPayload::Kill(KillEvent {
                killer: 1,
                victim: 0,
                health: 10000,
                armor: 5000,
                headshot: true,
                weapon: vec![b'w'; 33],
                skin: vec![b's'; 32],
            }),
        })
        .collect();

    let (payload, written) = encode_snapshot(&snapshot, 0, None, 9, &events);
    let datagram = seal(
        Kind::Snapshot,
        Header {
            session: 1,
            sequence: 2,
            ack: 0,
        },
        &payload,
        &[0x55u8; 16],
    )
    .unwrap();
    assert!(datagram.len() <= MAX_DATAGRAM - 32);
    assert!(written > 0 && written < events.len());

    let (decoded, batch) = decode_snapshot(&payload, |_| None).unwrap();
    assert_eq!(decoded, snapshot);
    assert_eq!(batch.events.len(), written);

    // Non-finite f32 in ShotEvent / FoleyEvent
    let bad_shot = RoomEvent {
        id: 1,
        tick: 50,
        expiry: 60,
        generation: 1,
        payload: EventPayload::Shot(ShotEvent {
            shot: 4,
            shooter: 0,
            slot: 1,
            origin: [f32::NAN, 0.0, 0.0],
            direction: [1.0, 0.0, 0.0],
            impact: [2.0, 0.0, 0.0],
            normal: [-1.0, 0.0, 0.0],
            surface: 1,
            contact: true,
            contact_only: false,
        }),
    };
    let mut buf = BytesMut::new();
    let count = write_events(&mut buf, 0, &[bad_shot], 512);
    assert_eq!(count, 1);
    let mut slice = &buf[..];
    assert!(read_events(&mut slice, 55, 1).is_none());

    // All 9 event variants round-trip
    let all_variants = vec![
        RoomEvent {
            id: 3,
            tick: 50,
            expiry: 62,
            generation: 1,
            payload: EventPayload::Shot(ShotEvent {
                shot: 4,
                shooter: 0,
                slot: 1,
                origin: [1.0, 2.0, 3.0],
                direction: [1.0, 0.0, 0.0],
                impact: [4.0, 2.0, 3.0],
                normal: [-1.0, 0.0, 0.0],
                surface: 5,
                contact: true,
                contact_only: false,
            }),
        },
        RoomEvent {
            id: 4,
            tick: 50,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Hit(HitEvent {
                shot: 4,
                shooter: 0,
                victim: 1,
                zone: 2,
                damage: 2900,
                absorbed: 1900,
                point: [0.0; 3],
                origin: [0.0; 3],
            }),
        },
        RoomEvent {
            id: 5,
            tick: 51,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Phase(DuelPhase::Result),
        },
        RoomEvent {
            id: 6,
            tick: 52,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Pause(true),
        },
        RoomEvent {
            id: 7,
            tick: 53,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Vote(3),
        },
        RoomEvent {
            id: 8,
            tick: 54,
            expiry: 60,
            generation: 1,
            payload: EventPayload::Foley(FoleyEvent {
                seat: 1,
                cue: FoleyCue::Footstep,
                position: [1.0, 0.0, -2.0],
            }),
        },
    ];
    let mut ev_buf = BytesMut::new();
    let written = write_events(&mut ev_buf, 2, &all_variants, 900);
    assert_eq!(written, 6);
    let mut ev_slice = &ev_buf[..];
    let batch = read_events(&mut ev_slice, 55, 1).unwrap();
    assert_eq!(batch.events, all_variants);
    assert!(ev_slice.is_empty());

    // Flag + Skins variants
    let extra_variants = vec![
        RoomEvent {
            id: 1,
            tick: 10,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Flag {
                seats: 2,
                scene: b"ascent-3".to_vec(),
            },
        },
        RoomEvent {
            id: 2,
            tick: 11,
            expiry: 0,
            generation: 1,
            payload: EventPayload::Skins {
                seat: 0,
                skins: [
                    b"vandal-kuronami".to_vec(),
                    b"sheriff-reaver".to_vec(),
                    b"melee-prime".to_vec(),
                ],
            },
        },
    ];
    let mut ex_buf = BytesMut::new();
    assert_eq!(write_events(&mut ex_buf, 0, &extra_variants, 900), 2);
    let mut ex_slice = &ex_buf[..];
    let ex_batch = read_events(&mut ex_slice, 12, 1).unwrap();
    assert_eq!(ex_batch.events, extra_variants);
    assert!(ex_slice.is_empty());
}
