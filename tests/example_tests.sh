#!/bin/bash
# Arg 1: qb64 location
#
# Compiles every program in docs/examples, so that the documentation doesn't
# have examples that are broken. They are not run, since they wait for the user.

PREFIX="Examples"

RESULTS_DIR="./tests/results/$PREFIX"

mkdir -p $RESULTS_DIR

QB64=$1

while IFS= read -r example
do
    name=$(basename "$(dirname "$example")")-$(basename "$example" .bas)
    EXE="$RESULTS_DIR/$name"

    if [ "$CI_OS" == "win" ]; then
        EXE="$EXE.exe"
    fi

    # Clear out temp folder before next compile, avoids stale compilelog files
    rm -fr ./internal/temp/*
    rm -f "$EXE"

    "$QB64" -q -m -x "$example" -o "$EXE" 1>"$RESULTS_DIR/$name-compile_result.txt"
    ERR=$?
    cp_if_exists ./internal/temp/compilelog.txt "$RESULTS_DIR/$name-compilelog.txt"

    TESTCASE="$name"
    (exit $ERR)
    assert_success_named "Compile" "Compilation Error:" cat "$RESULTS_DIR/$name-compile_result.txt"

    test -f "$EXE"
    assert_success_named "exe exists" "$name executable does not exist!" cat "$RESULTS_DIR/$name-compile_result.txt"
done < <(find "./docs/examples" -name '*.bas' -print)
