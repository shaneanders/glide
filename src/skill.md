---
name: glide
description: |
  Manage mouse acceleration curves for Hyprland with Glide. Use when asked to
  change, apply, compare, import, or export a mouse acceleration curve or
  profile, to make the mouse feel like macOS or Windows, or to set a custom
  accel_profile in Hyprland's input config.
---

# Glide

Glide keeps named acceleration **Profiles** and applies them to Hyprland's
**Input Entries**: the global `input` table or one `hl.device` block in
`~/.config/hypr/input.lua`. No command needs a display. Every command takes
`--json`, exits 0 on success and 1 on failure, and writes errors to stderr.

## Words

- A **Profile** is a list of Points: Input Speed (inches per second of mouse
  travel) against Gain (how much that movement is amplified). Gain is a
  straight line between Points and stays flat before the first and after the
  last. Profiles belong to no device.
- An Input Entry has a **DPI**. Apply converts the Profile to libinput's
  custom curve (`accel_profile = "custom <step> <v0> …"`, at most 64 values)
  using that DPI, so the same Profile feels the same on any mouse.

## Commands

- `glide entries --json`: every Input Entry with its key, DPI (and whether it
  is assumed), and its Applied Curve. Entries with `problem` can't be edited.
- `glide profiles --json`: saved Profiles with their Points.
- `glide apply <profile> --entry <key or device name> [--dpi N] --json`:
  writes the curve into input.lua (keeping `input.lua.bak`) and reloads
  Hyprland. Pass `--dpi` when the entry's DPI is assumed and you know the mouse.
- `glide import <file> [--replace|--keep-both] --json` and
  `glide export <profile> <file> --json`.

## Profile files

```json
{
  "format": "glide-profile",
  "version": 1,
  "name": "macOS 0.6875",
  "points": [{"input_speed": 0, "gain": 1.0}, {"input_speed": 8, "gain": 2.1}],
  "source": {"os": "macOS 15", "tracking_speed": 0.6875}
}
```

`source` is optional and free-form. At most 64 points; input speeds must differ; gains are 0 or more.

## Working with the person

- Applying changes how their mouse feels at once. Say what you applied, and
  that `glide open` (or Reset in the window) shows it.
- Don't edit `accel_profile` in input.lua by hand; Glide keeps the exact Points
  it applied so the window can show them.
