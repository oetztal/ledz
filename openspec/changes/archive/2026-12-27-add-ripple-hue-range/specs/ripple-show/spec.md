# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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
