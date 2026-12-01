#!/usr/bin/env bash
set -euo pipefail

# Reproduzierbarer End-to-End-Benchmark für Aufgabe 2.
# Die Laufzeit umfasst Laden, Rendering und BMP-Ausgabe des Raytracers.

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$(cd "$script_dir/.." && pwd)"
build_dir="${BUILD_DIR:-$project_dir/build-release}"
binary="${RAYTRACER_BIN:-$build_dir/raytracer}"
input="${INPUT_SCENE:-$project_dir/teapot_n_glass.obj}"
output_dir="${RESULT_DIR:-$project_dir/benchmarks}"
width="${WIDTH:-640}"
height="${HEIGHT:-360}"
runs="${RUNS:-5}"
warmups="${WARMUPS:-1}"

mkdir -p "$output_dir"

if [[ ! -x "$binary" ]]; then
    echo "Fehler: Raytracer nicht gefunden: $binary" >&2
    echo "Zuerst Release-Build erzeugen oder RAYTRACER_BIN setzen." >&2
    exit 1
fi

if [[ ! -f "$input" ]]; then
    echo "Fehler: Szene nicht gefunden: $input" >&2
    exit 1
fi

timestamp="$(date +%Y%m%d-%H%M%S)"
raw_csv="$output_dir/task2-raw-$timestamp.csv"
summary_csv="$output_dir/task2-summary-$timestamp.csv"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

printf 'algorithm,traversal,run,width,height,seconds,primary_rays,triangle_tests,aabb_tests\n' > "$raw_csv"

run_variant() {
    local algorithm="$1"
    local traversal="$2"
    shift 2
    local flags=("$@")
    local run

    for ((run = 0; run < warmups; ++run)); do
        local warmup_args=(-i "$input" -w "$width" -h "$height" -o "$tmp_dir/warmup.bmp")
        if ((${#flags[@]})); then warmup_args+=("${flags[@]}"); fi
        "$binary" "${warmup_args[@]}" > /dev/null 2>&1
    done

    for ((run = 1; run <= runs; ++run)); do
        local log="$tmp_dir/run.log"
        local run_args=(-i "$input" -w "$width" -h "$height" -o "$tmp_dir/output.bmp")
        if ((${#flags[@]})); then run_args+=("${flags[@]}"); fi
        "$binary" "${run_args[@]}" > "$log" 2>/dev/null

        awk -v algorithm="$algorithm" -v traversal="$traversal" \
            -v run="$run" -v width="$width" -v height="$height" '
            /Rendered .* rays; triangle tests:/ {
                rays=$2
                triangles=$6
                aabbs=$9
                gsub(/[^0-9]/, "", rays)
                gsub(/[^0-9]/, "", triangles)
                gsub(/[^0-9]/, "", aabbs)
            }
            /Wrote .* in .* s$/ {
                seconds=$(NF-1)
            }
            END {
                if (seconds == "" || rays == "" || triangles == "" || aabbs == "") {
                    exit 1
                }
                printf "%s,%s,%d,%d,%d,%s,%s,%s,%s\n", \
                    algorithm,traversal,run,width,height,seconds,rays,triangles,aabbs
            }
            ' "$log" >> "$raw_csv"
    done
}

echo "Messung: ${width}x${height}, ${runs} Läufe, ${warmups} Warm-up-Lauf/-läufe"
run_variant Badouel bruteforce
run_variant MollerTrumbore bruteforce --moeller
run_variant Badouel kdtree --kdtree
run_variant MollerTrumbore kdtree --moeller --kdtree

summary_tmp="$tmp_dir/summary.csv"
awk -F, '
NR == 1 { next }
{
    key=$1 "," $2
    count[key]++
    sum[key]+=$6
    sumsq[key]+=$6*$6
    triangles[key]+=$8
    aabbs[key]+=$9
}
END {
    print "algorithm,traversal,runs,mean_seconds,stddev_seconds,mean_triangle_tests,mean_aabb_tests"
    for (key in count) {
        mean=sum[key]/count[key]
        variance=(sumsq[key]/count[key])-mean*mean
        if (variance < 0) variance=0
        split(key, parts, ",")
        printf "%s,%s,%d,%.6f,%.6f,%.0f,%.0f\n", \
            parts[1],parts[2],count[key],mean,sqrt(variance), \
            triangles[key]/count[key],aabbs[key]/count[key]
    }
}
' "$raw_csv" > "$summary_tmp"
{
    head -n 1 "$summary_tmp"
    tail -n +2 "$summary_tmp" | sort
} > "$summary_csv"

echo "Rohdaten: $raw_csv"
echo "Zusammenfassung: $summary_csv"
cat "$summary_csv"
