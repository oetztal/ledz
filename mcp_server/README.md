# ledz MCP server

A small [Model Context Protocol](https://modelcontextprotocol.io/) server that
lets LLM clients control one or more [ledz](../README.md) LED controllers over
their HTTP API.

Tools cover status and diagnostics, shows and show parameters, brightness,
strip layout, presets, timers/schedules, OTA updates, and restart. Every tool
takes an optional `device` argument, so one server can manage multiple devices.

## Shows, variants, and presets

`list_shows` proxies the device's `GET /api/shows` and returns each show with
its `name`, `description`, and curated `variants` array. Each variant entry has
a `name`, `label`, and resolved `params`; shows without curated variants return
`"variants": []`.

Apply a curated variant by calling `set_show` with its optional `variant`
argument (the variant name comes from `list_shows`):

```json
{"name": "Solid", "variant": "red"}
```

Those tool arguments are sent to `POST /api/show` as `{"name": "Solid", "variant": "red"}`. For
custom parameters, omit `variant` and pass `params` instead, for example
`{"colors": [[255, 0, 0]]}` for Solid red. Passing both `params` and `variant`,
or a blank `variant`, returns a tool error without contacting the device.
Legacy Solid `{"r": 255, "g": 0, "b": 0}` params are still converted to the
canonical `colors` array.

Curated show variants are built-in, read-only per-show presets defined in
`scripts/show_variants.json`. They are distinct from **user-defined presets**
saved on the device (current show, parameters, and layout), which are managed
with `list_presets`, `get_preset`, `save_preset`, `load_preset`, and
`delete_preset` through `/api/presets` and are not returned by `list_shows`.

### Preset and show state semantics

`load_preset` and `set_show` overlap in what they change, so their tool
descriptions make the choice explicit:

- `load_preset` atomically applies a saved preset, including its show, variant,
  and parameters. After a successful call the device is already in the
  requested state; do not call `set_show` afterward unless intentionally
  changing to a different show or custom parameters.
- `set_show` replaces the device's current show and parameters and overwrites
  any loaded preset. If the user asked for a saved preset, use `load_preset`
  instead.

Every successful `load_preset` or `set_show` returns the effective device state
directly, so callers do not need to poll `get_status` or `list_presets` to
confirm the change:

```json
{
  "device": "wohnzimmer",
  "show": "Starlight",
  "variant": "cool",
  "params": {"probability": 0.1, "r": 80, "g": 160, "b": 255, "length": 100, "fade": 300},
  "active_preset": {"index": 3, "name": "Short Sparks"},
  "changed": true
}
```

Repeating an identical `load_preset` or `set_show` is idempotent and reports
`"changed": false` with the same state. `params` are the normalized, effective
values read back from the device. Calling `set_show` immediately after
`load_preset` to change the state includes a warning that the loaded preset was
replaced.

`list_presets` returns each saved preset with its stable slot `index`, `name`,
`show`, `variant` (or `null`), effective `params`, layout fields when present,
and whether it is currently `active`. Entries are sorted by index and the
top-level `active_preset` identifies the applied preset. `get_preset` returns a
single preset by index or name.

`get_status` reports the canonical `show`, `variant`, effective `params`, and
`active_preset` (the same fields as mutation responses), while preserving the
device's original status fields such as `current_show` and `show_params` as
aliases.

Validation errors are actionable: an unknown show lists the available shows,
an unknown variant lists the valid variants for that show, and passing a saved
preset name as a `variant` points to `load_preset(device=..., name=...)`.
Passing both `variant` and `params` to `set_show` is rejected rather than
silently choosing one.

## Configuration

Devices can be configured with environment variables:

| Variable | Default | Description |
|----------|---------|-------------|
| `LEDZ_DEVICES` | — | Comma-separated `name=url` pairs, e.g. `living-room=http://ledz-aabbcc.local,desk=http://192.168.1.50`. A single bare URL is also accepted and named `default`. |
| `LEDZ_DEVICES_FILE` | — | Path to a JSON devices file (alternative to `LEDZ_DEVICES`). |
| `LEDZ_DEVICE_URL` | — | URL for a single device, named `default`. |
| `LEDZ_DEFAULT_DEVICE` | only device | Device used when a tool call omits `device`. Required when multiple devices are configured and no file default is set. |
| `LEDZ_HTTP_TIMEOUT` | `5` | Timeout in seconds for requests to devices. |
| `LEDZ_MCP_TRANSPORT` | `streamable-http` | `streamable-http`, `stdio`, or `sse`. |
| `LEDZ_MCP_HOST` | `0.0.0.0` | Listen address for HTTP transports. |
| `LEDZ_MCP_PORT` | `8000` | Listen port for HTTP transports. |
| `LEDZ_MCP_PATH` | `/mcp` | Streamable HTTP endpoint path. |
| `LEDZ_MCP_LOG_LEVEL` | `INFO` | Python log level written to stderr. |

The JSON devices file has the same options:

```json
{
  "devices": {
    "living-room": "http://ledz-aabbcc.local",
    "desk": "http://192.168.1.50"
  },
  "default": "living-room",
  "timeout": 5
}
```

Device names are case-insensitive, may contain letters, digits, `.`, `_`, and
`-`. URLs may include a base path when the device is behind a reverse proxy.

## Docker

Build the image:

```sh
docker build -t ledz-mcp mcp_server
```

Run it with environment configuration:

```sh
docker run --rm -p 8000:8000 \
  -e LEDZ_DEVICES="living-room=http://192.168.1.50,desk=http://192.168.1.51" \
  -e LEDZ_DEFAULT_DEVICE=living-room \
  ledz-mcp
```

Or mount a config file:

```sh
docker run --rm -p 8000:8000 \
  -v "$PWD/devices.json:/config/devices.json:ro" \
  -e LEDZ_DEVICES_FILE=/config/devices.json \
  ledz-mcp
```

The MCP endpoint is then `http://localhost:8000/mcp`. A Compose example is in
[`docker-compose.yml`](docker-compose.yml). Pre-built multi-arch images are
published to `ghcr.io/oetztal/ledz-mcp` by the
[`mcp-docker`](../.github/workflows/mcp-docker.yml) workflow on pushes to `main`
and version tags.

> **mDNS inside Docker:** `ledz-xxxxxx.local` hostnames need multicast DNS. On
> Linux, use `network_mode: host` (and no `ports` mapping) if your Docker
> network does not resolve `.local` names. On Docker Desktop, use the device's
> IP address instead. The same applies to the container reaching devices on
> other VLANs/firewalled networks.

### Stdio mode

For hosts that launch MCP servers as a subprocess, run the image with stdio:

```sh
docker run --rm -i \
  -e LEDZ_MCP_TRANSPORT=stdio \
  -e LEDZ_DEVICES="living-room=http://192.168.1.50" \
  ledz-mcp
```

Example host configuration:

```json
{
  "mcpServers": {
    "ledz": {
      "command": "docker",
      "args": [
        "run", "--rm", "-i",
        "-e", "LEDZ_MCP_TRANSPORT=stdio",
        "-e", "LEDZ_DEVICES=living-room=http://192.168.1.50",
        "ghcr.io/oetztal/ledz-mcp:latest"
      ]
    }
  }
}
```

## Local development

```sh
python3 -m venv .venv
.venv/bin/pip install -e ".[dev]"
.venv/bin/pytest
```

Run locally over Streamable HTTP:

```sh
LEDZ_DEVICES="living-room=http://ledz-aabbcc.local" .venv/bin/ledz-mcp
```

Then point an MCP client at `http://localhost:8000/mcp`.
