#!/usr/bin/env bash
# Usage: duplicates.sh <generator> <engine> <streams> <messages per stream>
# The engine has to ignore a message it already got. Runs a random stream as it is,
# then the same stream with copies of its lines added. Both outputs must be the same.

if [ "$#" -ne 4 ]; then
    echo "Usage: duplicates.sh <generator> <engine> <streams> <messages per stream>"
    exit 1
fi

generator="$1"
engine="$2"
streams="$3"
messages="$4"

dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT

fail()
{
    echo "FAIL seed $seed: $1"
    exit 1
}

for ((seed = 1; seed <= streams; seed++)); do
    "$generator" "$messages" "$seed" > "$dir/once.in" || fail "the generator stopped"
    [ -s "$dir/once.in" ] || fail "the generator printed nothing"

    # Every line twice in a row, and then once more 50 lines later
    awk '{ print; print; line[NR] = $0; if (NR > 50) print line[NR - 50] }' "$dir/once.in" > "$dir/copies.in"

    "$engine" < "$dir/once.in"   > "$dir/once.out"   || fail "the engine stopped"
    "$engine" < "$dir/copies.in" > "$dir/copies.out" || fail "the engine stopped on the copies"

    if ! cmp -s "$dir/once.out" "$dir/copies.out"; then
        echo "First differences (< without copies, > with copies):"
        diff "$dir/once.out" "$dir/copies.out" | head -n 10
        fail "the copies changed the output"
    fi
done

echo "$streams streams of $messages messages: copies change nothing"
