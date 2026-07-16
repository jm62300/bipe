#!/usr/bin/env bash
#
# analyze_cluster_vbs.sh — summarise a cluster counting campaign.
#
# Reports, across a set of config directories:
#   * per-config solved count (sorted)
#   * the virtual-best-solver (VBS) union
#   * the gap vs a reference solver (e.g. ganak): what REF solves and the VBS
#     does not, and what the VBS solves and REF does not
#   * UNIQUE CONTRIBUTORS: instances solved by exactly one config (the
#     portfolio-essential configs — dropping any of these loses an instance)
#
# An instance counts as "solved" by a config when its .log holds a solved line
# AND, if a sibling .err exists, runlim reported `status: ok` (timeouts / OOM
# kills excluded). Both d4-style logs (`^s <count>`) and ganak-style logs
# (`s SATISFIABLE` / `c s exact ...`) are recognised.
#
# Usage:
#   analyze_cluster_vbs.sh [-r REF_DIR] DIR [DIR ...]
#   analyze_cluster_vbs.sh [-r REF_DIR] ROOT          # auto-discover configs
#
#   -r REF_DIR   reference solver dir (diffed against the config VBS)
#
# Auto-discovery: if a single argument is a directory that has no *.log of its
# own but contains sub-directories, those sub-dirs are taken as the configs
# (the REF_DIR, if under ROOT, is skipped).
#
# Examples:
#   scripts/analyze_cluster_vbs.sh -r ~/Téléchargements/results/log_ganak_2026-06-18-06 \
#       ~/Téléchargements/results/log_d4_*
#   scripts/analyze_cluster_vbs.sh -r .../log_ganak_2026-06-18-06 ~/Téléchargements/results

set -u

REF_DIR=""
while getopts "r:h" opt; do
  case "$opt" in
    r) REF_DIR=$OPTARG ;;
    h) sed -n '2,33p' "$0"; exit 0 ;;
    *) exit 2 ;;
  esac
done
shift $((OPTIND - 1))

if [ $# -eq 0 ]; then
  echo "usage: $0 [-r REF_DIR] DIR [DIR ...] | ROOT" >&2
  exit 2
fi

# Auto-discover: a single ROOT with no direct *.log -> use its sub-dirs.
if [ $# -eq 1 ] && [ -d "$1" ] && ! compgen -G "$1/*.log" >/dev/null; then
  root=$1; set --
  for d in "$root"/*/; do
    d=${d%/}
    [ "$d" = "${REF_DIR%/}" ] && continue
    set -- "$@" "$d"
  done
fi

# Emit the basenames of every solved instance in a directory, one per line.
solved_set() {
  local d=$1 log base err
  for log in "$d"/*.log; do
    [ -e "$log" ] || continue
    base=$(basename "${log%.log}")
    err=${log%.log}.err
    if [ -e "$err" ] && ! grep -q "status:[[:space:]]*ok" "$err" 2>/dev/null; then
      continue
    fi
    if grep -qE "^s [0-9]|^s SATISFIABLE|^c s exact" "$log" 2>/dev/null; then
      echo "$base"
    fi
  done
}

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/cc"

# Per-config solved counts.
printf "%-50s %8s\n" "config" "solved"
printf -- "-------------------------------------------------- --------\n"
for d in "$@"; do
  [ -d "$d" ] || { echo "missing: $d" >&2; continue; }
  name=$(basename "$d")
  solved_set "$d" | sort -u > "$tmp/cc/$name"
  printf "%s\t%d\n" "$name" "$(wc -l < "$tmp/cc/$name")"
done | sort -t$'\t' -k2 -nr | while IFS=$'\t' read -r n c; do
  printf "%-50s %8d\n" "$n" "$c"
done

cat "$tmp"/cc/* 2>/dev/null | sort -u > "$tmp/vbs_u.txt"
printf -- "-------------------------------------------------- --------\n"
printf "%-50s %8d\n" "VBS (union)" "$(wc -l < "$tmp/vbs_u.txt")"

# Unique contributors: instances solved by exactly one config.
echo
echo "=== UNIQUE CONTRIBUTORS (solved by exactly one config) ==="
cat "$tmp"/cc/* 2>/dev/null | sort | uniq -c | awk '$1==1{print $2}' > "$tmp/uniq.txt"
if [ -s "$tmp/uniq.txt" ]; then
  while read -r inst; do
    cfg=$(grep -lx "$inst" "$tmp"/cc/* | xargs -n1 basename | paste -sd,)
    printf "  %-28s only-> %s\n" "$inst" "$cfg"
  done < "$tmp/uniq.txt"
else
  echo "  (none)"
fi

# Gap vs reference.
if [ -n "$REF_DIR" ]; then
  solved_set "$REF_DIR" | sort -u > "$tmp/ref_u.txt"
  echo
  printf "REF %s: %d solved\n" "$(basename "$REF_DIR")" "$(wc -l < "$tmp/ref_u.txt")"
  echo "=== REF solves but VBS does NOT (the gap) ==="
  comm -23 "$tmp/ref_u.txt" "$tmp/vbs_u.txt" | sed 's/^/  /'
  echo "=== VBS solves but REF does NOT ==="
  comm -13 "$tmp/ref_u.txt" "$tmp/vbs_u.txt" | sed 's/^/  /'
fi
