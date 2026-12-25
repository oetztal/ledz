# Tasks

## 1. Firmware HTTP API

- [x] 1.1 In `src/WebServerManager.cpp`, include `generated/show_variants.h` and extend `GET /api/shows` so each show object carries a `variants` array with `name`, `label`, and parsed `params` from the generated table (`[]` when the show has no variants, preserving existing order and `name`/`description`); verify `pio run -e adafruit_qtpy_esp32s3_nopsram` builds cleanly and the handler compiles.
- [x] 1.2 In `src/WebServerManager.cpp`, extend the `POST /api/show` handler to accept optional string `variant`, resolve it from `ShowVariants::findByName()`/the show's variant list, and queue the variant's `params_json`; reject empty/unknown variants and `variant` combined with `params` with HTTP 400 JSON errors without queueing; verify the firmware build succeeds and no existing `params`/no-params path is changed.
- [x] 1.3 Update `docs/SHOW_PARAMETERS.md` with `GET /api/shows` variant metadata, `POST /api/show` `variant` usage, error cases, and the distinction from user-defined `/api/presets`; verify the documented curl examples match the implemented payloads/status codes during integration.

## 2. MCP server

- [x] 2.1 In `mcp_server/ledz_mcp/server.py`, add optional `variant` to `set_show` (trim whitespace; reject blank variant; reject combining `variant` and `params`; forward `{"name": ..., "variant": ...}`), keep legacy Solid `{r,g,b}` conversion for `params`, and update the tool/server instructions to distinguish curated show variants from user-defined presets; verify `pytest -q mcp_server/tests` passes existing tests.
- [x] 2.2 Add/extend tests in `mcp_server/tests/test_server.py` covering `set_show` variant forwarding, blank variant rejection, `variant`+`params` rejection without device calls, `list_shows` variant passthrough, unchanged user-preset tool paths, and legacy Solid params conversion; verify `pytest -q mcp_server/tests` passes.
- [x] 2.3 Document variant selection and the curated-vs-user-preset distinction in `mcp_server/README.md`; verify the README examples/description match the implemented `set_show`/`list_shows` contract.

## 3. Integration verification

- [x] 3.1 Run `pio run -e adafruit_qtpy_esp32s3_nopsram` and `pio test -e native`; verify both succeed with no regressions.
- [x] 3.2 Run `pytest -q mcp_server/tests`; verify all MCP server tests pass.
- [ ] 3.3 Against the reachable test device (`http://jungs-leds`) and a local MCP server pointed at it, verify: `GET /api/shows` includes `Solid.variants` with `red` params; `POST /api/show` with `{"name":"Solid","variant":"red"}` results in `GET /api/status` reporting Solid with `{"colors":[[255,0,0]],"gradient":false}`; invalid/empty variant and variant+params return 400 and leave status unchanged; MCP `list_shows` exposes variants and `set_show(..., variant="red")` applies them.

## Workflow follow-up

- Archive the change after review and verification are complete.
