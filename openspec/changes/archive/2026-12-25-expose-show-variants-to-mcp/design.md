# Design

## Context

See `proposal.md` for motivation. `scripts/gen_show_variants.py` already generates `src/generated/show_variants.h` from `scripts/show_variants.json`; it contains `ShowVariants::ShowEntry` and `Variant` tables plus `findByName()` and `findVariants()`. `ShowFactory` uses the defaults for parameter merging and `TouchController` uses the Solid variant list, while the web UI gets a separate generated JS payload inlined into `control.html`.

`WebServerManager.cpp` currently serves `GET /api/shows` from `ShowController::listShows()` (names and descriptions only) and handles `POST /api/show` by reading `name` and optional `params`, serializing `params` to a string, and queueing it through `ShowController::queueShowChange()`. The MCP server is a thin HTTP proxy in `mcp_server/ledz_mcp/server.py`; `list_shows` proxies `GET /api/shows` and `set_show` proxies `POST /api/show`.

The firmware is memory-constrained (no PSRAM), so new HTTP response data must be transient and small enough to fit the existing heap budget. The full variant response is ~6.5 KB of JSON (compare ~3.7 KB without `params`).

## Goals / Non-Goals

**Goals:**

- Keep `scripts/show_variants.json` / `show_variants.h` as the single source of truth; do not duplicate variant data in MCP or other firmware code.
- Expose curated variants through the existing show endpoints in a backwards-compatible way: old clients omitting `variant` keep working, and existing show fields are preserved.
- Make MCP variant selection a direct `POST /api/show` `variant` field so any HTTP client can use the same mechanism and MCP does not need a cache.
- Keep curated variants clearly separate from user-defined presets (`/api/presets*`).

**Non-Goals:**

- No changes to `GET/POST/DELETE /api/presets*` or preset history/timer actions.
- No changes to the web UI's existing embedded `SHOW_VARIANTS_BY_SHOW` selector or the touch controller.
- No new HTTP endpoint; variant metadata is added to `GET /api/shows`, and selection uses `POST /api/show`.
- No new NVS schema or persisted "current variant" field; selecting a variant persists the resolved parameters in `ShowConfig.params_json` just like explicit `params`.

## Decisions

### `GET /api/shows` returns variants with resolved params

For each show returned by `ShowController::listShows()`, look up `ShowVariants::findByName(showName.c_str())` and add a `variants` array to the show object. Each element is `{"name": ..., "label": ..., "params": {...}}`, with `params` parsed from the generated `params_json` and copied into the response document. Shows without variants (including unknown entries) get `"variants":[]`. Order follows `kShows`/manifest order.

Why include full `params`: clients can inspect exactly what a curated variant does and can still call `set_show` with raw params; the response remains a complete description of the show. The alternative (names/labels only) would be smaller (~3.7 KB vs ~6.5 KB) but forces a second endpoint or client-specific knowledge to know the parameters, and the MCP server should not duplicate the manifest. Peak transient heap for the response document + serialized String is roughly 13–15 KB, which is acceptable for the rare `/api/shows` call on the current ~200 KB RAM budget; no variant data is stored persistently.

### `POST /api/show` accepts `variant` and resolves it before queueing

The handler reads optional `name`, optional `params`, and optional `variant`:

- If `variant` is present: it MUST be a non-empty string; `params` MUST NOT be present at the same time; look up `ShowVariants::findByName(name)` and then match `variant->name` exactly against the generated variant array. On success, pass `variant->params_json` as the `paramsJson` string to `ShowController::queueShowChange()`. On failure (missing show, unknown variant, empty variant, or both `variant` and `params`), return HTTP `400` with `{"success":false,"error":"..."}` and do not queue anything.
- If `variant` is absent: keep the existing path byte-for-byte in behavior (`params` serialized to JSON or `"{}"`; missing `name` remains a `400` `Show name required`).

This places the lookup on Core 0 in the HTTP handler using the read-only `constexpr` generated table (same pattern as `TouchController`), so no new ShowCommand fields or cross-core state are needed. The existing Core 1 `ShowFactory` path receives the resolved params string exactly like an explicit `params` request, including default merging and NVS persistence.

Alternatives considered:

- *Resolve variant in MCP by fetching `/api/shows` and re-sending `params`:* rejected because every MCP call would need two HTTP round trips and clients could bypass the feature; resolving on-device keeps HTTP API, web callers, and MCP consistent.
- *Add `variant` to `ShowCommand` and resolve on Core 1:* rejected as unnecessary cross-core complexity; the table is immutable and available on both cores.
- *New `/api/shows/variants` endpoint:* rejected; `GET /api/shows` is the natural discovery point and adding a field is backwards compatible.

### MCP `set_show` gets a `variant` argument

`set_show(name, params=None, variant=None, device=None)` validates:

- Trim `variant`; if provided and blank, raise `ToolError`.
- If both `params` and `variant` are non-None, raise `ToolError` telling the caller to choose one.
- Forward `{"name": show_name, "variant": variant}` to `POST /api/show`, or the existing `{"name": ..., "params": ...}` path (including Solid legacy `{r,g,b}` conversion).

`list_shows` remains a proxy to `GET /api/shows`, so its structured response automatically includes `variants` without server-side duplication. Tool descriptions/instructions explain that `variant` selects curated manifest presets and `list_presets`/`load_preset` manage user-defined device presets.

### Tests and verification

- MCP tests use `FakeClient` to assert `set_show` forwards `variant`, rejects empty `variant`, rejects `variant` + `params`, and preserves existing params/legacy conversion behavior; `list_shows` proxy test confirms response passthrough.
- Firmware HTTP behavior is verified with the ESP32 build plus live `curl` checks (and via MCP against a device) for `/api/shows` and valid/invalid `POST /api/show` variant requests. No native test harness for AsyncWebServer routes exists; generated-header variant lookup is already covered by the existing show-variant/factory tests.

## Risks / Trade-offs

- **[Risk]** `/api/shows` response grows from ~1.5 KB to ~6.5 KB when variants include params, increasing transient heap on Core 0 → **Mitigation**: the document is local to the request, freed immediately after `send()`, and the device has ample free heap; if measurements show pressure, a follow-up can omit `params` or add a separate endpoint without changing `POST /api/show`.
- **[Risk]** Adding a required exact variant-name match means typos return 400 instead of silently falling back to defaults → that is desired (matches the earlier Solid silent-ignored-params failure class); error message lists/reports the unknown variant.
- **[Risk]** `variant` plus `params` rejection could surprise clients that expected overrides → explicit 400 error and MCP validation make the contract clear; callers can still pass only `params` for custom combinations.
- **[Risk]** Response tests or clients expecting an exact old `/api/shows` JSON body could see the additive `variants` field → additive JSON field is backwards compatible for field-based clients; existing fields `name`/`description` keep the same values.
- **[Risk]** Device firmware must be updated before MCP `variant` calls work on old devices → MCP gets a normal device error (400) surfaced as `ToolError`; clients can continue using `params` on older firmware.

## Migration Plan

Deploy firmware first (or together with MCP). Old MCP/client calls that omit `variant` are unchanged. If rollback is needed, revert the firmware and MCP changes; selecting variants was not persisted as a separate field, so existing NVS `params_json` remains valid. No data migration required.

## Open Questions

None.
