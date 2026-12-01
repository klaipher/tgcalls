#!/usr/bin/env bash
# Media-quality matrix for 1:1 calls: runs the CLI's p2p mode over a fixed grid of engine
# versions x per-direction packet loss x uplink bandwidth cap, with media impairment on every UDP
# packet (tools/cli/impaired_network), and writes one CSV row per run and receiving side.
#
# Usage (from the superproject root, after building //submodules/TgVoipWebrtc/tgcalls/tools/cli:tgcalls_cli):
#   submodules/TgVoipWebrtc/tgcalls/tools/cli/run-quality-matrix.sh
#   ... -d 30 -j 4 -o /tmp/q            # 30 s calls, 4 in parallel, output in /tmp/q
#   ... --versions "13.0.0 14.0.0" --losses "0 0.1" --bandwidths "0 300000 100000"
#   ... --burst 3 --delay 60 --jitter 20  # burst loss, added one-way delay and jitter
#   ... --video                         # both sides send video too (video columns filled)
#   ... --no-score                      # skip the PESQ step
#   ... --custom-params '{"k":1}'       # the same custom parameters JSON on both sides
#
# Defaults: versions 8.0.0 13.0.0 14.0.0; loss 0 / 5 / 15 / 30 % (--ingress-loss: each sender's
# uplink, so that is the loss of each direction); bandwidth unlimited / 300 kbit/s
# (--ingress-bandwidth: each sender's uplink, IP+UDP headers included, 250 ms tail-drop queue).
#
# Audio: when macOS `say` exists the calls carry a generated speech clip (--audio-source) and
# every run records both directions (--record-playout); tools/cli/score_playout.py then scores
# what each side played against what the other sent: PESQ wide-band MOS when the Python given by
# --python / $TGCALLS_BENCH_PYTHON has numpy and pesq (python3 -m venv ~/.cache/tgcalls-bench &&
# ~/.cache/tgcalls-bench/bin/pip install numpy pesq), else NA. ViSQOL has no pip/brew package for
# macOS; to use it, replace the scorer call in score_run() (it gets reference.wav and degraded.wav).
#
# Columns (side = the RECEIVING side; *_steady = from 3 s into the call to its end):
#   version,loss_pct,bandwidth_bps,side,exit,established,concealed_ratio_steady,concealment_events_steady,
#   audio_loss_pct_steady,jitter_buffer_ms_steady,audio_recv_kbps_steady,concealed_ratio_call,
#   audio_send_kbps,audio_target_kbps,impair_drop_pct,video_frames_decoded,video_fps_avg,video_freezes,
#   video_freeze_s,video_resolution,video_qp_avg,pesq_wb,lag_ms,log

set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../../../.." && pwd)"
BINARY="$ROOT/bazel-bin/submodules/TgVoipWebrtc/tgcalls/tools/cli/tgcalls_cli"
DURATION=20
PARALLEL=2
OUT=""
VERSIONS="8.0.0 13.0.0 14.0.0"
LOSSES="0 0.05 0.15 0.30"
BANDWIDTHS="0 300000"
SEED=1
BURST=""
DELAY=""
JITTER=""
VIDEO=0
CUSTOM_PARAMS=""
SCORE=1
PYTHON="${TGCALLS_BENCH_PYTHON:-python3}"

usage() {
    sed -n '2,30p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
}

while [[ $# -gt 0 ]]; do
    case $1 in
        -b) BINARY="$2"; shift 2 ;;
        -d) DURATION="$2"; shift 2 ;;
        -j) PARALLEL="$2"; shift 2 ;;
        -o) OUT="$2"; shift 2 ;;
        --versions) VERSIONS="$2"; shift 2 ;;
        --losses) LOSSES="$2"; shift 2 ;;
        --bandwidths) BANDWIDTHS="$2"; shift 2 ;;
        --seed) SEED="$2"; shift 2 ;;
        --burst) BURST="$2"; shift 2 ;;
        --delay) DELAY="$2"; shift 2 ;;
        --jitter) JITTER="$2"; shift 2 ;;
        --video) VIDEO=1; shift ;;
        --no-score) SCORE=0; shift ;;
        --custom-params) CUSTOM_PARAMS="$2"; shift 2 ;;
        --python) PYTHON="$2"; shift 2 ;;
        -h|--help) usage ;;
        *) echo "unknown option: $1" >&2; usage ;;
    esac
done

if [ ! -x "$BINARY" ]; then
    echo "Binary not found: $BINARY" >&2
    echo "Build it: ./build-input/bazel-<version>-darwin-arm64 build //submodules/TgVoipWebrtc/tgcalls/tools/cli:tgcalls_cli" >&2
    exit 1
fi

if [ -z "$OUT" ]; then
    OUT="${TMPDIR:-/tmp}/tgcalls-quality-$(date +%Y%m%d-%H%M%S)"
fi
mkdir -p "$OUT/runs"
CSV="$OUT/quality.csv"

# Speech source for the scorer (PESQ needs speech, not the default sine).
AUDIO_ARGS=()
if command -v say >/dev/null 2>&1; then
    SPEECH="$OUT/speech.wav"
    if [ ! -f "$SPEECH" ]; then
        say -o "$SPEECH" --file-format=WAVE --data-format=LEI16@48000 \
            "The quick brown fox jumps over the lazy dog. A call should sound clear even when the network drops packets. Please count with me: one, two, three, four, five, six, seven, eight, nine, ten. Thank you for testing the call quality."
    fi
    AUDIO_ARGS=(--audio-source "$SPEECH")
else
    echo "note: no 'say' here, calls carry the 440 Hz sine; PESQ is skipped (it needs speech)" >&2
    SCORE=0
fi

if [ "$SCORE" = 1 ] && ! "$PYTHON" -I -c "import numpy, pesq" >/dev/null 2>&1; then
    echo "note: $PYTHON has no numpy+pesq; pesq_wb will be NA (see the header for the venv recipe)" >&2
fi

# value LOG SIDE FAMILY KEY -> the value of KEY on the line "QUALITY SIDE FAMILY ...", or NA.
value() {
    awk -v side="$2" -v family="$3" -v key="$4" '
        $1 == "QUALITY" && $2 == side && $3 == family {
            for (i = 4; i <= NF; i++) { split($i, kv, "="); if (kv[1] == key) { print kv[2]; found = 1; exit } }
        }
        END { if (!found) print "NA" }' "$1"
}

run_one() {
    local version="$1" loss="$2" bw="$3" dir="$4"
    mkdir -p "$dir"
    local args=(--mode p2p --version "$version" --duration "$DURATION" --quiet --quality
                --ingress-loss "$loss" --impair-seed "$SEED" --record-playout "$dir")
    if [ "$bw" != "0" ]; then args+=(--ingress-bandwidth "$bw"); fi
    if [ -n "$BURST" ]; then args+=(--media-burst "$BURST"); fi
    if [ -n "$DELAY" ]; then args+=(--media-delay "$DELAY"); fi
    if [ -n "$JITTER" ]; then args+=(--media-jitter "$JITTER"); fi
    if [ "$VIDEO" = 1 ]; then args+=(--video); fi
    if [ -n "$CUSTOM_PARAMS" ]; then args+=(--custom-params "$CUSTOM_PARAMS" --custom-params2 "$CUSTOM_PARAMS"); fi
    if [ ${#AUDIO_ARGS[@]} -gt 0 ]; then args+=("${AUDIO_ARGS[@]}"); fi
    local code=0
    "$BINARY" "${args[@]}" > "$dir/run.log" 2>&1 || code=$?
    echo "$code" > "$dir/exit"
    score_run "$dir" caller callee
    score_run "$dir" callee caller
}

# score_run DIR RECEIVER SENDER: what RECEIVER played against what SENDER sent.
score_run() {
    local dir="$1" receiver="$2" sender="$3"
    local out="$dir/score-$receiver.txt"
    if [ "$SCORE" = 1 ] && [ -f "$dir/$sender-sent.wav" ] && [ -f "$dir/$receiver-played.wav" ]; then
        "$PYTHON" -I "$HERE/score_playout.py" --skip 3 "$dir/$sender-sent.wav" "$dir/$receiver-played.wav" > "$out" 2>/dev/null || true
    fi
    [ -s "$out" ] || echo "SCORE lag_ms=NA pesq_wb=NA" > "$out"
}

score_value() {
    tr ' ' '\n' < "$1" | awk -F= -v key="$2" '$1 == key { print $2; found = 1 } END { if (!found) print "NA" }'
}

# The grid, in waves of $PARALLEL calls.
JOBS=()
for version in $VERSIONS; do
    for loss in $LOSSES; do
        for bw in $BANDWIDTHS; do
            JOBS+=("$version|$loss|$bw")
        done
    done
done

echo "Running ${#JOBS[@]} calls (${DURATION}s each, $PARALLEL parallel) -> $OUT"
START=$(date +%s)
i=0
while [ $i -lt ${#JOBS[@]} ]; do
    pids=()
    for ((k = 0; k < PARALLEL && i < ${#JOBS[@]}; k++, i++)); do
        IFS='|' read -r version loss bw <<< "${JOBS[$i]}"
        run_one "$version" "$loss" "$bw" "$OUT/runs/v${version}_loss${loss}_bw${bw}" &
        pids+=($!)
    done
    for pid in "${pids[@]}"; do wait "$pid" || true; done
    echo "  $i/${#JOBS[@]} done"
done

echo "version,loss_pct,bandwidth_bps,side,exit,established,concealed_ratio_steady,concealment_events_steady,audio_loss_pct_steady,jitter_buffer_ms_steady,audio_recv_kbps_steady,concealed_ratio_call,audio_send_kbps,audio_target_kbps,impair_drop_pct,video_frames_decoded,video_fps_avg,video_freezes,video_freeze_s,video_resolution,video_qp_avg,pesq_wb,lag_ms,log" > "$CSV"
for job in "${JOBS[@]}"; do
    IFS='|' read -r version loss bw <<< "$job"
    dir="$OUT/runs/v${version}_loss${loss}_bw${bw}"
    log="$dir/run.log"
    code=$(cat "$dir/exit" 2>/dev/null || echo NA)
    established=$(grep -q "Call established:  yes" "$log" && echo yes || echo no)
    loss_pct=$(awk -v l="$loss" 'BEGIN { printf "%g", l * 100 }')
    for side in caller callee; do
        if [ "$side" = caller ]; then peer=callee; else peer=caller; fi
        echo "$version,$loss_pct,$bw,$side,$code,$established,$(value "$log" "$side" audio-steady concealed_ratio),$(value "$log" "$side" audio-steady concealment_events),$(value "$log" "$side" audio-steady loss_pct),$(value "$log" "$side" audio-steady jitter_buffer_ms),$(value "$log" "$side" audio-steady recv_kbps),$(value "$log" "$side" audio-neteq concealed_ratio),$(value "$log" "$peer" audio-bitrate send_kbps),$(value "$log" "$peer" audio-bitrate target_kbps),$(value "$log" "$peer" impairment-out drop_pct),$(value "$log" "$side" video frames_decoded),$(value "$log" "$side" video fps_avg),$(value "$log" "$side" video freezes),$(value "$log" "$side" video freeze_s),$(value "$log" "$side" video resolution),$(value "$log" "$side" video qp_avg),$(score_value "$dir/score-$side.txt" pesq_wb),$(score_value "$dir/score-$side.txt" lag_ms),$log" >> "$CSV"
    done
done

echo "Done in $(( $(date +%s) - START ))s: $CSV"
column -s, -t < "$CSV" | cut -c1-200
