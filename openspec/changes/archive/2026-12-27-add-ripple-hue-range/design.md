# Design

## Context

Ripple rebuilds each pixel's hue offset every frame as the settled hue plus the
progress of all travelling hue changes. See `proposal.md` for motivation.

## Goals / Non-Goals

**Goals:** a bounded hue with the same constant step per wave.

**Non-Goals:** a separate centre colour, or easing near the limits.

## Decisions

### Fold the finished offset

The unlimited offset is mapped through a triangle wave with amplitude
`hue_range` and period `4 * hue_range` as the last step per pixel. The mapping
is continuous, so the soft edge of a travelling change stays soft, and every
pixel gets the same mapping, so the strip stays one colour. The settled hue
wraps at that period instead of 360.

**Alternative:** flipping the sign of `hue_step` when the settled hue reaches
the limit. Up to 64 changes may still be under way at that moment, so the hue
would overshoot.

### 180 means no limit

A range of 180 to either side already covers every hue, so the value can stand
for the unlimited trip round the wheel without a separate switch.

## Risks / Trade-offs

- [A `hue_step` larger than `hue_range` jumps between distant hues] → It still
  stays within the limit; the documentation describes both values.
