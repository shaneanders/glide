# Profiles store physical Input Speed and Gain; DPI belongs to the Input Entry

libinput's custom curve takes evenly spaced output speeds in device units per millisecond, so its numbers depend on the mouse's DPI. A Profile instead stores free Points of Input Speed (inches per second) against Gain, and each Input Entry has its own DPI, which the app keeps in its own settings. Apply converts the Points into a Libinput Curve of at most 64 samples. We did this so one Profile, especially a macOS replica measured on another machine, feels the same on any mouse, and so curves imported from other systems keep their unevenly spaced breakpoints.

## Considered Options

- Snapping Points to step-sized columns, so the grid maps 1:1 onto libinput. We rejected it because it distorts curves taken from macOS and Windows.
- Storing raw libinput values in the Profile. We rejected it because the Profile would then only fit one DPI.
