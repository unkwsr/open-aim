#!/usr/bin/env bash
set -euo pipefail

stage=$(dirname -- "$(readlink -f -- "$0")")
image=ghcr.io/pterodactyl/yolks:debian
name="aimval-smoke-$$"
mount="$stage/aimval_server:/aimval_server:ro"
work=$(mktemp -d "$stage/smoke.XXXXXXXX")
pid=
cleanup() {
    if [[ -n "$pid" ]]; then
        sudo -n docker rm -f "$name" >/dev/null 2>&1 || true
        wait "$pid" || true
    fi
    rm -rf -- "$work"
}
trap cleanup EXIT

sudo -n docker run --rm --entrypoint ldd "$image" --version
mkfifo "$work/console"
exec 8<>"$work/console"
sudo -n docker run --rm -i --name "$name" --network bridge \
    --volume "$mount" --env SERVER_PORT=7000 \
    --entrypoint /aimval_server "$image" < "$work/console" > "$work/log" 2>&1 &
pid=$!

wait_for_line() {
    local pattern=$1
    local limit=$2
    local elapsed
    for (( elapsed=0; elapsed<limit; ++elapsed )); do
        if grep -qF "$pattern" "$work/log"; then
            return
        fi
        if ! kill -0 "$pid" 2>/dev/null; then
            break
        fi
        sleep 1
    done
    cat "$work/log"
    printf 'Missing expected line %s\n' "$pattern" >&2
    return 1
}

ready='AimVal server ready on UDP port 7000'
wait_for_line "$ready" 20
test "$(grep -cFx "$ready" "$work/log")" -eq 1
address=$(sudo -n docker inspect --format '{{.NetworkSettings.Networks.bridge.IPAddress}}' "$name")
sudo -n docker run --rm --network bridge --volume "$mount" \
    --entrypoint /aimval_server "$image" --query "$address:7000"
printf 'help\nstatus\n' >&8
wait_for_line 'Commands: status, stop, help' 5
wait_for_line '"tickRate":128' 5
wait_for_line 'Tick health: average' 65
printf 'stop\n' >&8
timeout=10
while kill -0 "$pid" 2>/dev/null; do
    (( timeout-- > 0 ))
    sleep 0.1
done
wait "$pid"
pid=
cat "$work/log"
printf 'stop exited 0 within 1 second\n'

for signal in TERM INT; do
    sudo -n docker run --rm -i --name "$name" --network bridge \
        --volume "$mount" --entrypoint /aimval_server "$image" \
        --port 7000 < "$work/console" > "$work/log" 2>&1 &
    pid=$!
    wait_for_line "$ready" 20
    sudo -n docker kill --signal "$signal" "$name" >/dev/null
    wait "$pid"
    pid=
    printf 'SIG%s exited 0\n' "$signal"
done
