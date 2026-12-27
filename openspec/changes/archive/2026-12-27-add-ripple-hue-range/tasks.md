# Tasks

## 1. Hue range

- [x] 1.1 Add `hue_range` to `src/show/Ripple.{h,cpp}` with tests for turning back, staying inside the limit and range 0; verify `pio test -e native -f test_ripple` passes.
- [x] 1.2 Wire it into the factory, manifest (including the Tide preset), simulator key list and `docs/SHOW_PARAMETERS.md`; verify `pio test -e native -f test_show_factory` passes, the documented examples equal the manifest, and the Tide preview stays near the base colour.
- [x] 1.3 Add the control page input; verify in a browser against a stubbed API that Apply posts it and the active value is loaded.

## 2. Integration checks

- [x] 2.1 Verify that the whole native suite, the firmware build, clang-format and `openspec validate --all --strict` pass.
