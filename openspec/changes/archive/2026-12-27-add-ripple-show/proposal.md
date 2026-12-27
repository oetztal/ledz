# Proposal

## Why

ledz has no calm show built around a colour the user picks. Ripples on a
water surface fit a one-dimensional strip well: stones drop at random, each
sends a fading wave in both directions, and the waves overlap on top of a
base colour.

## What Changes

- Add a **Ripple** show. The strip rests at a base colour; random drops emit
  waves that travel outward in both directions and fade out.
- Ripples modulate the base colour instead of painting over it. A `mode`
  parameter selects **brightness** (lighter crests, darker troughs) or
  **chroma** (paler crests, more saturated troughs).
- Overlapping ripples add up, so they reinforce or cancel each other like
  real waves. The drop probability controls how often that happens.
- Each wave front turns the hue of the background it passes by a small constant
  step and carries that change to both strip ends. The `hue_step` parameter
  sets the step; 0 keeps the base colour fixed.
- Expose ten parameters: `r`, `g`, `b`, `mode`, `probability`, `speed`,
  `wavelength`, `reach`, `intensity` and `hue_step`.
- Add curated presets, control page inputs, simulator support, tests and docs.

## Capabilities

### New Capabilities

- `ripple-show`: the Ripple show's drops, wave propagation and decay,
  superposition, colour modulation modes, parameters and integration.

### Modified Capabilities

<!-- None. The manifest entry, factory registration, simulator key list and
     UI section follow existing requirements without changing them. -->

## Impact

- New code: `src/show/Ripple.{h,cpp}` and `test/test_ripple/`.
- Modified: `src/show/factory/ShowFactory.cpp`, `scripts/show_variants.json`,
  `scripts/show_simulator/main.cpp`, `data/control.html`,
  `test/test_show_factory/test_show_factory.cpp`, `README.md` and
  `docs/SHOW_PARAMETERS.md`.
- Memory: two floats per LED (2.4 KB at 300 LEDs) plus a small fixed ripple
  table, freed when the show is replaced.
- No new dependencies, endpoints or stored settings. The MCP server and touch
  controller need no code changes.
