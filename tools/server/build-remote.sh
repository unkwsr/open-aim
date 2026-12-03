#!/usr/bin/env bash
set -euo pipefail

commit=$1
[[ "$commit" =~ ^[0-9a-f]{40}$ ]]
root=/home/ubuntu/aimval
stage="$root/src-${commit:0:12}"
cd "$stage"

exec 9>"$root/build.lock"
flock 9

test "$(uname -m)" = aarch64
sudo -n docker build --file Dockerfile.build --tag aimval-build .
sudo -n docker run --rm aimval-build ldd --version
sudo -n docker run --rm --env "AIMVAL_GIT_COMMIT=$commit" \
    --volume "$stage/source.tar:/aimval-source.tar:ro" \
    --volume "$stage:/out" aimval-build bash -eu -c '
        mkdir /aimval-src
        cd /aimval-src
        tar -xf /aimval-source.tar
        cmake --preset linux-server -DAIMVAL_GIT_COMMIT="$AIMVAL_GIT_COMMIT"
        cmake --build --preset linux-server
        artifact=build/linux-server/apps/server/aimval_server
        readelf -h "$artifact"
        readelf -d "$artifact"
        if readelf -d "$artifact" | grep -q libstdc++; then
            echo "aimval_server links to libstdc++ dynamically" >&2
            exit 1
        fi
        if readelf -d "$artifact" | grep -q libcrypto; then
            echo "aimval_server links to libcrypto dynamically" >&2
            exit 1
        fi
        install -m 0755 "$artifact" /out/aimval_server.next
    '
mv -f aimval_server.next aimval_server
sha256sum aimval_server > aimval_server.sha256
wc -c aimval_server

# Keep this source stage and the most recent other AimVal build.
previous=
while read -r _ candidate; do
    [[ "$candidate" == "$stage" ]] && continue
    if [[ -z "$previous" ]]; then
        previous=$candidate
    else
        rm -rf -- "$candidate"
    fi
done < <(
    for candidate in "$root"/src-*; do
        [[ -d "$candidate" && ! -L "$candidate" ]] || continue
        [[ "${candidate##*/}" =~ ^src-[0-9a-f]{12}$ ]] || continue
        stat -c '%Y %n' -- "$candidate"
    done | sort -rn
)
