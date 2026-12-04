use aimval_lobby_rs::admin::{validate_secret, AdminConfig};
use aimval_lobby_rs::lobby::{build_router, LobbyConfig, UdpBackend};
use std::net::SocketAddr;
use std::path::PathBuf;
use std::process::ExitCode;
use std::sync::Arc;
use tokio::net::TcpListener;

fn parse_port(val: &str) -> Result<u16, ()> {
    let n: u16 = val.parse().map_err(|_| ())?;
    if n == 0 {
        Err(())
    } else {
        Ok(n)
    }
}

fn parse_listen_port(val: &str) -> Result<u16, ()> {
    val.parse::<u16>().map_err(|_| ())
}

#[tokio::main]
async fn main() -> ExitCode {
    let Ok(secret) = std::env::var("AIMVAL_LOBBY_SECRET") else {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    };
    if validate_secret(&secret).is_err() {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    }

    let Ok(address) = std::env::var("AIMVAL_GAME_ADDRESS") else {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    };
    if address.is_empty() {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    }

    let game_port = match std::env::var("AIMVAL_GAME_PORT") {
        Ok(v) => match parse_port(&v) {
            Ok(p) => p,
            Err(()) => {
                eprintln!("Invalid AimVal lobby configuration");
                return ExitCode::from(1);
            }
        },
        Err(_) => 7000,
    };

    let admin_host = std::env::var("AIMVAL_ADMIN_HOST").unwrap_or_else(|_| address.clone());
    if admin_host.is_empty() {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    }

    let admin_port = match std::env::var("AIMVAL_ADMIN_PORT") {
        Ok(v) => match parse_port(&v) {
            Ok(p) => p,
            Err(()) => {
                eprintln!("Invalid AimVal lobby configuration");
                return ExitCode::from(1);
            }
        },
        Err(_) => game_port,
    };

    let listen_port = match std::env::var("PORT") {
        Ok(v) => match parse_listen_port(&v) {
            Ok(p) => p,
            Err(()) => {
                eprintln!("Invalid AimVal lobby configuration");
                return ExitCode::from(1);
            }
        },
        Err(_) => 7410,
    };

    let state_directory = std::env::var("STATE_DIRECTORY").ok().map(PathBuf::from);

    let backend = Arc::new(UdpBackend {
        admin: AdminConfig {
            host: admin_host,
            port: admin_port,
            secret: secret.clone(),
        },
        game_address: address.clone(),
        game_port,
    });

    let config = LobbyConfig {
        secret,
        address,
        game_port,
        max_codes: 128,
        rate_limit: 30,
        sweep_ms: 1000,
        state_directory,
        now: Arc::new(LobbyConfig::system_now),
    };

    let Ok((router, _app)) = build_router(config, backend) else {
        eprintln!("Invalid AimVal lobby configuration");
        return ExitCode::from(1);
    };

    let listener = match TcpListener::bind(("127.0.0.1", listen_port)).await {
        Ok(l) => l,
        Err(_) => {
            eprintln!("AimVal lobby could not listen");
            return ExitCode::from(1);
        }
    };

    let actual_port = match listener.local_addr() {
        Ok(addr) => addr.port(),
        Err(_) => {
            eprintln!("AimVal lobby could not listen");
            return ExitCode::from(1);
        }
    };

    println!("AimVal lobby ready on HTTP port {actual_port}");

    if axum::serve(
        listener,
        router.into_make_service_with_connect_info::<SocketAddr>(),
    )
    .await
    .is_err()
    {
        eprintln!("AimVal lobby could not listen");
        return ExitCode::from(1);
    }

    ExitCode::SUCCESS
}
