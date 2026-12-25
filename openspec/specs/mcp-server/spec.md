# mcp-server Specification

## Purpose

The ledz MCP server exposes the device HTTP API as MCP tools so LLM clients can discover shows and curated show variants and apply them to configured ledz devices.

## Requirements

### Requirement: list_shows exposes curated show variants

The MCP `list_shows` tool SHALL return each show's curated variants from `GET /api/shows`, including each variant's `name`, `label`, and `params`, alongside the show's existing `name` and `description`. Shows without curated variants SHALL return an empty `variants` array.

#### Scenario: Solid variants are discoverable

- **WHEN** an MCP client calls `list_shows`
- **THEN** the response contains a `Solid` entry with variants including `red` labelled `Red` and `ukraine` labelled `Ukraine flag`
- **THEN** each variant carries its resolved `params` object

#### Scenario: Show without variants returns empty list

- **WHEN** an MCP client calls `list_shows`
- **THEN** the `ColorRun` and `Jump` entries include `"variants": []`

### Requirement: set_show selects a curated variant

The MCP `set_show` tool SHALL accept an optional `variant` argument and forward it as `{"name": <show>, "variant": <variant>}` to `POST /api/show`. Variant names SHALL be trimmed of surrounding whitespace, and an empty or whitespace-only variant SHALL be rejected as a tool error without calling the device.

#### Scenario: Select Solid red variant

- **WHEN** an MCP client calls `set_show` with `name="Solid"` and `variant="red"`
- **THEN** the MCP server sends `POST /api/show` with payload `{"name": "Solid", "variant": "red"}`
- **THEN** the device response is returned to the client

#### Scenario: Empty variant is rejected

- **WHEN** an MCP client calls `set_show` with `name="Solid"` and `variant="  "`
- **THEN** the tool returns an error
- **THEN** no request is sent to the device

### Requirement: set_show rejects combining variant and params

When both `params` and `variant` are supplied to MCP `set_show`, the tool SHALL return a tool error without sending a request to the device. The existing `params` path SHALL remain unchanged, including the conversion of legacy Solid `{r, g, b}` parameters into a `colors` array.

#### Scenario: Variant and params together are rejected

- **WHEN** an MCP client calls `set_show` with `name="Solid"`, `params={"colors":[[255,0,0]]}`, and `variant="red"`
- **THEN** the tool returns an error explaining that only one of `params` or `variant` may be provided
- **THEN** no request is sent to the device

#### Scenario: Existing params path still works

- **WHEN** an MCP client calls `set_show` with `name="Solid"` and `params={"r":255,"g":0,"b":0}`
- **THEN** the MCP server sends `{"name": "Solid", "params": {"colors": [[255, 0, 0]]}}`
- **THEN** the variant argument is not required

### Requirement: MCP documents curated variants as distinct from user presets

The MCP server instructions and `set_show` description SHALL identify curated per-show variants (`variant` / `variants`) as distinct from the device-stored user presets managed by `list_presets`, `save_preset`, `load_preset`, and `delete_preset`. Those preset tools SHALL continue to target `/api/presets` unchanged.

#### Scenario: User preset tools are unaffected

- **WHEN** an MCP client calls `list_presets`
- **THEN** it still requests `GET /api/presets` and returns saved user presets, not curated show variants

#### Scenario: Tool guidance names both concepts

- **WHEN** an MCP client inspects the server instructions or the `set_show` tool description
- **THEN** curated show variants are described as selectable with `variant`
- **THEN** user presets are described as separate saved device presets
