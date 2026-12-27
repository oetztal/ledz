# Design

## Context

See `proposal.md` for motivation and `specs/ripple-show/spec.md` for the
behaviour contract. `execute()` runs on the LED task about every 10 ms by
default. The existing trail shows (Tunnel, Echo) use `Support::Feedback`,
which stores non-negative light in the range 0 to 1.

## Goals / Non-Goals

**Goals:**

- Smooth sub-pixel motion, no heap allocation per frame.
- Deterministic tests with explicitly placed drops.

**Non-Goals:**

- Reflections at the strip ends, dispersion, or a physical wave simulation.
- Combining brightness and chroma modulation in one mode.
- Adding Ripple to the touch controller's curated cycle.

## Decisions

### 1. Evaluate each ripple as a formula

A ripple is `{origin, front, strength}`; `front` grows by `speed` per frame.
For a pixel at distance `d` from the origin, with `behind = front - d` and
`W = 2 * wavelength`:

```text
height = 0                                            if behind < 0 or behind > W
height = strength * fade * sin(2*pi*behind/wavelength) * (1 - behind/W)
fade   = (1 - front/reach)^2                          ripple is removed at front >= reach
```

A crest leads, followed by weaker troughs and crests. The height is zero at
both edges of the train and `fade` is zero at `reach`, so nothing pops in or
out. Only pixels inside the train are visited.

**Alternatives:** `Support::Feedback` cannot hold negative displacement, and
its repeated resampling blurs crests. A discrete wave equation gives natural
interference and reflections, but its speed is tied to stability limits, and
wavelength and reach could not be set directly.

### 2. Sum heights first, then colour

Heights accumulate in a `std::vector<float>` of strip length, resized only
when the length changes (which also clears the ripples and hue offsets). Each pixel then uses
`h = clamp(intensity * sum, -1, 1)`. Adding signed heights is what makes
cancellation work; blending colours per ripple would not.

### 3. Modulate towards two end colours

Per mode, a pixel blends linearly from its local base (decision 4) to a crest
or trough colour by `|h|`. With `c` a channel of the local base and `max` and
`min` its largest and smallest channels:

| Mode | Crest | Trough |
|---|---|---|
| brightness | `c * 255 / max` | black |
| chroma | `(max, max, max)` | `(c - min) * max / (max - min)` |

If the divisor is zero, the end colour is the base colour; for chroma this
applies to both ends. A black base therefore never lights up. Rotating the hue
leaves `max` and `min` unchanged, so both factors are computed once.

Multiplying the base by `1 + h` was rejected: it clips channels at 255 and
shifts the hue. In chroma mode the crest is the pale end because typical bases
are already saturated, and pale crests look like glints on water.

The default base `(10,50,120)` leaves headroom in both directions.

### 4. Each wave front carries a constant hue step to both ends

Hue fronts live in their own 64-slot array of `{origin, front}`, separate from
the ripples, because they outlive them: a front moves with its ripple but is
kept until it has left both strip ends. Every frame the hue offset of a pixel
is rebuilt as

```text
offset = settled + sum over fronts of hue_step * clamp(behind / W, 0, 1)
```

When a front has passed the whole strip, its step moves into `settled`. The
local base is the configured colour with its hue rotated by `offset`, keeping
`max` and `min`; a grey base has no hue to rotate. If all slots are taken, a
new ripple gets no hue front at all, so a started change always reaches every
pixel. Nothing accumulates per pixel, so rounding errors cannot build up.

**Alternatives:** stopping the step at `reach` was tried. The middle of the
strip is passed more often than the ends, so the hues drift apart and the
background becomes ever finer rainbow stripes within minutes. A random hue per
ripple inside a fixed range was also tried; it was hard to see and left patches
instead of a change moving with the wave.

### 5. Pace by frame

`speed` and `probability` are per frame, as in Tunnel, Echo and Starlight's
probability. At 10 ms per frame the defaults give about two drops per second,
50 pixels per second and a 1.6 s lifetime, so about three ripples overlap in
time. Changing the device cycle time changes the tempo, as for those shows.

### 6. Fixed ripple table and seeded randomness

Ripples live in a 16-slot fixed array; a drop is skipped when it is full.
Randomness comes from `Support::Random`, seeded with `Support::randomSeed()`,
so simulator seeds work. A public `drop(position, strength)` is used by
`execute()` and lets tests place ripples exactly. Each frame advances the
existing ripples, removes finished ones, makes at most one drop, then renders.

### 7. Presets

| Preset | Base | Mode | probability | speed | wavelength | reach | intensity | hue_step |
|---|---|---|---|---|---|---|---|---|
| Default | 10,50,120 | brightness | 0.02 | 0.5 | 12 | 80 | 0.8 | 5 |
| Rain | 20,60,90 | brightness | 0.12 | 0.4 | 6 | 25 | 0.9 | 1 |
| Pond | 0,70,60 | brightness | 0.005 | 0.3 | 24 | 200 | 0.8 | 10 |
| Glint | 10,60,160 | chroma | 0.02 | 0.5 | 12 | 100 | 1.0 | 5 |

`hue_step` is chosen per preset so that the background goes round the colour
wheel in roughly 30 to 90 seconds; Rain has many more drops and needs a
smaller step.

Values may be tuned after looking at the previews; the manifest, factory
fallbacks, UI defaults and docs must then change together.

## Risks / Trade-offs

- [A base at full brightness shows only troughs in brightness mode] →
  Document it and suggest a darker base.
- [Low global brightness hides weak ripples through 8-bit rounding] →
  `intensity` can be raised; the default is already high.
- [With a non-zero `hue_step` the background leaves the chosen colour over
  time] → Intended; documented, and 0 keeps it fixed.
- [Up to 64 hue fronts each visit every pixel, without trigonometry] → Included
  in the device timing check.
- [Worst case is 16 ripples covering the whole strip, one `sinf` per pixel
  and ripple] → Measure on the device; if it exceeds the frame budget, replace
  `sinf` with a small lookup table.
