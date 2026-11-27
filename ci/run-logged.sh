#!/usr/bin/env bash
# Run a command, keep its full output in the step log, and if it fails, also publish the
# important part of the output as GitHub error annotations. Annotations are visible on the
# run summary page and through the public REST API (check-runs/<job>/annotations), unlike
# the raw logs, which need authentication to download.
#
# Usage: ci/run-logged.sh <title> <command> [args...]
set -uo pipefail

TITLE="${1:?usage: run-logged.sh <title> <command> [args...]}"
shift

LOG="${RUNNER_TEMP:-/tmp}/$(printf '%s' "$TITLE" | tr -c 'A-Za-z0-9' '_').log"
"$@" 2>&1 | tee "$LOG"
STATUS=${PIPESTATUS[0]}
[[ $STATUS -eq 0 ]] && exit 0

escape() {
    # Workflow-command escaping for annotation messages.
    sed -e 's/%/%25/g' -e 's/\r/%0D/g' | awk 'BEGIN { ORS = "%0A" } { print }'
}

annotate() {
    local title="$1" body="$2" chunk=6000 i=0 part
    local escaped
    escaped="$(printf '%s\n' "$body" | escape)"
    while [[ -n "$escaped" && $i -lt 4 ]]; do
        part="${escaped:0:$chunk}"
        escaped="${escaped:$chunk}"
        i=$((i + 1))
        echo "::error title=${title} (${i})::${part}"
    done
}

ERRORS="$(grep -nE '(^|[^A-Za-z])(error|Error|ERROR|FAILED|fatal|undefined reference|undefined symbol|not found|No such file)' "$LOG" |
    grep -vE '^[0-9]+:-- ' | awk '!seen[$0]++' | head -n 60)"
TAIL="$(tail -n 80 "$LOG")"
# Compiler crashes: the "Stack dump:" section names the source location and the stage.
CRASH="$(grep -n -A 22 -E '^Stack dump:|PLEASE submit a bug report' "$LOG" | head -n 50)"

if [[ -n "$CRASH" ]]; then
    annotate "$TITLE: compiler crash" "$CRASH"
fi
annotate "$TITLE: error lines" "${ERRORS:-<no lines matched>}"
annotate "$TITLE: last 80 lines" "$TAIL"
exit "$STATUS"
