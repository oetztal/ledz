# christmas-show Specification

## Purpose

The Christmas show provides a festive, endlessly looping red/green lightshow
with a rotating candy-cane palette, alternating block blends, and whole-strip
colour fades, all paced from wall-clock time so it never blocks the LED task.

## Requirements

### Requirement: The show loops through three phases forever

The Christmas show SHALL render an endless sequence of three phases in this
order: palette rotation, chunk-block blends, and whole-strip fades. After the
fade phase it SHALL return to the rotation phase and repeat. The show SHALL
never report itself complete.

#### Scenario: Phase order repeats

- **WHEN** the show has been executed long enough to finish a full fade phase
- **THEN** the next rendered phase is palette rotation again
- **THEN** `isComplete()` remains false throughout

#### Scenario: Show keeps running across many loops

- **WHEN** the show is executed for several complete phase cycles
- **THEN** the phase order repeats without stopping or going blank

### Requirement: The candy-cane palette has a 66-pixel period

The rotation palette SHALL contain 66 entries: 29 pixels of warm red
`(255,20,10)`, the eight ramp entries `(229,45,8)`, `(204,71,7)`, `(180,98,6)`,
`(154,124,5)`, `(129,149,4)`, `(105,176,3)`, `(79,202,2)`, `(54,228,1)`,
21 pixels of dark green `(30,255,0)`, then those eight ramp entries in reverse
order ending with `(229,45,8)`. Palette indices SHALL wrap modulo 66.

#### Scenario: Palette anchors are exact

- **WHEN** the palette is sampled at index 0
- **THEN** the colour is `(255,20,10)`
- **WHEN** the palette is sampled at index 37
- **THEN** the colour is `(30,255,0)`
- **WHEN** the palette is sampled at index 65
- **THEN** the colour is `(229,45,8)`

#### Scenario: Palette wraps from green back to red

- **WHEN** the palette is sampled at index 66
- **THEN** the colour is `(255,20,10)`

#### Scenario: Ramp entries are ordered

- **WHEN** indices 29 through 36 are sampled in order
- **THEN** red decreases monotonically and green increases monotonically

### Requirement: The rotation phase scrolls the palette one pixel per step

The rotation phase SHALL first blend from the current strip state into the
66-entry palette over one blend duration. It SHALL then paint
`palette[(pixel_index + offset) % 66]` for every pixel, advancing `offset` by
one per step. The phase SHALL run exactly `rotation_cycles * N` steps, where
`N` is the strip length, with one step per step interval. A `rotation_cycles`
of zero SHALL skip the phase.

#### Scenario: One step shifts the palette by one pixel

- **WHEN** the strip has been painted at offset `k` and the next step fires
- **THEN** pixel `i` shows the colour that pixel `i + 1` showed at offset `k`

#### Scenario: Step count follows the strip length

- **WHEN** `rotation_cycles` is 3 and the strip has 60 pixels
- **THEN** the rotation phase performs exactly 180 steps before the chunk phase

#### Scenario: Zero rotation cycles skip the phase

- **WHEN** `rotation_cycles` is 0
- **THEN** the show proceeds directly to the chunk phase

### Requirement: The chunk phase blends between alternating 60-pixel blocks

The chunk phase SHALL use a 60-pixel block size and a 120-pixel period. Frame A
SHALL paint `(255,0,0)` where `pixel_index % 120 < 90` and `(0,255,0)`
elsewhere. Frame B SHALL paint `(0,255,0)` where `pixel_index % 120 < 30` and
`(255,0,0)` elsewhere. Each cycle SHALL blend to frame A, hold, blend to frame
B, and hold. The sequence SHALL repeat `chunk_cycles` times, and zero SHALL skip
the phase.

#### Scenario: Frame A block boundaries

- **WHEN** frame A is rendered on a 300-pixel strip
- **THEN** pixels 0 through 89 are `(255,0,0)` and pixels 90 through 119 are
  `(0,255,0)`

#### Scenario: Frame B block boundaries

- **WHEN** frame B is rendered on a 300-pixel strip
- **THEN** pixels 0 through 29 are `(0,255,0)` and pixels 30 through 119 are
  `(255,0,0)`

#### Scenario: Both frames blend and hold

- **WHEN** one chunk cycle runs with a blend duration of 5000 ms and a hold
  duration of 15000 ms
- **THEN** frame A is reached after 5000 ms, held for 15000 ms, frame B is
  reached after another 5000 ms, and held for another 15000 ms

#### Scenario: Zero chunk cycles skip the phase

- **WHEN** `chunk_cycles` is 0
- **THEN** the show proceeds directly to the fade phase

### Requirement: The fade phase blends the whole strip between two colours

The fade phase SHALL blend the entire strip to warm red `(255,20,10)` over one
blend duration, hold it for one hold duration, blend the entire strip to dark
green `(30,255,0)`, and hold it again. The pair SHALL repeat `fade_cycles`
times, and zero SHALL skip the phase.

#### Scenario: Fade colours are reached

- **WHEN** the fade phase reaches the warm-red target
- **THEN** every pixel is `(255,20,10)`
- **WHEN** the fade phase reaches the dark-green target
- **THEN** every pixel is `(30,255,0)`

#### Scenario: Fade cycle repeats

- **WHEN** `fade_cycles` is 5
- **THEN** the strip performs five red-then-green fade pairs before the
  rotation phase begins again

#### Scenario: Zero fade cycles skip the phase

- **WHEN** `fade_cycles` is 0
- **THEN** the show returns directly to the rotation phase

### Requirement: Parameters, defaults, and clamping

The show SHALL accept exactly four parameters: `speed` (integer, default 5,
range 1-10), `rotation_cycles` (integer, default 3, range 0-20), `chunk_cycles`
(integer, default 5, range 0-20), and `fade_cycles` (integer, default 5, range
0-20). Out-of-range values SHALL be clamped to the nearest bound. Unknown JSON
fields SHALL be ignored.

#### Scenario: Empty parameters use defaults

- **WHEN** the show is created with `params_json == "{}"`
- **THEN** `speed` is 5, `rotation_cycles` is 3, `chunk_cycles` is 5, and
  `fade_cycles` is 5

#### Scenario: All parameters override defaults

- **WHEN** the show is created with
  `{"speed":8,"rotation_cycles":2,"chunk_cycles":4,"fade_cycles":1}`
- **THEN** the constructed show uses those four values

#### Scenario: Partial parameters fall back

- **WHEN** the show is created with `{"speed":10}`
- **THEN** `speed` is 10 and the three cycle counts keep their defaults

#### Scenario: Speed is clamped

- **WHEN** `speed` is 0
- **THEN** the show uses speed 1
- **WHEN** `speed` is 99
- **THEN** the show uses speed 10

#### Scenario: Cycle counts are clamped

- **WHEN** `rotation_cycles`, `chunk_cycles`, or `fade_cycles` is negative
- **THEN** the corresponding value is clamped to 0
- **WHEN** any cycle count is greater than 20
- **THEN** the corresponding value is clamped to 20

#### Scenario: Unknown fields are ignored

- **WHEN** the show is created with `{"velocity":3,"merry_go_round":9}`
- **THEN** the show constructs with the default `speed` and cycle counts

### Requirement: Tempo is derived from speed and is monotonic

The show SHALL derive its timings from `speed` in integer milliseconds:
`blend_ms = 25000 / speed`, `hold_ms = 3 * blend_ms`, and
`step_ms = 500 / speed`. Higher `speed` SHALL shorten blends, holds, and
rotation steps; lower `speed` SHALL lengthen them.

#### Scenario: Default tempo matches the reference

- **WHEN** `speed` is 5
- **THEN** `blend_ms` is 5000, `hold_ms` is 15000, and `step_ms` is 100

#### Scenario: Fast tempo

- **WHEN** `speed` is 10
- **THEN** `blend_ms` is 2500, `hold_ms` is 7500, and `step_ms` is 50

#### Scenario: Slow tempo

- **WHEN** `speed` is 2
- **THEN** `blend_ms` is 12500, `hold_ms` is 37500, and `step_ms` is 250

### Requirement: All-zero cycle counts hold the static palette

When `rotation_cycles`, `chunk_cycles`, and `fade_cycles` are all zero, the show
SHALL render the 66-entry palette at offset 0 and hold it without advancing
through phases.

#### Scenario: All phases disabled

- **WHEN** the show is created with all three cycle counts set to 0
- **THEN** every pixel displays `palette[pixel_index % 66]`
- **THEN** no blend, rotation, chunk, or fade progression occurs

### Requirement: Execution is non-blocking and time-paced

Each `execute()` call SHALL return promptly and SHALL NOT sleep or wait inside
the LED task. Phase progress SHALL be paced by elapsed milliseconds rather than
by an assumed iteration count, so a changed device cycle time does not change
the show's tempo.

#### Scenario: No phase advance without elapsed time

- **WHEN** `execute()` is called repeatedly without wall-clock time advancing
- **THEN** the show remains in its current phase and does not jump ahead

#### Scenario: Phase advances when the clock reaches the deadline

- **WHEN** wall-clock time advances by the current blend duration
- **THEN** the blend reaches its target and the next phase or hold begins

### Requirement: Parameters persist across reboots

The four parameters SHALL persist through the existing `params_json` NVS
storage and SHALL be restored when the device boots with Christmas active.

#### Scenario: Parameters restored after reboot

- **WHEN** Christmas is active with `speed=8, rotation_cycles=2,
  chunk_cycles=4, fade_cycles=1` and the device reboots
- **THEN** the show is reconstructed with those same four values

### Requirement: Factory and variants manifest integration

The show SHALL be registered in the show factory under the name `Christmas`.
`scripts/show_variants.json` SHALL contain a `Christmas` entry with a
description, a `default.params` object carrying all four keys, and a `variants`
array. The factory fallbacks SHALL match the manifest default.

#### Scenario: Factory default matches the manifest

- **WHEN** `createShow("Christmas", "{}")` is called
- **THEN** it returns a Christmas show with the manifest default parameters

#### Scenario: Manifest is complete

- **WHEN** `Christmas.default.params` is inspected
- **THEN** it contains `speed`, `rotation_cycles`, `chunk_cycles`, and
  `fade_cycles` with no implicit C++ fallback required

#### Scenario: Curated presets are available

- **WHEN** the manifest's `Christmas.variants` is inspected
- **THEN** it contains at least the Default, Calm, and Fast presets

### Requirement: Web UI exposes the Christmas parameters

The control page SHALL show a Christmas parameter section when Christmas is
selected, with inputs for Speed, Rotation Cycles, Chunk Cycles, and Fade Cycles.
Selecting Christmas SHALL stage parameter configuration rather than starting
the show immediately. The Apply button SHALL POST `{name:"Christmas",
params:{speed, rotation_cycles, chunk_cycles, fade_cycles}}` to `/api/show`.

#### Scenario: Parameter section is shown

- **WHEN** the user selects Christmas from the show dropdown
- **THEN** the Speed, Rotation Cycles, Chunk Cycles, and Fade Cycles inputs are
  visible
- **THEN** the show does not start until the user clicks Apply

#### Scenario: Apply sends the four-parameter payload

- **WHEN** the user sets speed to 8 and clicks Apply Parameters
- **THEN** a `POST /api/show` request carries all four parameter keys
- **THEN** the request body uses the names `speed`, `rotation_cycles`,
  `chunk_cycles`, and `fade_cycles`

#### Scenario: Presets are offered

- **WHEN** the Christmas parameter section is displayed
- **THEN** its preset selector lists the manifest variants for Christmas

### Requirement: Simulator and gallery integration

The show simulator SHALL accept Christmas as a renderable show and SHALL report
its four parameter keys from `--list-params Christmas`. The Pages gallery SHALL
render one preview per manifest variant using the simulator binary, with no
parallel Python re-implementation.

#### Scenario: Simulator lists the parameter keys

- **WHEN** the simulator is invoked with `--list-params Christmas`
- **THEN** it prints `speed`, `rotation_cycles`, `chunk_cycles`, and
  `fade_cycles`

#### Scenario: Simulator renders deterministically

- **WHEN** the simulator renders Christmas twice with the same width,
  iterations, and parameters
- **THEN** both runs produce identical RGB bytes

#### Scenario: Gallery includes all variants

- **WHEN** the gallery is regenerated with `--all`
- **THEN** it contains a Christmas preview for the default and every curated
  variant
