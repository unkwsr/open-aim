# Server hosting

AimVal runs on `noodleserver` (Pelican node 5, `node1.bambooz.dev`, ARM64).
The node had about 15 GB of RAM and 74 GB of disk available on 2026-12-02.
`minecraft-server` hosts the panel at `panel.bambooz.dev`. Build and game files
live on node 5.

## Build

From the worktree root on Windows, commit the source you want to build, then run:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/server/build-linux.ps1
```

The script archives HEAD, compiles it on `noodleserver`, and verifies the returned
SHA-256. Use `build/linux-arm64/aimval_server` and its adjacent `.sha256` file.
The builder uses ARM64 manylinux, GCC 14, glibc 2.28 and vcpkg 2025.12.12.
The Pelican runtime also uses glibc 2.28. The build links libstdc++ and libgcc
statically and checks the ELF dependencies. The remote build keeps the current
source stage, one previous stage, and the `aimval-build` image.

To check the Pelican runtime with two containers on the same Docker bridge:

```powershell
$ssh = 'C:/Program Files/Git/usr/bin/ssh.exe'
$scp = 'C:/Program Files/Git/usr/bin/scp.exe'
$stage = "/home/ubuntu/aimval/src-$(git rev-parse --short=12 HEAD)"
& $scp tools/server/smoke-linux.sh "noodleserver:$stage/"
& $ssh noodleserver "bash $stage/smoke-linux.sh"
```

The smoke test prints the runtime glibc version, queries the server from a second
container, waits for a tick-health report, and checks console and signal shutdown.

## First-time setup

Use the Pelican Panel username that owns AimVal. The first allocation candidate
is UDP 7000. On 2026-12-02 it was free in node 5's Pelican allocations and local
listeners. Recheck the candidate before provisioning:

```powershell
& $ssh noodleserver 'ss -H -lntu'
```

Stage the egg and creation script on the control plane for the duration of the
tinker invocation. The process runs as `www-data` with group `ubuntu` so it can
read the script under the SSH user's home.

```powershell
$panelUser = 'YOUR_PANEL_USERNAME'
if ($panelUser -cnotmatch '^[A-Za-z0-9_.-]+$') { throw 'Invalid panel username.' }
$panelStage = '/home/ubuntu/aimval/setup'
& $ssh minecraft-server "mkdir -p /home/ubuntu/aimval && mkdir -m 0750 $panelStage"
if ($LASTEXITCODE -ne 0) { throw 'Could not create the panel staging directory.' }
try {
    & $scp tools/server/pelican/create-server.php tools/server/pelican/egg-aimval-server.json "minecraft-server:$panelStage/"
    if ($LASTEXITCODE -ne 0) { throw 'Could not upload the panel files.' }
    $tinker = "sudo -n runuser -u www-data -g ubuntu -- env HOME=/tmp TERM=dumb AIMVAL_PANEL_USER=$panelUser"
    & $ssh minecraft-server "cd /var/www/pelican && $tinker php artisan tinker $panelStage/create-server.php --no-interaction"
    if ($LASTEXITCODE -ne 0) { throw 'Could not create AimVal.' }
} finally {
    & $ssh minecraft-server "rm -f $panelStage/create-server.php $panelStage/egg-aimval-server.json && rmdir $panelStage"
}
```

The script skips ports already allocated on node 5. If the preferred port has a
host listener, add `AIMVAL_ALLOC_PORT=7001` (or another checked port in 7000 to
7999) to the tinker command's environment. Record the printed `id`, `uuid` and
`port`. Rerunning creation for an existing AimVal server prints those values
without changing it.

Wait until the panel finishes installing AimVal. It stays offline until the
binary is deployed. The egg installs `start.sh` and `aimval-server.json` and the
startup runs `bash start.sh`.

## Deploy and update

After installation, substitute the values returned by the creation script:

```powershell
$serverId = 0 # Replace with the printed ID.
$uuid = 'REPLACE_WITH_UUID'
$port = 7000 # Replace if the allocation uses a different port.
powershell -NoProfile -ExecutionPolicy Bypass -File tools/server/deploy.ps1 -DryRun -ServerId $serverId -Uuid $uuid -Port $port
powershell -NoProfile -ExecutionPolicy Bypass -File tools/server/deploy.ps1 -ServerId $serverId -Uuid $uuid -Port $port
node tools/server/status.mjs "<server-ip>:$port"
```

The same deploy command updates the server after a new build. It verifies the
hash, uses Pelican to stop and start the server, keeps one previous executable,
and checks the ready line in the container log. The final command verifies UDP
from outside Oracle. Use the node's public IPv4 so the check goes directly to
the allocation. If external UDP times out after a successful container smoke,
check UDP ingress for the allocation in the node's Oracle VCN and host firewall.

If the binary is hosted at an HTTPS URL, set `AIMVAL_BINARY_URL` and
`AIMVAL_BINARY_SHA256` under Startup and use **Reinstall** in Pelican. The installer
checks the SHA-256 before replacing the executable and retains the previous one.
With the URL empty, reinstall writes the startup script and JSON and keeps the
existing binary. `SERVER_NAME` and `MAX_ROOMS` seed the JSON on install or reinstall.
For a config-only change, edit `aimval-server.json` in Pelican Files and restart.

## Rollback

Use the Pelican **Stop** button and wait until the server is offline. On
`noodleserver`, with the UUID returned by creation, restore the previous file:

```bash
volume=/var/lib/pterodactyl/volumes/REPLACE_WITH_UUID
sudo -n cp -p "$volume/aimval_server.prev" "$volume/aimval_server.rollback"
sudo -n mv -fT "$volume/aimval_server.rollback" "$volume/aimval_server"
```

Start it from Pelican and query the public allocation to confirm the returned
version and commit.

## Pelican console

Use **Start**, **Stop** and **Restart** to manage power. The console shows
`AimVal server ready on UDP port <port>` and a tick-health report every 60 seconds.
A late tick is one that finishes after the next tick's scheduled start. Type
`status` for JSON or `help` for the command list. The `stop` console command
exits cleanly. Use the **Stop** button to keep it offline because Wings can
restart a process that exits during normal operation.

The server binds all IPv4 interfaces. `--port` overrides `SERVER_PORT`, which
defaults to 7000 outside Pelican. For a local-only test, use `--loopback --port 0`
and read the assigned port from the ready line. Query with
`aimval_server --query <host:port>` or the Node script.

## F1 netcode

The hosting scaffold runs the 128 Hz loop and reports zero active rooms. F1 adds
GameNetworkingSockets, authoritative simulation, lobby join codes, room tokens,
snapshots, prediction and rewind. See [PvP and Duels](NETCODE_DUELS.md).
