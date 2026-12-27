# Proposal

## Why

With a hue step, Ripple's background travels round the whole colour wheel and
leaves the colour the user picked. Users who chose a colour for a room want the
gentle change without losing that colour.

## What Changes

- Add a `hue_range` parameter to Ripple: the background hue swings back and
  forth within this many degrees of the base colour.
- The default of 180 keeps the current behaviour.
- Add a Tide preset that shows the limited swing, and a control page input.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

- `ripple-show`: the hue steps are limited by a new parameter, and there is
  one more preset.

## Impact

- `src/show/Ripple.{h,cpp}`, the show factory, manifest, simulator key list,
  control page, tests and `docs/SHOW_PARAMETERS.md`.
- Stored configurations without `hue_range` behave as before.
