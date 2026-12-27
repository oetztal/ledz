# ripple-show Specification

## Purpose

The Ripple show imitates stones thrown into water: random drops send fading
waves in both directions along the strip, modulating a base colour that each
wave can shift slightly.

## Requirements

### Requirement: The strip rests at the base colour

Every pixel SHALL have a local base colour, which starts as exactly the
configured base colour. A pixel not currently displaced by a ripple SHALL show
its local base colour.

#### Scenario: No drops

- **WHEN** the show runs with `probability` 0
- **THEN** every pixel shows the configured base colour on every frame

#### Scenario: Pixels ahead of the wave

- **WHEN** the first ripple has not yet reached a pixel
- **THEN** that pixel shows the configured base colour

#### Scenario: Water calms down again

- **WHEN** all ripples have faded out and no new drop occurs
- **THEN** every pixel holds its local base colour without further change

### Requirement: Wave fronts step the background hue

As a wave front passes a pixel, that pixel's local base hue SHALL turn by
`hue_step` degrees, regardless of the ripple's strength and of the distance
travelled. The steps of successive ripples SHALL add up, within the limit set
by `hue_range`.

#### Scenario: Changed water behind the wave

- **WHEN** a wave front has passed some pixels and not yet reached others
- **THEN** the passed pixels rest at a hue `hue_step` degrees further on, and the others are unchanged

#### Scenario: Soft edge

- **WHEN** a wave front passes a pixel
- **THEN** the pixel's hue turns evenly over the two wavelengths of the wave, not in a single frame

#### Scenario: Only the hue changes

- **WHEN** the local base colour has turned
- **THEN** its largest and smallest channel values equal those of the configured base colour

#### Scenario: Hue step disabled

- **WHEN** `hue_step` is 0
- **THEN** every pixel returns to exactly the configured base colour after each ripple

### Requirement: Hue changes reach the whole strip

A hue change SHALL keep travelling at `speed` to both strip ends, even after
the wave itself has faded at `reach`. At most 64 hue changes SHALL travel at
once; ripples started beyond that limit SHALL leave the hue unchanged.

#### Scenario: Beyond the reach of the wave

- **WHEN** a single ripple's hue change has reached both ends
- **THEN** every pixel has the same new resting colour

#### Scenario: Long run

- **WHEN** the show has run for a long time and no hue change is still travelling
- **THEN** every pixel has the same resting colour

### Requirement: The background hue can stay near the chosen colour

With `hue_range` below 180 the background hue SHALL never be more than
`hue_range` degrees away from the configured base hue. At the limit it SHALL
turn back and swing towards the opposite limit. With `hue_range` 180 the hue
SHALL go round the whole colour wheel without turning back.

#### Scenario: Turning back

- **WHEN** `hue_range` is 20, `hue_step` is 15 and two waves have passed the whole strip
- **THEN** the hue offset is 15 degrees after the first and 10 degrees after the second, on its way back

#### Scenario: Both sides

- **WHEN** the show has run long enough for many waves
- **THEN** the hue has moved to both sides of the base hue and never beyond the limit

#### Scenario: Whole colour wheel

- **WHEN** `hue_range` is 180
- **THEN** the hue keeps turning in one direction

#### Scenario: No range

- **WHEN** `hue_range` is 0
- **THEN** the background keeps the configured base colour whatever `hue_step` is

### Requirement: Drops occur at random

On each frame the show SHALL start a new ripple with the configured
`probability`, at a random position on the strip and with a random strength
between half and full.

#### Scenario: Certain drop

- **WHEN** `probability` is 1 and fewer than the maximum number of ripples are active
- **THEN** each frame starts exactly one new ripple

#### Scenario: Positions stay on the strip

- **WHEN** many ripples have been started
- **THEN** every starting position lies between the first and last pixel

### Requirement: The number of active ripples is bounded

At most 16 ripples SHALL be active at once. A drop that would exceed the limit
SHALL be skipped without disturbing the active ripples.

#### Scenario: Limit reached

- **WHEN** 16 ripples are active and another drop is due
- **THEN** no ripple is added and the 16 active ripples continue unchanged

### Requirement: Ripples travel in both directions

A ripple's front SHALL move away from its starting position by `speed` pixels
per frame in both directions, followed by a train of crests and troughs two
wavelengths long. Waves SHALL run off the strip ends without reflecting.

#### Scenario: Symmetric spread

- **WHEN** a single ripple starts on a pixel far from both ends
- **THEN** pixels at equal distance on either side show equal colours on every frame

#### Scenario: Calm behind the wave

- **WHEN** the front has moved more than two wavelengths away from the start
- **THEN** the starting pixel shows its local base colour again

#### Scenario: Drop near an end

- **WHEN** a wave reaches the end of the strip
- **THEN** it disappears there and nothing travels back

### Requirement: Ripples decay to nothing

A ripple's strength SHALL decrease steadily as its front travels and SHALL be
zero once the front has travelled `reach` pixels, at which point the ripple
ends without a visible jump.

#### Scenario: Weaker with distance

- **WHEN** a single ripple travels outward
- **THEN** its strength on each frame is lower than on the frame before

#### Scenario: Ripple ends

- **WHEN** the front has travelled `reach` pixels
- **THEN** the ripple no longer affects any pixel and frees its slot

### Requirement: Overlapping ripples superpose

Where ripples overlap, their displacements SHALL be added before the base
colour is modulated. The sum, scaled by `intensity`, SHALL be limited to the
range from full trough to full crest.

#### Scenario: Reinforcement

- **WHEN** the crests of two ripples meet at a pixel
- **THEN** the pixel deviates from its local base colour at least as much as for either ripple alone

#### Scenario: Cancellation

- **WHEN** a crest and an equally strong trough meet at a pixel
- **THEN** the pixel shows its local base colour

#### Scenario: Many ripples

- **WHEN** the sum exceeds a full crest or trough
- **THEN** the pixel shows the full crest or trough colour and no channel overflows

### Requirement: Brightness mode varies brightness

In `brightness` mode crests SHALL move the pixel towards the brightest colour
with the same channel ratios as its local base colour, and troughs SHALL move it
towards black.

#### Scenario: Crest and trough

- **WHEN** the base colour is `(10,50,120)` in `brightness` mode
- **THEN** a crest is brighter and a trough darker than the base, with the same hue apart from rounding

#### Scenario: Base already at full brightness

- **WHEN** a channel of the base colour is 255
- **THEN** crests leave the base colour unchanged and troughs still darken it

### Requirement: Chroma mode varies saturation

In `chroma` mode the pixel's largest channel SHALL stay constant. Crests SHALL
move the pixel towards grey of that level, and troughs SHALL move it towards
the fully saturated colour of the same hue.

#### Scenario: Crest and trough

- **WHEN** the base colour is `(10,50,120)` in `chroma` mode with `hue_step` 0
- **THEN** a crest is paler and a trough more saturated than the base, and the blue channel stays 120

#### Scenario: Colourless base

- **WHEN** the base colour is a grey, white or black
- **THEN** every pixel shows the base colour, because there is no hue to vary

### Requirement: Ripple accepts parameters

The show SHALL accept `r`, `g`, `b` (default 10, 50, 120), `mode` (default
`brightness`), `probability` (default 0.02, range 0-1), `speed` (default 0.5,
range 0.05-4), `wavelength` (default 12, range 2-100), `reach` (default 80,
range 1-1000), `intensity` (default 0.8, range 0-1), `hue_step` (default 5,
range -180 to 180) and `hue_range` (default 180, range 0-180). Out-of-range values of the last seven SHALL be clamped.

#### Scenario: Empty parameters

- **WHEN** the show is created with `{}`
- **THEN** all eleven parameters have their default values

#### Scenario: Partial parameters

- **WHEN** the show is created with `{"mode":"chroma","reach":150}`
- **THEN** those two values apply and the others keep their defaults

#### Scenario: Out-of-range values

- **WHEN** the show is created with `{"probability":2,"speed":0,"wavelength":1,"reach":5000,"intensity":-1,"hue_step":400,"hue_range":-5}`
- **THEN** the values used are 1, 0.05, 2, 1000, 0, 180 and 0

#### Scenario: Unknown mode

- **WHEN** `mode` is neither `brightness` nor `chroma`
- **THEN** the show uses `brightness`

### Requirement: Ripple is offered with curated presets

The show SHALL be registered as `Ripple`, and the variants manifest SHALL
contain its complete default parameters and the presets Rain, Pond, Glint and
Tide.
Glint SHALL use `chroma` mode, and Tide SHALL limit the hue range.

#### Scenario: Presets listed

- **WHEN** a client lists the shows and their variants
- **THEN** Ripple appears with Rain, Pond, Glint and Tide, each carrying all eleven parameters

#### Scenario: Reproducible preview

- **WHEN** the simulator renders Ripple twice with the same seed, size and parameters
- **THEN** both outputs are identical

### Requirement: The control page configures Ripple

Selecting Ripple on the control page SHALL show inputs for base colour, mode,
probability, speed, wavelength, reach, intensity, hue step and hue range, and SHALL NOT start the
show until the user applies the parameters.

#### Scenario: Apply

- **WHEN** the user edits the inputs and clicks Apply Parameters
- **THEN** the page posts show `Ripple` with all eleven parameters to `/api/show`

#### Scenario: Reload

- **WHEN** the control page is loaded while Ripple is active
- **THEN** the inputs show the active parameters
