# Glide

Glide manages mouse acceleration curves for Hyprland on Omarchy, chiefly so a mouse can be made to feel like it does on macOS.

## Language

### Curves

**Profile**:
A named acceleration curve that belongs to no device and can be applied to any Input Entry. It holds a motion curve only, never sensitivity or scrolling.
_Avoid_: Preset, config, setting

**Point**:
One placed (input speed, gain) pair on a Profile's curve. The curve between Points is a straight line.
_Avoid_: Node, vertex, step

**Input Speed**:
How fast the mouse is physically moving, in inches per second of travel.
_Avoid_: Device speed, counts

**Gain**:
How much movement at a given Input Speed is amplified: pointer movement divided by mouse movement.
_Avoid_: Output speed, multiplier, factor

**Source**:
Optional notes on a Profile about where its curve came from, such as the macOS version and tracking speed it was measured from.
_Avoid_: Origin, metadata

**Libinput Curve**:
A Profile converted to what libinput accepts for one Input Entry: evenly spaced output speeds in device units, at most 64 of them.
_Avoid_: Resampled curve, accel string

### Hyprland

**Input Entry**:
A place in Hyprland's input configuration that can hold an acceleration curve: the global `input` table or one named device block. A connected mouse without a block counts as a new Input Entry.
_Avoid_: Device, input, mouse

**DPI**:
The resolution of the mouse behind an Input Entry, in counts per inch. It belongs to the Input Entry, not the Profile.
_Avoid_: CPI, resolution, sensitivity

**Applied Curve**:
The acceleration curve that Hyprland's configuration currently holds for an Input Entry. It may or may not match a saved Profile.
_Avoid_: Active profile, current profile

**Apply**:
Writing a Profile's Libinput Curve into an Input Entry so it becomes the Applied Curve.
_Avoid_: Save, set

**Remove**:
Taking the acceleration curve off an Input Entry, so it falls back to whatever Hyprland would otherwise use.
_Avoid_: Clear, unapply, disable

**Reset**:
Throwing away unapplied edits and showing the Applied Curve of the selected Input Entry.
_Avoid_: Revert, undo, reload
