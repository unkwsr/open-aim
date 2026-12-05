#!/usr/bin/env bash
set -euo pipefail

uuid=$1
expected=$2
[[ "$uuid" =~ ^[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}$ ]]
[[ "$expected" =~ ^[0-9a-f]{64}$ ]]
stage="/home/ubuntu/aimval/deploy-$uuid"
volume="/var/lib/pterodactyl/volumes/$uuid"
test -d "$volume" && test ! -L "$volume"

cd "$stage"
printf '%s  aimval_server\n' "$expected" | sha256sum -c -
for name in duels player-loadout; do
    test -s "rulesets/$name.json"
done

if docker container ls --filter "name=^/$uuid$" --format '{{.ID}}' | grep -q .; then
    echo "AimVal container is still running" >&2
    exit 1
fi

cd "$volume"
reference=start.sh
if [[ -f aimval_server ]]; then
    reference=aimval_server
fi
test -f "$reference" && test ! -L "$reference"
owner=$(stat -c %u "$reference")
group=$(stat -c %g "$reference")
mode=$(stat -c %a "$reference")
test -x "$reference"
printf 'Using UID %s, GID %s and mode %s from %s\n' "$owner" "$group" "$mode" "$reference"

work=$(mktemp -d .aimval-deploy.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
install -o "$owner" -g "$group" -m "$mode" "$stage/aimval_server" "$work/aimval_server"
test ! -L data && test ! -L data/rulesets
if [[ ! -d data/rulesets ]]; then
    install -d -o "$owner" -g "$group" -m 0755 data/rulesets
fi
for source in "$stage"/rulesets/*.json; do
    name=${source##*/}
    install -o "$owner" -g "$group" -m 0644 "$source" "$work/$name"
done
for source in "$work"/*.json; do
    mv -fT "$source" "data/rulesets/${source##*/}"
done
if [[ -f aimval_server ]]; then
    cp -p aimval_server "$work/aimval_server.prev"
    mv -fT "$work/aimval_server.prev" aimval_server.prev
fi
mv -fT "$work/aimval_server" aimval_server
