#!/bin/sh
# Runs every program in tests/ and compares its output with the // expect: lines
# at the top of that same file. Programs in tests/errors/ must fail to compile,
# with the message named on their // expect-error: line.
set -u
cd "$(dirname "$0")/.." || exit 1

BIN=./tinyc
mkdir -p tests/bin
pass=0
fail=0

for f in tests/*.mc; do
    name=$(basename "$f" .mc)
    exe="tests/bin/$name"

    if ! $BIN -o "$exe" "$f" 2>"tests/bin/$name.err"; then
        echo "FAIL $name (did not compile)"
        sed 's/^/     /' "tests/bin/$name.err"
        fail=$((fail + 1))
        continue
    fi

    expected=$(sed -n 's|^// expect: ||p' "$f")
    want_exit=$(sed -n 's|^// expect-exit: ||p' "$f")
    [ -z "$want_exit" ] && want_exit=0

    actual=$("$exe")
    got_exit=$?

    if [ "$actual" = "$expected" ] && [ "$got_exit" = "$want_exit" ]; then
        echo "ok   $name"
        pass=$((pass + 1))
    else
        echo "FAIL $name"
        echo "     expected exit $want_exit, got $got_exit"
        printf '     expected: %s\n' "$(echo "$expected" | tr '\n' ' ')"
        printf '     actual:   %s\n' "$(echo "$actual" | tr '\n' ' ')"
        fail=$((fail + 1))
    fi
done

for f in tests/errors/*.mc; do
    name="errors/$(basename "$f" .mc)"
    want=$(sed -n 's|^// expect-error: ||p' "$f")

    if $BIN -o tests/bin/rejected "$f" 2>tests/bin/rejected.err; then
        echo "FAIL $name (compiled, but should have been rejected)"
        fail=$((fail + 1))
    elif grep -qF "$want" tests/bin/rejected.err; then
        echo "ok   $name"
        pass=$((pass + 1))
    else
        echo "FAIL $name (wrong error message)"
        sed 's/^/     /' tests/bin/rejected.err
        fail=$((fail + 1))
    fi
done

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
