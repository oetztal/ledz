# Tasks

## 1. Ripple show

- [x] 1.1 Add `src/show/Ripple.{h,cpp}` per design.md (no constructor default arguments, getters for all parameters, public `drop()`); verify `pio run -e native` builds.
- [x] 1.2 Add `test/test_ripple` cases for motion: base colour at rest, symmetry, calm ahead of and behind the wave, steady decay, removal at `reach`, no reflection, and strips of length 1; verify `pio test -e native -f test_ripple` passes.
- [x] 1.3 Add cases for drops and overlap: probability 0 and 1, positions on the strip, 16-ripple limit, reinforcement, cancellation, clamping of large sums, and strip length changes; verify `pio test -e native -f test_ripple` passes.
- [x] 1.4 Add cases for the hue step: same step at every pixel beyond `reach`, soft edge moving with the wave, steps adding up, one background colour in the long run, largest and smallest channel kept, and no change at `hue_step` 0; verify `pio test -e native -f test_ripple` passes.
- [x] 1.5 Add cases for both colour modes, including a full-brightness base, a grey base and a black base; verify `pio test -e native -f test_ripple` passes.

## 2. Factory, manifest, simulator and docs

- [x] 2.1 Register `Ripple` after Echo in `src/show/factory/ShowFactory.cpp`, add it to the expected show list in `test/test_show_factory`, and add cases for defaults, partial parameters, clamping and unknown mode; verify `pio test -e native -f test_show_factory` passes.
- [x] 2.2 Add the Ripple default and the Rain, Pond and Glint presets to `scripts/show_variants.json`, each with all ten parameters; verify the header generator runs and the default equals the factory fallbacks.
- [x] 2.3 Add the ten keys to `scripts/show_simulator/main.cpp`; verify `pio run -e native_show_sim` builds, `--list-params Ripple` prints them, and two renders with the same seed are identical.
- [x] 2.4 Document Ripple in `README.md` (show count and table) and `docs/SHOW_PARAMETERS.md` (behaviour, parameters, presets, full-brightness and grey base notes); verify the JSON examples parse.
- [x] 2.5 Render the four Ripple previews with `scripts/build_pages.py`, check that rings spread in both directions, fade and overlap, and tune the presets if needed; verify manifest, factory, UI and docs still agree.

## 3. Control page

- [x] 3.1 Add the `rippleParams` section to `data/control.html` with `data-variants-for="Ripple"`, its visibility handling, `showsWithParams` entry, `applyRippleParams()` and loading of active parameters; verify the page in a browser against a stubbed API: selecting does not start the show, a preset fills the inputs, and Apply posts all ten parameters.

## 4. Integration checks

- [x] 4.1 Run `pio test -e native` and `pio run -e adafruit_qtpy_esp32s3_nopsram`; verify both succeed and record the flash and RAM change. Result: flash +3,068 bytes (1,431,453 to 1,434,521), static RAM unchanged at 83,664 bytes.
- [x] 4.2 Verify `clang-format` 19.1.7 reports no changes for the C++ files and `openspec validate --all --strict` passes.
- [ ] 4.3 On a device, verify that the presets look smooth and that the average cycle time stays at the configured value with `probability` 1, `wavelength` 100, `reach` 1000 and `speed` 0.5.

## Workflow follow-up

- Archive the change after review and merge.
