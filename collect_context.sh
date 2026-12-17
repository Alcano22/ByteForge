#!/usr/bin/env bash

set -euo pipefail

SCOPE=""
if [ -n "${1:-}" ]; then
    SCOPE="$(realpath -m "$1")"
fi

cd "$(git rev-parse --show-toplevel)"

if [ -n "$SCOPE" ]; then
    [ -d "$SCOPE" ] || { echo "Not a folder: $1" >&2; exit 1; }

    SCOPE="$(realpath --relative-to=. "$SCOPE")"
    if [ "$SCOPE" = "." ]; then
        SCOPE=""
    fi
fi

if [ -n "$SCOPE" ]; then
    SLUG="$(echo "$SCOPE" | tr '[:upper:]' '[:lower:]' | tr '/' '_')"
    OUT="${2:-context_$SLUG.txt}"
else
    OUT="${2:-context.txt}"
fi

MAX_BYTES=$((256 * 1024))

mapfile -t files < <(git ls-files --cached --others --exclude-standard -- ${SCOPE:+"$SCOPE"} | grep -v -E '^context(_[^/]*)?\.txt$' | sort -u)
{
    echo "=== PROJECT STRUCTURE ==="
    for file in "${files[@]}"; do
        [ -f "$file" ] && [ "$file" != "$OUT" ] && echo "$file"
    done

    echo ""
    echo "=== FILE CONTENTS ==="

    for file in "${files[@]}"; do
        [ -f "$file" ] || continue
        [ "$file" = "$OUT" ] && continue

        echo ""
        echo "--- FILE: $file ---"

        size=$(stat -c %s "$file")
        if (( size > MAX_BYTES )); then
            echo "(skipped: $((size / 1024)) KB)"
            continue
        fi

        if (( size > 0 )) && ! grep -qI '' "$file"; then
            echo "(skipped: binary file)"
            continue
        fi

        cat "$file"
    done
} > "$OUT"

echo "Written to: $OUT"
echo "Files: ${#files[@]}"
echo "Lines: $(wc -l < "$OUT")"
