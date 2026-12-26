#!/usr/bin/env bash
# Usage: compare_random.sh <generator> <engine> <streams> <messages per stream> <reference>...
# Gives the same random messages to the engine and to every reference, and compares the output.
# Stops at the first difference. FIRST_SEED=<n> starts from another seed than 1.

if [ "$#" -lt 5 ]; then
    echo "Usage: compare_random.sh <generator> <engine> <streams> <messages per stream> <reference>..."
    exit 1
fi

generator="$1"
engine="$2"
streams="$3"
messages="$4"
shift 4

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
first="${FIRST_SEED:-1}"
last=$((first + streams - 1))

fail()
{
    echo "FAIL seed $seed: $1"
    echo "To see it again: $generator $messages $seed | $engine"
    exit 1
}

for ((seed = first; seed <= last; seed++)); do
    "$generator" "$messages" "$seed" > "$dir/in" || fail "the generator stopped"
    [ -s "$dir/in" ] || fail "the generator printed nothing"

    if ! "$engine" < "$dir/in" > "$dir/engine" 2> "$dir/err" || [ -s "$dir/err" ]; then
        head -n 5 "$dir/err"
        fail "the engine stopped or complained"
    fi

    for reference in "$@"; do
        "$reference" < "$dir/in" > "$dir/reference" 2> "$dir/err" || fail "$reference stopped"
        if ! cmp -s "$dir/engine" "$dir/reference"; then
            echo "First differences (< engine, > $reference):"
            diff "$dir/engine" "$dir/reference" | head -n 10
            fail "the outputs differ"
        fi
    done
done

echo "$streams streams of $messages messages, seeds $first to $last: all the same"
