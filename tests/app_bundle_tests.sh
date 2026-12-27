#!/bin/bash
# Tests the macOS application bundles created by the MacAppBundle setting
#
# Arg 1: qb64 location

PREFIX="AppBundle"

[ "$(uname -s)" == "Darwin" ] || exit 0

QB64=$1
TEST_CASES="./tests/app_bundle_tests"
RESULTS_DIR="$(pwd)/tests/results/$PREFIX"

rm -fr "$RESULTS_DIR"
mkdir -p "$RESULTS_DIR"
echo "data" > "$RESULTS_DIR/beside.txt"

# Args: test case, output name, value for MacAppBundle
compile()
{
    # The make shipped with macOS can miss a change made within the same second,
    # which results in the previous program being linked again (issue #848)
    rm -f ./internal/temp*/qbx.o

    "$QB64" -x -f:MacAppBundle=$3 "$TEST_CASES/$1.bas" -o "$RESULTS_DIR/$2" 1>"$RESULTS_DIR/compile_result.txt" 2>&1
}

show_compile()
{
    cat "$RESULTS_DIR/compile_result.txt"
}

for name in "plain" "with space" "dollar\$sign" "single'quote"
do
    TESTCASE=$name
    app="$RESULTS_DIR/$name.app"

    compile cwd "$name" true
    assert_success_named "compile" "Compilation Error:" show_compile

    test -f "$RESULTS_DIR/$name"
    assert_success_named "executable kept" "Executable is missing" show_compile

    plutil -lint "$app/Contents/Info.plist" > /dev/null
    assert_success_named "Info.plist" "Info.plist is not valid" show_compile

    [ "$(plutil -extract CFBundleName raw -o - "$app/Contents/Info.plist")" == "$name" ]
    assert_success_named "bundle name" "Name is wrong" cat "$app/Contents/Info.plist"

    test -s "$app/Contents/Resources/AppIcon.icns"
    assert_success_named "icon" "Icon is missing" show_compile

    codesign --verify --strict "$app" 2> "$RESULTS_DIR/codesign.txt"
    assert_success_named "signature" "Signature is not valid" cat "$RESULTS_DIR/codesign.txt"

    # The program has to start next to the bundle, not inside of it
    result=$("$app/Contents/MacOS/$name")
    [ "$result" == "$RESULTS_DIR/"$'\n'"found" ]
    assert_success_named "working directory" "Result is wrong:" echo "$result"
done

TESTCASE="recompile"
compile cwd "plain" true && codesign --verify --strict "$RESULTS_DIR/plain.app" 2> /dev/null
assert_success_named "bundle replaced" "Could not replace bundle:" show_compile

TESTCASE="resources"
/bin/bash ./internal/support/macos/make_app.sh --binary "$RESULTS_DIR/plain" --app "$RESULTS_DIR/res.app" --workdir resources
result=$("$RESULTS_DIR/res.app/Contents/MacOS/plain")
[ "$result" == "$RESULTS_DIR/res.app/Contents/Resources/" ]
assert_success_named "working directory" "Result is wrong:" echo "$result"

TESTCASE="disabled"
compile cwd "disabled" false
[ -f "$RESULTS_DIR/disabled" ] && [ ! -e "$RESULTS_DIR/disabled.app" ]
assert_success_named "no bundle" "Unexpected result:" show_compile

TESTCASE="console_only"
compile console_only "console_only" true
[ -f "$RESULTS_DIR/console_only" ] && [ ! -e "$RESULTS_DIR/console_only.app" ]
assert_success_named "no bundle" "Unexpected result:" show_compile

# A bundle we did not create must survive, and isn't a reason to fail
TESTCASE="foreign bundle"
mkdir -p "$RESULTS_DIR/foreign.app/Contents"
echo "keep" > "$RESULTS_DIR/foreign.app/Contents/keep.txt"
compile cwd "foreign" true
assert_success_named "compile" "Compilation Error:" show_compile

[ "$(ls "$RESULTS_DIR/foreign.app/Contents")" == "keep.txt" ]
assert_success_named "left alone" "Bundle was modified:" ls "$RESULTS_DIR/foreign.app/Contents"
