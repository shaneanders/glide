# Apply edits the user's input.lua in place

Apply changes only the `accel_profile` field of the chosen Input Entry inside `~/.config/hypr/input.lua`, adding the field if it is missing and leaving every other byte alone. It saves atomically, keeps `input.lua.bak`, then runs `hyprctl reload`. We chose this over an app-owned file required from `hyprland.lua` because the user's device blocks already live in `input.lua`, and Hyprland 0.56's Lua config doesn't say whether a second `hl.device` block with the same name merges with the first or replaces it. A separate file would duplicate those blocks and depend on that behaviour.

## Consequences

The app has to find the `input` table and the `hl.device({ name = … })` blocks by reading Lua text. An entry it can't find or edit safely is shown greyed out with the reason given, never guessed at.
