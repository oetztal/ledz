# Tasks

## 1. Christmas show implementation

- [x] 1.1 Add `src/show/Christmas.{h,cpp}` with the four parameters, tempo derivation, injectable clock, phase enum, palette helper, block patterns, and blend buffers per design.md. Verify `pio run -e native` builds.
- [x] 1.2 Add the palette, rotation and frame-boundary cases to a new `test/test_christmas` suite: 66-entry period, exact anchor colours, one-step shift, `rotation_cycles * N` step count, and chunk frame A/B boundaries. Verify `pio test -e native -f test_christmas` passes.
- [x] 1.3 Add fake-clock phase cases to `test/test_christmas`: blend and hold deadlines, chunk A -> hold -> B -> hold, red/green fade targets, full phase repetition, and the all-zero static-palette fallback. Verify `pio test -e native -f test_christmas` passes.
- [x] 1.4 Add parameter parsing and clamping cases to `test/test_christmas`: empty params, full overrides, partial overrides, speed and cycle-count bounds, and ignored unknown fields. Verify `pio test -e native -f test_christmas` passes.

## 2. Factory, manifest, simulator and docs

- [x] 2.1 Register `Christmas` in `src/show/factory/ShowFactory.cpp` with `|` fallbacks matching the manifest, and add it to the show includes. Verify the firmware target builds.
- [x] 2.2 Add the Christmas entry to `scripts/show_variants.json` with a fully materialised default (`speed=5, rotation_cycles=3, chunk_cycles=5, fade_cycles=5`) and Default, Calm, and Fast variants; give Fast `iterations: 5600`. Regenerate the header/JS payload and verify `Christmas.default.params` carries all four keys.
- [x] 2.3 Add the four Christmas keys to `scripts/show_simulator/main.cpp`'s parameter table and verify `pio run -e native_show_sim` then `--list-params Christmas` prints them.
- [x] 2.4 Add Christmas factory cases to `test/test_show_factory` for empty-params defaults, partial overrides, and clamping. Verify `pio test -e native -f test_show_factory` passes.
- [x] 2.5 Document the show in `README.md` (show count and table row) and `docs/SHOW_PARAMETERS.md` (phase description, four parameters, tempo formula, presets). Verify each documented JSON example parses and the docs render with `python3 scripts/build_pages.py --landing`.

## 3. Web UI

- [x] 3.1 In `data/control.html` add the `christmasParams` section with `data-variants-for="Christmas"`, the four inputs, and an Apply button; add the visibility switch case, the `showsWithParams` entry, the apply function, and the load-current-params case. Verify the page compresses and the firmware build succeeds.
- [x] 3.2 Verify the preset selector lists Default, Calm, and Fast from the generated manifest payload, and that selecting Christmas stages configuration without starting the show until Apply is clicked.
- [x] 3.3 Verify an Apply request posts `{"name":"Christmas","params":{"speed":...,"rotation_cycles":...,"chunk_cycles":...,"fade_cycles":...}}` and that reloading the control page repopulates the inputs from the active show.

## 4. Gallery previews

- [x] 4.1 Rebuild the simulator explicitly with `pio run -e native_show_sim` and render the gallery with `python3 scripts/build_pages.py --all docs/show_previews --seed 42`. Verify default, Calm, and Fast Christmas PNGs exist.
- [x] 4.2 Inspect the previews: default/Calm show the candy-cane entry blend and rotation; Fast shows the rotation, chunk blends, and whole-strip fades within its 5600-row timeline. Verify the Fast PNG loads in the gallery index and check its file size is reasonable.

## 5. Integration checks

- [x] 5.1 Run `pio test -e native` across the whole suite and `pio run -e adafruit_qtpy_esp32s3_nopsram`; verify all tests pass and record the RAM/flash usage delta from the build summary.
- [x] 5.2 Run `clang-format -i` on the new C++ files and verify the pre-commit formatting check passes; run `openspec validate add-christmas-show --strict` and verify it passes.
- [ ] 5.3 On a 300-LED device, select Christmas, confirm the entry blend, rotation, block swaps and whole-strip fades match the spec, then switch away and back and verify the strip resumes from the start without stutter or leaked heap.

## Workflow follow-up

- Archive the change with `/opsx:archive` after review and merge.
