#!/bin/sh
# Live A/B (real API, a few cents): does an effort change between turns keep the prompt cache?
# Same three-turn thread (high -> low -> high) twice: per-message effort on,
# then off (XIBE_PER_MESSAGE_EFFORT=0). Turn 1 carries ~10k tokens of text so
# the conversation part of the cache, not just system+tools, is measurable.
# Prints per run: input, cache read, cache write, and the reply.
set -u
XIBE=${XIBE:-./build/xibe}
MODEL=${MODEL:-claude-opus-5-5}
ROOT=$(mktemp -d /tmp/xibe-effort-ab.XXXXXX)
BULK=$(SEED=${SEED:-7} python3 -c 'import os,random; random.seed(int(os.environ["SEED"])); w=["alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa","lambda","sigma"]; print(" ".join(random.choice(w) for _ in range(9000)))')

usage() {
    python3 -c 'import sys,json
try:
    d=json.load(sys.stdin); u=d.get("usage",{})
    print(u.get("input_tokens"), u.get("cache_read_input_tokens"), u.get("cache_creation_input_tokens"), repr(d.get("result","")[:24]))
except Exception as e: print("unparsable", e)'
}

run_set() {
    label=$1; pm=$2
    dir=$ROOT/$label; mkdir -p "$dir/threads" "$dir/logs"
    echo "== $label (XIBE_PER_MESSAGE_EFFORT=$pm)"
    for step in "high:Here is some text to keep in mind. Reply with exactly: one. Text: $BULK" \
                "low:Reply with exactly: two" \
                "high:Reply with exactly: three"; do
        eff=${step%%:*}; prompt=${step#*:}
        if [ -z "$(ls "$dir/threads/runs" 2>/dev/null)" ]; then resume=""; else resume="--resume last"; fi
        out=$(XIBE_THREADS_DIR=$dir/threads XIBE_LOGS_DIR=$dir/logs XIBE_LOG=wire=debug \
              XIBE_PER_MESSAGE_EFFORT=$pm \
              timeout 120 "$XIBE" run -m "$MODEL" --read-only --no-network --save $resume \
                  --effort "$eff" --output-format json "$prompt" </dev/null 2>>"$dir/err.txt")
        printf '  %-5s %s\n' "$eff" "$(printf '%s' "$out" | usage)"
    done
    grep -h "effort.per_message" "$dir"/logs/*.log 2>/dev/null | sed 's/^.*anthropic.effort/  anthropic.effort/'
}

# SETS="per_message top_level" (default both); each set gets its own text
# (SEED, SEED+1) so one set's cache can't serve the other.
seed=${SEED:-7}
for s in ${SETS:-per_message top_level}; do
    BULK=$(SEED=$seed python3 -c 'import os,random; random.seed(int(os.environ["SEED"])); w=["alpha","beta","gamma","delta","epsilon","zeta","eta","theta","iota","kappa","lambda","sigma"]; print(" ".join(random.choice(w) for _ in range(9000)))')
    case $s in per_message) run_set per_message 1 ;; top_level) run_set top_level 0 ;; esac
    seed=$((seed + 1))
done
echo "logs: $ROOT"
