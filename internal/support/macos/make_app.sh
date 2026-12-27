#!/bin/bash
#
# Wraps an executable built by QB64-PE in a regular macOS application bundle.
#
# Used by setup_osx.command for the IDE itself, and by QB64-PE for the programs
# it compiles when the MacAppBundle setting is on. Only uses tools which are
# part of macOS.
#
# See usage() for the arguments.

usage()
{
    cat <<'USAGE'
Usage: make_app.sh --binary <file> --app <path/Name.app> [options]

  --binary <file>      Executable to place in the bundle (it is copied)
  --app <path>         Bundle to create, must end in .app
  --name <name>        Name shown by macOS (default: bundle name without .app)
  --id <identifier>    Bundle identifier (default: derived from the name)
  --version <version>  Version shown by Finder (default: 1.0)
  --icon <file>        .icns, .ico, .png or any other image known to sips
  --workdir <mode>     Folder the program starts in:
                         parent     the folder containing the bundle (default)
                         resources  Contents/Resources inside of the bundle
  --root <path>        QB64-PE folder, recorded for the IDE's own bundle
  --license <file>     License file to include in the bundle
USAGE
}

fail()
{
    echo "make_app.sh: $1" >&2
    exit 1
}

binary=
app=
name=
identifier=
version="1.0"
icon=
workdir="parent"
root=
license=

while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
    esac

    [ $# -ge 2 ] || fail "missing value for '$1'"

    case "$1" in
        --binary)  binary=$2 ;;
        --app)     app=${2%/} ;;
        --name)    name=$2 ;;
        --id)      identifier=$2 ;;
        --version) version=$2 ;;
        --icon)    icon=$2 ;;
        --workdir) workdir=$2 ;;
        --root)    root=$2 ;;
        --license) license=$2 ;;
        *) fail "unknown argument '$1'" ;;
    esac
    shift 2
done

[ -f "$binary" ] || fail "executable '$binary' not found"

case "$app" in
    */.app|.app) fail "the bundle needs a name" ;;
    *.app) ;;
    *) fail "the bundle name must end in .app" ;;
esac

case "$workdir" in
    parent|resources) ;;
    *) fail "--workdir must be 'parent' or 'resources'" ;;
esac

exeName=$(basename "$binary")
[ -n "$name" ] || name=$(basename "$app" .app)

if [ -z "$identifier" ]; then
    # Only letters, digits, '-' and '.' are valid
    identifier="org.qb64pe.program.$(printf '%s' "$name" | LC_ALL=C tr -c 'A-Za-z0-9-' '-')"
fi

# The key which tells libqb where to start is also how we recognise bundles made
# by this script. Anything else with the same name is left alone.
if [ -e "$app" ] || [ -L "$app" ]; then
    oldPlist="$app/Contents/Info.plist"
    if ! plutil -extract QB64PEWorkingDir raw -o - "$oldPlist" >/dev/null 2>&1 ||
        [ "$(plutil -extract CFBundleIdentifier raw -o - "$oldPlist" 2>/dev/null)" != "$identifier" ]; then
        fail "'$app' already exists and is a different application, not replacing it"
    fi
fi

# Built in the temp folder, as folders synced by iCloud can attach attributes
# which codesign refuses.
work=$(mktemp -d "${TMPDIR:-/tmp}/qb64pe_app.XXXXXX") || fail "cannot create a temporary folder"
trap 'rm -rf "$work"' EXIT

contents="$work/new.app/Contents"
mkdir -p "$contents/MacOS" "$contents/Resources" || fail "cannot create the bundle"
cp "$binary" "$contents/MacOS/$exeName" || fail "cannot copy the executable"
chmod +x "$contents/MacOS/$exeName"

make_icns()
{
    local source=$1 output=$2
    local set="$work/AppIcon.iconset"
    local width height size scale pixels suffix

    sips -s format png "$source" --out "$work/icon.png" >/dev/null 2>&1 || return 1

    width=$(sips -g pixelWidth "$work/icon.png" | awk '/pixelWidth/ { print $2 }')
    height=$(sips -g pixelHeight "$work/icon.png" | awk '/pixelHeight/ { print $2 }')
    [ -n "$width" ] && [ -n "$height" ] || return 1

    # Icons have to be square
    if [ "$width" -ne "$height" ]; then
        [ "$width" -gt "$height" ] || width=$height
        sips --padToHeightWidth "$width" "$width" "$work/icon.png" >/dev/null 2>&1 || return 1
    fi

    mkdir -p "$set"
    for size in 16 32 128 256 512; do
        for scale in 1 2; do
            pixels=$((size * scale))
            # Skip sizes which would only be an enlarged copy of the image
            if [ "$pixels" -gt 32 ] && [ "$pixels" -ge $((width * 2)) ]; then
                continue
            fi

            suffix=
            [ "$scale" -eq 1 ] || suffix="@2x"
            sips -z "$pixels" "$pixels" "$work/icon.png" \
                --out "$set/icon_${size}x${size}${suffix}.png" >/dev/null 2>&1 || return 1
        done
    done

    iconutil -c icns "$set" -o "$output" 2>/dev/null
}

hasIcon=
if [ -n "$icon" ]; then
    if [ ! -f "$icon" ]; then
        echo "make_app.sh: icon '$icon' not found, continuing without it" >&2
    else
        case "$icon" in
            *.icns|*.ICNS) cp "$icon" "$contents/Resources/AppIcon.icns" ;;
            *) make_icns "$icon" "$contents/Resources/AppIcon.icns" ;;
        esac

        if [ $? -eq 0 ]; then
            hasIcon=y
        else
            echo "make_app.sh: cannot convert icon '$icon', continuing without it" >&2
        fi
    fi
fi

[ -z "$license" ] || cp "$license" "$contents/Resources/license.txt" || fail "cannot copy the license file"
[ -z "$root" ] || printf '%s\n' "$root" > "$contents/Resources/qb64pe_root.txt"

# plutil takes care of escaping the values
plist="$contents/Info.plist"
set_key()
{
    plutil -insert "$1" "$2" "$3" "$plist" || fail "cannot write $1 to Info.plist"
}

plutil -create xml1 "$plist" >/dev/null 2>&1 || printf '%s\n' \
    '<?xml version="1.0" encoding="UTF-8"?>' \
    '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">' \
    '<plist version="1.0"><dict/></plist>' > "$plist"

set_key CFBundleInfoDictionaryVersion -string "6.0"
set_key CFBundlePackageType -string "APPL"
set_key CFBundleName -string "$name"
set_key CFBundleDisplayName -string "$name"
set_key CFBundleExecutable -string "$exeName"
set_key CFBundleIdentifier -string "$identifier"
set_key CFBundleShortVersionString -string "$version"
set_key CFBundleVersion -string "$version"
set_key NSHighResolutionCapable -bool YES
set_key NSPrincipalClass -string "NSApplication"
set_key QB64PEWorkingDir -string "$workdir"
[ -z "$hasIcon" ] || set_key CFBundleIconFile -string "AppIcon"

xattr -cr "$work/new.app"
codesign --force --sign - "$work/new.app" 2>"$work/codesign.txt" || {
    cat "$work/codesign.txt" >&2
    fail "cannot sign the bundle"
}

# Move the previous bundle out of the way first, so that a failure here doesn't
# lose it.
if [ -e "$app" ]; then
    mv "$app" "$work/old.app" || fail "cannot replace '$app'"
fi
if ! mv "$work/new.app" "$app"; then
    [ ! -e "$work/old.app" ] || mv "$work/old.app" "$app"
    fail "cannot create '$app'"
fi

# Makes Finder and the Dock notice a changed icon
touch "$app"
exit 0
