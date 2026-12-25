"""MCP tools exposing the ledz device API."""

from __future__ import annotations

import logging
from typing import Any, Literal

from mcp.server import MCPServer
from mcp.server.mcpserver.exceptions import ToolError

from .client import LedzClient, LedzError
from .config import DeviceConfigError, DeviceRegistry

logger = logging.getLogger(__name__)

_ACTIONS: dict[str, int] = {"load_preset": 0, "turn_off": 1}
_WEEKDAYS: dict[str, int] = {
    "sun": 0,
    "sunday": 0,
    "mon": 1,
    "monday": 1,
    "tue": 2,
    "tuesday": 2,
    "wed": 3,
    "wednesday": 3,
    "thu": 4,
    "thursday": 4,
    "fri": 5,
    "friday": 5,
    "sat": 6,
    "saturday": 6,
}

_INSTRUCTIONS = """\
Controls one or more ledz ESP32 LED controllers over their local HTTP API.
Start with list_devices to see configured device names and which one is the
default. Every tool accepts an optional 'device' name; omit it to use the
default device. Use list_shows to discover available shows, their descriptions,
and their curated variants (each with name, label, and resolved parameters);
use get_status to see the current show, parameters, brightness, and network
state. To apply a curated show variant, call set_show with the show name and
variant name (for example name="Solid", variant="red"). For custom parameters,
pass a JSON object as params; see the ledz docs/SHOW_PARAMETERS.md for
per-show parameter names. Solid takes colors as a list of [r, g, b] triples,
for example {"colors": [[255, 0, 0]]} for red. Curated show variants
(variant/variants) are built-in per-show presets and are distinct from
user-defined presets saved on the device, which are managed with list_presets,
save_preset, load_preset, and delete_preset."""


def _check_index(name: str, value: int, minimum: int, maximum: int) -> None:
    if not minimum <= value <= maximum:
        raise ToolError(f"{name} must be between {minimum} and {maximum}, got {value}")


def _preset_payload(index: int | None, name: str | None) -> dict[str, Any]:
    if index is not None and name is not None:
        raise ToolError("Pass either 'index' or 'name', not both")
    if index is None and name is None:
        raise ToolError("Pass either 'index' or 'name'")
    if index is not None:
        _check_index("index", index, 0, 7)
        return {"index": index}
    assert name is not None
    if not name.strip():
        raise ToolError("Preset name must not be empty")
    return {"name": name.strip()}


def _action_value(action: str) -> int:
    if action not in _ACTIONS:
        raise ToolError(f"action must be 'turn_off' or 'load_preset', got {action!r}")
    return _ACTIONS[action]


def _normalize_solid_params(params: dict[str, Any]) -> dict[str, Any]:
    """Convert legacy Solid {r, g, b} params to the canonical colors array."""
    channels = ("r", "g", "b")
    if not any(channel in params for channel in channels):
        return params
    if "colors" in params:
        raise ToolError("Solid params must use either 'colors' or 'r'/'g'/'b', not both")
    missing = [channel for channel in channels if channel not in params]
    if missing:
        raise ToolError(
            "Solid color params require all of 'r', 'g', and 'b' "
            f"(missing: {', '.join(missing)}); use 'colors': [[r, g, b]] instead"
        )

    rgb: list[int] = []
    for channel in channels:
        value = params[channel]
        if isinstance(value, bool) or not isinstance(value, int):
            raise ToolError(f"Solid color channel {channel!r} must be an integer, got {value!r}")
        _check_index(channel, value, 0, 255)
        rgb.append(value)

    normalized = {key: value for key, value in params.items() if key not in channels}
    normalized["colors"] = [rgb]
    return normalized


def create_server(registry: DeviceRegistry, client: LedzClient) -> MCPServer:
    mcp = MCPServer("ledz", instructions=_INSTRUCTIONS)

    def request(
        device: str | None,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
    ) -> dict[str, Any]:
        try:
            target = registry.resolve(device)
        except DeviceConfigError as exc:
            raise ToolError(str(exc)) from exc
        try:
            return client.request(target, method, path, payload)
        except LedzError as exc:
            raise ToolError(str(exc)) from exc

    @mcp.tool()
    def list_devices() -> dict[str, Any]:
        """List configured ledz devices and identify the default device."""
        return {"default": registry.default, "devices": registry.as_list()}

    @mcp.tool()
    def get_status(device: str | None = None) -> dict[str, Any]:
        """Get a ledz device's status: current show and params, brightness, firmware, and WiFi state."""
        return request(device, "GET", "/api/status")

    @mcp.tool()
    def get_about(device: str | None = None) -> dict[str, Any]:
        """Get diagnostics for a device: chip, memory, flash, runtime stats, and network details."""
        return request(device, "GET", "/api/about")

    @mcp.tool()
    def list_shows(device: str | None = None) -> dict[str, Any]:
        """List the LED shows supported by the device, with names, descriptions, and curated variants.

        Each show carries a variants array whose entries contain a variant name,
        label, and resolved params. Shows without curated variants return an
        empty variants array. Curated variants are distinct from user-defined
        presets on the device (see list_presets).
        """
        return request(device, "GET", "/api/shows")

    @mcp.tool()
    def set_show(
        name: str,
        params: dict[str, Any] | None = None,
        variant: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Switch the device to a show, optionally selecting a curated variant or passing JSON parameters.

        Use variant to apply a curated per-show variant discovered from
        list_shows (for example name="Solid", variant="red"). Pass variant and
        params at most one of the two. For custom parameters, pass params as a
        JSON object (for example Solid takes {"colors": [[255, 0, 0]]} for
        solid red or {"colors": [[255, 0, 0], [0, 0, 255]], "gradient": true}
        for a gradient; MorseCode takes {"message": "HELLO"}). Omitted
        parameters use the show's defaults. Solid also accepts the legacy
        {"r": 255, "g": 0, "b": 0} single-color form, which is converted to a
        colors array. Curated show variants are distinct from user-defined
        device presets managed by list_presets, save_preset, load_preset, and
        delete_preset.
        """
        show_name = name.strip()
        if not show_name:
            raise ToolError("Show name must not be empty")
        if params is not None and variant is not None:
            raise ToolError("Pass either 'params' or 'variant', not both")
        payload: dict[str, Any] = {"name": show_name}
        if variant is not None:
            variant_name = variant.strip()
            if not variant_name:
                raise ToolError("Variant must not be empty")
            payload["variant"] = variant_name
        elif params is not None:
            if show_name.lower() == "solid":
                params = _normalize_solid_params(params)
            payload["params"] = params
        return request(device, "POST", "/api/show", payload)

    @mcp.tool()
    def set_brightness(brightness: int, device: str | None = None) -> dict[str, Any]:
        """Set global LED brightness as an integer from 0 (off) to 255 (maximum)."""
        _check_index("brightness", brightness, 0, 255)
        return request(device, "POST", "/api/brightness", {"value": brightness})

    @mcp.tool()
    def get_layout(device: str | None = None) -> dict[str, Any]:
        """Get the strip layout: reverse, mirror, and dead_leds offset."""
        return request(device, "GET", "/api/layout")

    @mcp.tool()
    def set_layout(
        reverse: bool | None = None,
        mirror: bool | None = None,
        dead_leds: int | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Update strip layout fields. Omitted fields keep their current values.

        dead_leds is the count of dead LEDs at the end; negative values split
        dead LEDs between both ends (see the ledz layout docs).
        """
        payload: dict[str, Any] = {}
        if reverse is not None:
            payload["reverse"] = reverse
        if mirror is not None:
            payload["mirror"] = mirror
        if dead_leds is not None:
            payload["dead_leds"] = dead_leds
        if not payload:
            raise ToolError("Provide at least one of reverse, mirror, or dead_leds")
        return request(device, "POST", "/api/layout", payload)

    @mcp.tool()
    def list_presets(device: str | None = None) -> dict[str, Any]:
        """List saved user-defined presets on the device (distinct from curated show variants)."""
        return request(device, "GET", "/api/presets")

    @mcp.tool()
    def save_preset(name: str, device: str | None = None) -> dict[str, Any]:
        """Save the device's current show, parameters, and layout as a named preset."""
        preset_name = name.strip()
        if not preset_name:
            raise ToolError("Preset name must not be empty")
        return request(device, "POST", "/api/presets", {"name": preset_name})

    @mcp.tool()
    def load_preset(
        index: int | None = None,
        name: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Load a saved preset by slot index (0-7) or by name."""
        return request(device, "POST", "/api/presets/load", _preset_payload(index, name))

    @mcp.tool()
    def delete_preset(
        index: int | None = None,
        name: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Delete a saved preset by slot index (0-7) or by name."""
        return request(device, "DELETE", "/api/presets", _preset_payload(index, name))

    @mcp.tool()
    def list_timers(device: str | None = None) -> dict[str, Any]:
        """List active countdown timers and schedules, including remaining time and pause state."""
        return request(device, "GET", "/api/timers")

    @mcp.tool()
    def set_countdown(
        duration_seconds: int,
        action: Literal["turn_off", "load_preset"] = "turn_off",
        preset_index: int = 0,
        index: int | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Set a one-shot countdown timer (1 second to 7 days) to turn off LEDs or load a preset."""
        _check_index("duration_seconds", duration_seconds, 1, 86400 * 7)
        action_value = _action_value(action)
        _check_index("preset_index", preset_index, 0, 7)
        payload: dict[str, Any] = {
            "duration": duration_seconds,
            "action": action_value,
            "preset_index": preset_index,
        }
        if index is not None:
            _check_index("index", index, 0, 11)
            payload["index"] = index
        return request(device, "POST", "/api/timers/countdown", payload)

    @mcp.tool()
    def set_schedule(
        hour: int,
        minute: int,
        action: Literal["turn_off", "load_preset"] = "turn_off",
        preset_index: int = 0,
        days: list[str] | None = None,
        brightness: int | None = None,
        index: int | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Set or replace a recurring schedule at a local time of day.

        days is an optional list of weekday names such as ["mon", "tue",
        "wed", "thu", "fri"]; omit it to run every day. brightness (0-255) is
        optional and applies only when action is load_preset. Pass index (0-11)
        to update a specific slot; otherwise the first free slot is used.
        """
        _check_index("hour", hour, 0, 23)
        _check_index("minute", minute, 0, 59)
        action_value = _action_value(action)
        _check_index("preset_index", preset_index, 0, 7)

        payload: dict[str, Any] = {
            "hour": hour,
            "minute": minute,
            "action": action_value,
        }
        if action == "load_preset":
            payload["preset_index"] = preset_index
        if days is not None:
            if not days:
                raise ToolError("days must contain at least one weekday")
            mask = 0
            for day in days:
                day_name = day.strip().lower()
                if day_name not in _WEEKDAYS:
                    raise ToolError(
                        f"Unknown weekday {day!r}; use sun, mon, tue, wed, thu, fri, or sat"
                    )
                mask |= 1 << _WEEKDAYS[day_name]
            payload["days"] = mask
        if brightness is not None:
            _check_index("brightness", brightness, 0, 255)
            payload["brightness"] = brightness
        if index is not None:
            _check_index("index", index, 0, 11)
            payload["index"] = index

        return request(device, "POST", "/api/timers/schedule", payload)

    @mcp.tool()
    def pause_timer(index: int, paused: bool, device: str | None = None) -> dict[str, Any]:
        """Pause or resume a schedule in place without deleting it."""
        _check_index("index", index, 0, 11)
        return request(device, "POST", "/api/timers/pause", {"index": index, "paused": paused})

    @mcp.tool()
    def cancel_timer(index: int, device: str | None = None) -> dict[str, Any]:
        """Cancel and clear a timer or schedule slot (index 0-11)."""
        _check_index("index", index, 0, 11)
        return request(device, "DELETE", "/api/timers", {"index": index})

    @mcp.tool()
    def set_timezone(tz: str, device: str | None = None) -> dict[str, Any]:
        """Set the device's POSIX timezone string, e.g. CET-1CEST,M3.5.0,M10.5.0/3."""
        if not tz.strip():
            raise ToolError("Timezone string must not be empty")
        return request(device, "POST", "/api/timers/timezone", {"tz": tz.strip()})

    @mcp.tool()
    def get_ota_status(device: str | None = None) -> dict[str, Any]:
        """Get firmware OTA status: version, update check result, and download/flash progress."""
        return request(device, "GET", "/api/ota/status")

    @mcp.tool()
    def check_ota_update(device: str | None = None) -> dict[str, Any]:
        """Start a background check for a newer firmware release; poll get_ota_status for the result."""
        return request(device, "GET", "/api/ota/check")

    @mcp.tool()
    def install_ota_update(force: bool = False, device: str | None = None) -> dict[str, Any]:
        """Start installing the firmware found by the last check; set force=true to reinstall the same version.

        The device downloads and flashes the update and then restarts. Poll
        get_ota_status to track progress until the device reconnects.
        """
        path = "/api/ota/update?force=true" if force else "/api/ota/update"
        return request(device, "POST", path)

    @mcp.tool()
    def restart_device(device: str | None = None) -> dict[str, Any]:
        """Restart the device. It disconnects briefly while rebooting."""
        return request(device, "POST", "/api/restart")

    return mcp
