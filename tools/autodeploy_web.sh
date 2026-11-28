#!/bin/sh
# Redeploys the browser version after each commit to main (called in the background by
# .git/hooks/post-commit; install with: make install-autodeploy). Waits 60 s so a burst of
# commits makes one deploy; builds in a separate worktree ($HOME/recol-web/src) so the main
# checkout's build/ is never touched; one deploy at a time (flock); the site is replaced only if
# the build succeeds. Log: $HOME/recol-web/deploy.log
unset GIT_DIR GIT_INDEX_FILE GIT_WORK_TREE GIT_PREFIX GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
REPO=$(cd "$(dirname "$0")/.." && pwd)
D=$HOME/recol-web
mkdir -p "$D"
stamp=$(date +%s%N)
echo "$stamp" > "$D/last-commit"
sleep 60
[ "$(cat "$D/last-commit")" = "$stamp" ] || exit 0      # a newer commit will deploy
exec flock "$D/deploy.lock" sh -c '
  REPO='"$REPO"'; D='"$D"'
  sha=$(git -C "$REPO" rev-parse main)
  [ "$(cat "$D/deployed-sha" 2>/dev/null)" = "$sha" ] && exit 0
  {
    echo "=== $(date -Is) deploying $sha"
    if [ ! -d "$D/src" ]; then git -C "$REPO" worktree add --detach "$D/src" "$sha" || { echo "=== FAILED (worktree; site unchanged)"; exit 1; }; fi
    git -C "$D/src" checkout -q --detach "$sha" || { echo "=== FAILED (checkout; site unchanged)"; exit 1; }
    # (not in git: the toolchains and the Python environment of the main checkout)
    [ -e "$D/src/toolchain" ] || ln -s "$REPO/toolchain" "$D/src/toolchain"
    [ -e "$D/src/.venv" ] || ln -s "$REPO/.venv" "$D/src/.venv"
    # (and Ghidra'"'"'s function list, which the recompiler uses: without it some functions are not
    # found, and the hand-written replacements of those do not link)
    for f in decomp/functions.tsv viceroy_map.json; do      # (the list, and the map of its addresses)
      if [ -f "$REPO/build/$f" ] && ! cmp -s "$REPO/build/$f" "$D/src/build/$f"; then
        mkdir -p "$(dirname "$D/src/build/$f")" && cp "$REPO/build/$f" "$D/src/build/$f" && rm -f "$D/src/build/recomp/.stamp"
      fi
    done
    cd "$D/src" && GAME="$REPO/run/game" bash tools/deploy_web.sh && echo "$sha" > "$D/deployed-sha" && echo "=== $(date -Is) done $sha" || echo "=== $(date -Is) FAILED $sha (site unchanged)"
  } >> "$D/deploy.log" 2>&1
'
