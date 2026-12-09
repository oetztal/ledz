# Proposal

## Why

ledz has no festive show, and the popular Christmas lightshow from the
102shows project is a natural fit: a red/green candy-cane palette that rotates,
swaps in large blocks, and fades across the whole strip. Its blocking
show-process design cannot be copied directly, but the visual recipe maps
cleanly onto ledz's non-blocking `execute()` loop.

## What Changes

- Add a **Christmas** show that loops forever through three phases:
  rotation of a 66-pixel candy-cane palette, repeated blends between
  alternating 60-pixel red/green blocks, and repeated whole-strip fades
  between warm red and dark green.
- Expose four tunable parameters: `speed`, `rotation_cycles`,
  `chunk_cycles`, and `fade_cycles`. `speed` is a monotonic tempo control;
  its default reproduces the reference show's blend and hold timings.
- Register the show in the show factory, the canonical variants manifest,
  the web UI parameter section, and the show simulator / Pages gallery.
- Add native tests covering the palette, rotation, phase timing, parameter
  clamping, and factory defaults.
- Document the show in the README and `docs/SHOW_PARAMETERS.md`.

## Capabilities

### New Capabilities

- `christmas-show`: the Christmas show's visual phases, its four JSON
  parameters, tempo derivation, persistence, factory integration, and web UI
  controls.

### Modified Capabilities

<!-- None. Adding a new show entry to scripts/show_variants.json, a factory
     registration, a UI parameter section, and a simulator key list follows
     the existing canonical-show-config, show-simulator, and web-ui-controls
     requirements without changing them. -->

## Impact

- New code: `src/show/Christmas.{h,cpp}`.
- Modified: `src/show/factory/ShowFactory.cpp`,
  `scripts/show_variants.json`, `scripts/show_simulator/main.cpp`,
  `data/control.html`, `README.md`, `docs/SHOW_PARAMETERS.md`, and the
  generated gallery under `docs/show_previews/`.
- Tests: a new `test/test_christmas` suite plus Christmas cases in
  `test/test_show_factory`.
- Memory: two `uint32_t` colour buffers for the active blend, about 2.4 KB
  at the default 300 LEDs, freed when the show is replaced.
- Flash: a few KB of show code plus the UI markup; no new dependencies.
