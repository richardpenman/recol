#!/bin/bash
# Builds the browser version and serves it at https://<this machine>/recol/, behind a
# password, through this machine's main Caddy server, which imports $HOME/web-routes/*.caddy.
# Run from a checkout: tools/deploy_web.sh (or make deploy-web).
#
# The page holds no part of the game: it asks the visitor for their Colonization folder and keeps
# it in the browser. But recol.wasm contains the program recompiled from VICEROY.EXE, so the
# site is kept private: HTTP Basic Auth, noindex.
#
#   $HOME/recol-web/config     user name, password and its bcrypt hash (mode 600, made once)
#   $HOME/recol-web/site/      the files served (build/web)
#   $HOME/recol-web/Caddyfile  the file server's configuration
#   container recol-web        a Caddy file server on 172.17.0.1:$PORT (Docker's host address)
#   $HOME/web-routes/recol.caddy   /recol/ on the main server: the password, then the proxy
#
# GAME: the Colonization folder the recompiler reads VICEROY.EXE from (default: the main
# checkout's run/game). Down: docker rm -f recol-web; rm ~/web-routes/recol.caddy.
set -euo pipefail

DIR=$HOME/recol-web
NAME=recol-web
PORT=${PORT:-8010}
IMAGE=caddy:2.8.4-alpine
GAME=${GAME:-$HOME/code/recol/run/game}
MAIN_SERVER=${MAIN_SERVER:-civ2-review}    # the main Caddy server's container (it kept the OpenCiv2 name)

# docker, or through `sg docker` in a session started before joining the docker group
docker_() {
	if docker info >/dev/null 2>&1; then docker "$@"; else sg docker -c "docker $(printf '%q ' "$@")"; fi
}

mkdir -p "$DIR/site" "$HOME/web-routes"
if [ ! -f "$DIR/config" ]; then
	PASSWORD=$(python3 -c 'import secrets; print(secrets.token_urlsafe(12))')
	HASH=$(docker_ run --rm "$IMAGE" caddy hash-password --plaintext "$PASSWORD")
	(umask 077; printf "USER='recol'\nPASSWORD='%s'\nHASH='%s'\n" "$PASSWORD" "$HASH" > "$DIR/config")     # (quoted: the hash has $)
fi
# shellcheck disable=SC1091
. "$DIR/config"

nice make -j2 GAME="$GAME" web
rsync -a --delete build/web/ "$DIR/site/"

cat > "$DIR/Caddyfile" <<EOF
# tools/deploy_web.sh writes this: reCol's browser version, behind the main server's password
{
	admin off
	auto_https off
}
:80 {
	header X-Robots-Tag "noindex, nofollow"
	header Cache-Control "private, no-cache"
	root * /srv
	encode zstd gzip
	file_server
}
EOF
docker_ rm -f "$NAME" >/dev/null 2>&1 || true
docker_ run -d --name "$NAME" --restart unless-stopped -p "172.17.0.1:$PORT:80" \
	-v "$DIR/site":/srv:ro -v "$DIR/Caddyfile":/etc/caddy/Caddyfile:ro "$IMAGE" >/dev/null

ROUTE=$HOME/web-routes/recol.caddy
NEW=$(cat <<EOF
# reCol (~/code/recol, tools/deploy_web.sh): /recol/ on this machine's web server, behind a
# password (the page contains the program recompiled from the game: kept private).
redir /recol /recol/ 308
handle_path /recol/* {
	basic_auth {
		$USER $HASH
	}
	reverse_proxy 172.17.0.1:$PORT
}
EOF
)
if [ "$(cat "$ROUTE" 2>/dev/null)" != "$NEW" ]; then
	printf '%s\n' "$NEW" > "$ROUTE"
	# The main server reads its routes when it starts: MAIN_SERVER names its container, restarted
	# when the route changes (if it is not running: restart the main server yourself).
	if [ -n "${MAIN_SERVER:-}" ] && docker_ inspect "$MAIN_SERVER" >/dev/null 2>&1; then
		docker_ restart "$MAIN_SERVER" >/dev/null
	else
		echo "route $ROUTE written: restart the main web server to load it"
	fi
fi
IP=$(ip -4 route get 1.1.1.1 | sed -n 's/.* src \([0-9.]*\).*/\1/p')
echo "reCol at https://$(echo "$IP" | tr . -).sslip.io/recol/ (user $USER; password in $DIR/config)"
