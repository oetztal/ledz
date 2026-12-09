# Design

## Context

See `proposal.md` for motivation and `specs/christmas-show/spec.md` for the
behaviour contract.

ledz calls `Show::execute()` from the LED task every `cycle_time` milliseconds
(10 ms by default), then calls `strip.show()` itself. Nothing inside
`execute()` may sleep or wait. The reference Christmas show in 102shows is a
blocking process: it runs `SmoothBlend.blend()` loops and `sleep()` calls for
minutes. Its visual recipe has to be re-expressed as a state machine.

The reference also hardcodes two patterns that matter for fidelity:

- A 66-entry palette: 29 warm-red pixels, 8 ramp entries to dark green, 21 dark
  green pixels, and 8 ramp entries back toward red.
- A 60-pixel chunk block with a 120-pixel period, alternating between two
  red/green block layouts.

The show must also fit the existing canonical-show-config contract: one
manifest entry supplies the runtime default and curated presets, and the web UI
reads its presets from the generated JS payload.

## Goals / Non-Goals

**Goals:**

- Reproduce the reference's three visual phases and palette exactly.
- Pace every blend, hold and rotation step from wall-clock milliseconds.
- Keep `execute()` allocation-free per frame and non-blocking.
- Make phase timing deterministic in native tests.
- Integrate with the factory, manifest, simulator, gallery, and control page.

**Non-Goals:**

- Adding configurable colours, chunk size, or per-phase durations beyond the
  four parameters.
- Porting the reference's blocking `sleep()` model or its broken
  `whole_blendover` setter.
- Adding Christmas to the touch-controller cycle (Tunnel and Echo are not in
  that curated list either).
- Changing the canonical-show-config, show-simulator, or web-ui-controls
  capabilities.

## Decisions

### 1. Use a phase state machine with an injectable clock

Implement `src/show/Christmas.{h,cpp}` with a private phase enum and explicit
deadlines:

```text
RotationBlend -> Rotation -> ChunkA -> ChunkHoldA -> ChunkB -> ChunkHoldB
      -> FadeRed -> FadeHoldRed -> FadeGreen -> FadeHoldGreen -> repeat
```

Each call to `execute()` reads `now`, advances the current blend's progress,
paints the strip, and starts the next phase when `now` passes the deadline.
The show owns two colour buffers:

- `initial_colors`: snapshot of the strip when a blend starts.
- `target_colors`: the phase's destination palette or block pattern.

Linear RGB interpolation is done in those buffers. Rotation steps paint
`palette[(i + offset) % 66]` directly; holds repaint `target_colors`.

The constructor takes a clock function pointer defaulting to `millis()`.
Native tests pass a fake clock, so they can jump across blends and holds
without sleeping. The factory never passes a clock and therefore uses the
real one.

**Alternative considered:** reuse `Support::SmoothBlend`. It already captures
initial colours and interpolates, but its only time source is global `millis()`
and it calls `strip.show()` on every step. That makes phase timing untestable
without real waiting and duplicates the LED task's `show()`. The small internal
blend keeps timing explicit and leaves `show()` ownership with the LED task.

### 2. Normalise the tempo with one `speed` parameter

The reference's `velocity` makes blends slower while making rotation faster.
That is confusing in a single UI control. Christmas instead derives all three
timings from one monotonic `speed`:

```text
blend_ms = 25000 / speed
hold_ms  = 3 * blend_ms
step_ms  = 500 / speed
```

At default `speed = 5` this reproduces the reference's 5 s blend, 15 s hold and
100 ms rotation step. At `speed = 10` everything is twice as fast for blends
and holds, and rotation steps are 50 ms. Values are integer milliseconds;
odd speeds round down by at most 1 ms per unit, which is invisible at a 10 ms
frame rate.

### 3. Keep the palette, block size, and colours fixed

Only `speed` and the three cycle counts are exposed. The palette, 60-pixel
block size, and the four colours are constants. This preserves the reference
look, keeps the web UI to four inputs, and avoids a large colour-editing
surface with little benefit for a festive show.

### 4. Treat zero cycle counts as phase skips, with one fallback

Each cycle count is clamped to `0..20`. A zero count skips that phase, letting
users run only the block blends or only the fades. If all three are zero, the
show paints offset-0 palette once and holds it, so the strip never goes blank
or spins through empty phases.

### 5. Use manifest-driven defaults and presets

Add a `Christmas` entry to `scripts/show_variants.json`:

- Default: `speed=5, rotation_cycles=3, chunk_cycles=5, fade_cycles=5`
- Calm: `speed=2, rotation_cycles=3, chunk_cycles=3, fade_cycles=3`
- Fast: `speed=10, rotation_cycles=1, chunk_cycles=1, fade_cycles=1`

The factory lambda reads the four keys with `|` fallbacks that match the
manifest. The generated header supplies the runtime default, and the generated
JS payload supplies the preset dropdown.

The Fast preset is also the gallery preview that shows all three phases. At
300 pixels and speed 10 it runs 15 s of rotation + 20 s of chunk blends + 20 s
of fades = 55 s, so it sets `iterations: 5600` (10 ms per row). The default
preview keeps the normal 1000-row show-level setting and captures the entry
blend plus the start of rotation. Calm uses 1500 rows because its slower
12.5 s blend needs more than the default 1000 rows before rotation begins.

### 6. Add deterministic native coverage

Create `test/test_christmas` with a fake clock. The suite covers:

- Palette anchors and wrap.
- One-step rotation shifting and step count.
- Chunk frame boundaries and blend/hold deadlines.
- Fade targets and cycle repetition.
- All-zero fallback.
- Parameter defaults and clamping.

Add factory cases to `test/test_show_factory` that verify the empty-params
defaults and the manifest key set. The simulator's `--list-params` table gets
the four keys; the gallery run confirms the previews.

## Risks / Trade-offs

- **Long default loop** → a full cycle is about 8 minutes at 300 pixels. That is
  faithful to the reference but slow for a quick demo. Mitigation: the Calm and
  Fast presets, plus editable cycle counts, let users shorten it without code
  changes.
- **Tall Fast preview** → 300x5600 PNG is larger than existing previews.
  Mitigation: keep it to one variant; verify the generated PNG size and
  gallery layout during regeneration.
- **Hard-coded palette table** → exact values are duplicated between the show
  and its tests. Mitigation: expose the palette through a small private helper
  that the tests exercise at the anchor indices, and keep the table in one
  place.
- **Integer tempo rounding** → odd speeds produce fractional milliseconds
  truncated to integers. Mitigation: the error is under 1 ms against a 10 ms
  frame clock and does not accumulate across phases because each phase
  restarts from a fresh deadline.
- **Long holds keep the LED task active** → the show never enters power-save
  mode. Mitigation: rendering a static frame is cheap, and the show is intended
  to run continuously; users who want power saving can select a static show.

## Migration Plan

This is additive. No existing show, config key, or API changes. Existing NVS
configs are unaffected until a user selects Christmas. Rollback is removing
the registration and manifest entry; stored Christmas configs are harmless and
fall back to the previous show on downgrade.

## Open Questions

None. The remaining choices (exact preset values, gallery row count) are
documented above and do not change the spec or the task breakdown.
