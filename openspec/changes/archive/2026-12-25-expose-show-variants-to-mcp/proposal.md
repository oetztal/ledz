# Proposal

## Why

Curated per-show presets (for example Solid's `red`, `ukraine`, and `rainbow` variants, or Rainbow's `timefreeze`) are already the canonical defaults source in `scripts/show_variants.json` and are consumed by the firmware header, web UI, and touch controller, but neither the HTTP API nor the MCP server exposes them. MCP clients can only discover show names and approximate curated presets by guessing raw JSON parameters, which previously caused silent failures such as setting Solid red with the obsolete `{r,g,b}` form. User-defined device presets (`/api/presets`) are a separate feature and do not cover these curated variants.

## What Changes

- Extend `GET /api/shows` so every show entry includes its curated variants as metadata: the variant name, label, and resolved parameters from the generated `show_variants.h` table. Shows without curated variants return an empty `variants` array.
- Extend `POST /api/show` to accept an optional `variant` key alongside `name`, selecting the matching curated variant's parameters from the generated header. Unknown variants and requests that combine `variant` with `params` are rejected with the existing JSON error envelope.
- Extend the MCP server:
  - `list_shows` continues to proxy `GET /api/shows` and therefore exposes each show's `variants`.
  - `set_show` accepts an optional `variant` argument and forwards it to `POST /api/show`, while preserving the existing `params` path and legacy Solid `{r,g,b}` normalization.
  - Instructions and tool descriptions clarify that curated show variants are distinct from user-defined device presets.
- Update the show-parameter documentation to describe variant selection via the HTTP API and MCP.

Non-goals: no change to user-defined preset endpoints (`/api/presets*`), no change to the web UI (which already embeds `SHOW_VARIANTS_BY_SHOW`), and no change to the touch controller's curated variant table.

## Capabilities

### New Capabilities

- `mcp-server`: MCP tool exposure for discovering curated per-show variants through `list_shows` and selecting them through `set_show`, kept distinct from device-stored user presets.

### Modified Capabilities

- `http-json-api`: `GET /api/shows` exposes curated variant metadata, and `POST /api/show` accepts a `variant` selector resolved from the generated show-variants table.

## Impact

- Firmware: `src/WebServerManager.cpp` (`GET /api/shows`, `POST /api/show`), plus a lookup helper in `src/show/factory/ShowFactory.{h,cpp}` or direct use of the generated `ShowVariants` header.
- MCP server: `mcp_server/ledz_mcp/server.py`, its tests, and `mcp_server/README.md` if needed.
- Docs: `docs/SHOW_PARAMETERS.md`.
- No NVS schema change, no new persisted state, no new background tasks, and backwards-compatible for clients that omit `variant`.
