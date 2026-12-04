# Standard tasks. `just` lists them.

# Scratch Profiles, input.lua and hyprctl log for manual testing, kept apart
# from the real ones: Apply there never touches ~/.config/hypr.
scratch := justfile_directory() / "build/scratch"

# The input.lua a fresh scratch starts from: a copy of the real one, unless
# GLIDE_SAMPLE_INPUT names another file.
sample_input := env("GLIDE_SAMPLE_INPUT", env("HOME") / ".config/hypr/input.lua")

[private]
default:
    @just --list

# Build the app into build/glide
build:
    bin/build

# Run a development build against the real config (`just run entries`, `just run open`)
[positional-arguments]
run *args: build
    build/glide "$@"

# Build the package and install it, so Glide is in the app launcher (asks for sudo)
install:
    bin/install

# Remove the installed package (Profiles in ~/.config/glide are kept)
uninstall:
    sudo pacman -R glide

# Run every automated test, offscreen
test:
    bin/test

# Everything to run before a commit
check: build test

# Check a release tag (vX.Y.Z) matches the PKGBUILD and the app, before tagging
release-check tag:
    scripts/release-check {{ quote(tag) }}

# Open the app, or run a command, on the scratch Profiles and input.lua
[positional-arguments]
scratch *args: build
    #!/usr/bin/env sh
    set -eu
    dir={{ quote(scratch) }}
    mkdir -p "$dir/profiles"
    if [ ! -f "$dir/input.lua" ]; then
        if [ -f {{ quote(sample_input) }} ]; then
            cp {{ quote(sample_input) }} "$dir/input.lua"
        else
            printf 'hl.config({\n    input = {\n    },\n})\n' > "$dir/input.lua"
        fi
    fi
    GLIDE_CONFIG_DIR="$dir/profiles" GLIDE_HYPR_INPUT="$dir/input.lua" \
        GLIDE_HYPRCTL={{ quote(justfile_directory() / "scripts/scratch-hyprctl") }} \
        GLIDE_SCRATCH_LOG="$dir/hyprctl.log" \
        build/glide "$@"

# Show what Apply wrote to the scratch input.lua, against where it started
scratch-diff:
    -diff -u {{ quote(sample_input) }} {{ quote(scratch / "input.lua") }}

# Render the scratch window to a PNG and quit
screenshot out=(scratch / "screenshot.png"):
    just scratch --screenshot {{ quote(out) }}
    @echo "Saved {{ out }}"

# Delete the scratch Profiles, input.lua and hyprctl log
reset-scratch:
    rm -rf {{ quote(scratch) }}

# Pick a git worktree and run a recipe there (default: open its scratch)
[positional-arguments]
wt recipe="scratch" *args:
    #!/usr/bin/env sh
    set -eu
    status=0
    dir=$(git worktree list --porcelain | sed -n 's/^worktree //p' | fzf --prompt="worktree> ") || status=$?
    # fzf exits 1 for no match and 130 when cancelled; anything else is a real failure.
    case $status in
        0) ;;
        1 | 130) exit 0 ;;
        *) exit "$status" ;;
    esac
    shift
    just -f "$dir/Justfile" {{ quote(recipe) }} "$@"
