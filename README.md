# Glide

![Glide editing a mouse acceleration curve](docs/screenshot.png)

Glide manages mouse acceleration curves for Hyprland on Omarchy. You draw a
curve on a grid, save it as a **Profile**, and apply it to the global `input`
table or to one mouse's `hl.device` block in `~/.config/hypr/input.lua`. It was
built to make a mouse feel like it does on macOS.

A Profile plots **Input Speed** (inches per second of mouse travel) against
**Gain** (how much that movement is amplified). Each Input Entry has a **DPI**.
Apply uses it to convert the Profile into libinput's custom acceleration
profile, which allows at most 64 evenly spaced samples. That way one Profile
feels the same on any mouse. A Profile holds up to 64 Points, the same as
libinput. The dotted line on the grid is exactly what
libinput gets.

`GLOSSARY.md` defines the terms, and `docs/adr/` explains the decisions that
might otherwise look odd.

## Install

```sh
bin/install
```

This builds the package and installs it with `makepkg -fsi`, so Glide shows up
in the app launcher (Super + Space).

## Use

- **Entry** picks where Apply writes: all mice, a device that already has a
  block, or a connected mouse that doesn't have one yet (marked "new"). Picking
  an entry leaves the curve you're editing alone.
- **DPI** is your mouse's resolution. Until you enter it, Glide assumes 800 and
  says so.
- Click the grid to place a Point, and drag a Point to move it. Every Point gets
  a row underneath where you can type exact values.
- **Apply** writes `accel_profile` into `input.lua`, keeps the previous version
  as `input.lua.bak`, and reloads Hyprland. Any problem Hyprland reports shows
  up in the window.
- **Reset** throws away your edits and shows the curve applied to the entry.
  Ctrl+Z brings the edits back.
- **Remove curve** deletes the entry's `accel_profile`, so Hyprland's default
  applies again.

Profiles are stored as JSON files in `~/.config/glide/profiles/`. Import and
Export use the same format:

```json
{
  "format": "glide-profile",
  "version": 1,
  "name": "macOS-like",
  "points": [{"input_speed": 0, "gain": 0.6}, {"input_speed": 6, "gain": 1.7}],
  "source": {"os": "macOS 15", "tracking_speed": 0.6875}
}
```

## Shortcuts

| Key | Action |
|---|---|
| Space | Apply |
| Ctrl+R | Reset to the applied curve |
| Ctrl+S / Ctrl+Shift+S | Save / Save As |
| Ctrl+I / Ctrl+E | Import / Export a profile |
| Click, drag | Place a point / move one |
| Tab / Shift+Tab | Next / previous point |
| Arrow keys | Nudge the selected point (Shift for more) |
| Delete | Remove the selected point |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| ? | Show every shortcut |
| Q | Quit (asks first if there are unsaved changes) |

## Commands

None of these need a display. Each takes `--json`, exits 0 or 1, and writes
errors to stderr.

```sh
glide entries                                  # Input Entries, DPI, applied curve
glide profiles                                 # saved Profiles
glide apply "macOS-like" --entry logitech-mx-master-3s --dpi 1000
glide import profile.json [--replace|--keep-both]
glide export "macOS-like" profile.json
glide skill install                            # teach coding agents to use Glide
```

## Develop

`just` lists the tasks. The main ones:

```sh
just build     # build/glide
just test      # Qt Test, offscreen
just scratch   # the app on a copy of input.lua; Apply never touches ~/.config/hypr
just install   # the package, so Glide is in the launcher
```

C++ handles state, files and Hyprland (`src/backend.cpp`, `src/hyprinput.cpp`,
`src/libinputcurve.cpp`). QML handles the window (`src/Main.qml`).
