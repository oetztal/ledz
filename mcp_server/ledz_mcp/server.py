"""MCP tools exposing the ledz device API."""

from __future__ import annotations

import copy
import logging
import math
import time
from typing import Any, Literal

from mcp.server import MCPServer
from mcp.server.mcpserver.exceptions import ToolError

from .client import LedzClient, LedzError
from .config import Device, DeviceConfigError, DeviceRegistry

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
default device.

Use list_shows to discover available shows, their descriptions, and curated
variants (each with name, label, and resolved params). Use get_status to see
the canonical current show, variant, effective params, brightness, network
state, and active_preset (the saved preset name/index currently applied, or
null). list_presets returns each saved preset with its stable index, name,
show, variant, effective params, and active flag; get_preset returns one saved
preset by index or name.

To apply a curated show variant, call set_show with the show name and variant
name (for example name="Solid", variant="red"). set_show replaces the device's
current show and parameters; it overwrites any loaded preset. If the user asked
for a saved preset, use load_preset instead. load_preset atomically applies a
saved preset, including its show, variant, and parameters. After a successful
load_preset call the device is already in the requested state; do not call
set_show afterward unless changing to a different show. Mutation responses
return the effective device state and changed (false for an idempotent no-op),
so callers can verify success without polling get_status or list_presets.

Only perform actions the user explicitly requested. Never create, change, pause,
or cancel timers or schedules, change brightness or layout, or switch presets as
part of setting a show unless the user explicitly asked for that change. Use
the smallest set of calls that satisfies the request, then stop; a successful
mutation response confirms the resulting state without further polling.

For custom parameters, pass a JSON object as params; see the ledz
docs/SHOW_PARAMETERS.md for per-show parameter names. Solid takes colors as a
list of [r, g, b] triples, for example {"colors": [[255, 0, 0]]} for red.
Curated show variants (variant/variants) are built-in per-show presets and are
distinct from user-defined presets saved on the device, which are managed with
list_presets, get_preset, save_preset, load_preset, and delete_preset."""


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


def _normalize_params(show_name: str | None, params: Any) -> dict[str, Any]:
    """Normalize params to the canonical form used by the device."""
    if not isinstance(params, dict):
        return {}
    params = copy.deepcopy(params)
    if (show_name or "").strip().lower() == "solid":
        try:
            return _normalize_solid_params(params)
        except ToolError:
            # Reading state should be tolerant of malformed legacy data.
            return params
    return params


def _value_equal(a: Any, b: Any) -> bool:
    if isinstance(a, bool) or isinstance(b, bool):
        return isinstance(a, bool) and isinstance(b, bool) and a == b
    if isinstance(a, (int, float)) and isinstance(b, (int, float)):
        return math.isclose(float(a), float(b), rel_tol=1e-6, abs_tol=1e-9)
    if isinstance(a, dict) and isinstance(b, dict):
        if set(a) != set(b):
            return False
        return all(_value_equal(a[key], b[key]) for key in a)
    if isinstance(a, list) and isinstance(b, list):
        return len(a) == len(b) and all(_value_equal(x, y) for x, y in zip(a, b))
    return a == b


def _value_subset(subset: Any, superset: Any) -> bool:
    """True if every value in subset is present and equal in superset."""
    if isinstance(subset, dict) and isinstance(superset, dict):
        return all(key in superset and _value_subset(value, superset[key]) for key, value in subset.items())
    return _value_equal(subset, superset)


def _params_equal(a: dict[str, Any], b: dict[str, Any]) -> bool:
    return _value_equal(a, b)


def _variant_index(shows_payload: dict[str, Any] | None) -> dict[str, dict[str, Any]] | None:
    if not isinstance(shows_payload, dict):
        return None
    raw_shows = shows_payload.get("shows")
    if not isinstance(raw_shows, list):
        return None

    index: dict[str, dict[str, Any]] = {}
    for raw_show in raw_shows:
        if not isinstance(raw_show, dict) or not isinstance(raw_show.get("name"), str):
            continue
        show_name = raw_show["name"]
        variants: list[dict[str, Any]] = []
        by_name: dict[str, dict[str, Any]] = {}
        raw_variants = raw_show.get("variants")
        if isinstance(raw_variants, list):
            for raw_variant in raw_variants:
                if not isinstance(raw_variant, dict) or not isinstance(raw_variant.get("name"), str):
                    continue
                params = _normalize_params(show_name, raw_variant.get("params"))
                variant = {
                    "name": raw_variant["name"],
                    "label": raw_variant.get("label"),
                    "params": params,
                }
                variants.append(variant)
                by_name[variant["name"]] = variant
        index[show_name] = {
            "name": show_name,
            "variants": variants,
            "by_name": by_name,
        }
    return index


def _infer_variant(
    show_name: str | None,
    params: dict[str, Any],
    shows_index: dict[str, dict[str, Any]] | None,
) -> str | None:
    if not show_name or shows_index is None:
        return None
    show_entry = shows_index.get(show_name)
    if show_entry is None:
        return None
    for variant in show_entry["variants"]:
        if _params_equal(variant["params"], params):
            return variant["name"]
    return None


def _normalize_preset(
    raw: dict[str, Any],
    fallback_index: int,
    shows_index: dict[str, dict[str, Any]] | None,
) -> dict[str, Any]:
    raw_index = raw.get("index", raw.get("slot"))
    if isinstance(raw_index, bool) or not isinstance(raw_index, int):
        try:
            index = int(raw_index)
        except (TypeError, ValueError):
            index = fallback_index
    else:
        index = raw_index

    name = raw.get("name")
    if not isinstance(name, str):
        name = "" if name is None else str(name)

    show = raw.get("show")
    if not isinstance(show, str):
        show = raw.get("show_name")
    if not isinstance(show, str):
        show = raw.get("current_show")

    raw_params = raw.get("effective_params")
    if not isinstance(raw_params, dict):
        raw_params = raw.get("params")
    if not isinstance(raw_params, dict):
        raw_params = raw.get("show_params")
    if not isinstance(raw_params, dict):
        raw_params = {}
    params = _normalize_params(show, raw_params)

    variant = raw.get("variant")
    if not isinstance(variant, str) or not variant:
        variant = None
    if variant is None and shows_index is not None and show:
        variant = _infer_variant(show, params, shows_index)
    if not params and variant and shows_index is not None and show:
        show_entry = shows_index.get(show)
        if show_entry is not None and variant in show_entry["by_name"]:
            params = copy.deepcopy(show_entry["by_name"][variant]["params"])

    preset: dict[str, Any] = {
        "index": index,
        "name": name,
        "show": show,
        "variant": variant,
        "params": params,
    }
    for key in ("layout_reverse", "layout_mirror", "layout_dead_leds"):
        if key in raw:
            preset[key] = raw[key]
    return preset


def _normalize_presets(
    raw_presets: list[dict[str, Any]] | None,
    shows_index: dict[str, dict[str, Any]] | None,
) -> list[dict[str, Any]] | None:
    if raw_presets is None:
        return None
    presets = [
        _normalize_preset(raw, fallback_index, shows_index)
        for fallback_index, raw in enumerate(raw_presets)
    ]
    # Slot indices are stable identifiers; sort deterministically so the same
    # index always names the same preset across calls.
    presets.sort(key=lambda preset: preset["index"])
    return presets


def _available_presets(presets: list[dict[str, Any]] | None) -> str:
    if not presets:
        return "No presets are saved on the device; use save_preset to create one."
    return "Available presets: " + ", ".join(
        f"{preset['index']}={preset['name']!r}" for preset in presets
    )


def _normalize_active_preset(
    value: Any,
    presets: list[dict[str, Any]] | None = None,
) -> dict[str, Any] | None:
    if value is None:
        return None
    if isinstance(value, dict):
        index = value.get("index")
        name = value.get("name")
        if isinstance(index, bool) or not isinstance(index, int):
            try:
                index = int(index)
            except (TypeError, ValueError):
                index = None
        if isinstance(index, int) and isinstance(name, str):
            return {"index": index, "name": name}
        if isinstance(index, int) and presets:
            for preset in presets:
                if preset["index"] == index:
                    return {"index": preset["index"], "name": preset["name"]}
            return None
        if isinstance(name, str) and presets:
            for preset in presets:
                if preset["name"] == name:
                    return {"index": preset["index"], "name": preset["name"]}
        return None
    if presets:
        if isinstance(value, int) and not isinstance(value, bool):
            for preset in presets:
                if preset["index"] == value:
                    return {"index": preset["index"], "name": preset["name"]}
        if isinstance(value, str):
            for preset in presets:
                if preset["name"] == value:
                    return {"index": preset["index"], "name": preset["name"]}
    return None


def _state_fields(state: dict[str, Any]) -> dict[str, Any]:
    return {
        "show": state.get("show"),
        "variant": state.get("variant"),
        "params": state.get("params", {}),
    }


def _states_equal(a: dict[str, Any], b: dict[str, Any]) -> bool:
    return (
        a.get("show") == b.get("show")
        and a.get("variant") == b.get("variant")
        and _params_equal(a.get("params", {}), b.get("params", {}))
    )


def _derive_active_preset(
    device_name: str,
    state: dict[str, Any],
    presets: list[dict[str, Any]] | None,
    cache: dict[str, dict[str, Any]],
) -> dict[str, Any] | None:
    cached = cache.get(device_name)
    if cached is not None and _states_equal(state, cached["state"]):
        return copy.deepcopy(cached["active_preset"])
    if not presets or state.get("show") is None:
        return None
    variant = state.get("variant")
    params = state.get("params", {})
    for preset in presets:
        if preset.get("show") != state.get("show"):
            continue
        if preset.get("variant") is not None and variant is not None and preset.get("variant") != variant:
            continue
        if _params_equal(preset.get("params", {}), params):
            return {"index": preset["index"], "name": preset["name"]}
    return None


def _canonical_state(
    device: Device,
    status: dict[str, Any],
    shows_index: dict[str, dict[str, Any]] | None,
    presets: list[dict[str, Any]] | None,
    cache: dict[str, dict[str, Any]],
) -> dict[str, Any]:
    state = copy.deepcopy(status) if isinstance(status, dict) else {}

    show = status.get("show")
    if not isinstance(show, str):
        show = status.get("current_show")
    if not isinstance(show, str):
        show = None

    if isinstance(status.get("params"), dict):
        raw_params = status["params"]
    elif isinstance(status.get("show_params"), dict):
        raw_params = status["show_params"]
    else:
        raw_params = {}
    params = _normalize_params(show, raw_params)

    if "variant" in status:
        raw_variant = status.get("variant")
        variant = raw_variant if isinstance(raw_variant, str) and raw_variant else None
    else:
        variant = _infer_variant(show, params, shows_index)
        if variant is None or cache.get(device.name) is not None:
            # Preserve variant metadata from a preset loaded earlier in this
            # process when the device status only exposes show + params.
            cached = cache.get(device.name)
            if cached is not None:
                cached_state = cached.get("state", {})
                cached_variant = cached_state.get("variant")
                if (
                    isinstance(cached_variant, str)
                    and cached_variant
                    and cached_state.get("show") == show
                    and _params_equal(cached_state.get("params", {}), params)
                ):
                    variant = cached_variant

    if "active_preset" in status:
        active_preset = _normalize_active_preset(status.get("active_preset"), presets)
    else:
        active_preset = _derive_active_preset(
            device.name,
            {"show": show, "variant": variant, "params": params},
            presets,
            cache,
        )

    state["device"] = device.name
    state["show"] = show
    state["variant"] = variant
    state["params"] = params
    state["active_preset"] = active_preset
    if "current_show" in status or "show" in status:
        state["current_show"] = show
    if "show_params" in status or "params" in status:
        state["show_params"] = params
    return state


def create_server(registry: DeviceRegistry, client: LedzClient) -> MCPServer:
    mcp = MCPServer("ledz", instructions=_INSTRUCTIONS)

    # Effective state cache: remembers which preset was selected when two
    # presets have identical content, and preserves the distinction between a
    # loaded preset and a set_show override for the lifetime of the process.
    state_cache: dict[str, dict[str, Any]] = {}
    last_mutation: dict[str, dict[str, Any]] = {}

    def resolve(device: str | None) -> Device:
        try:
            return registry.resolve(device)
        except DeviceConfigError as exc:
            raise ToolError(str(exc)) from exc

    def call(
        target: Device,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
    ) -> dict[str, Any]:
        try:
            return client.request(target, method, path, payload)
        except LedzError as exc:
            raise ToolError(str(exc)) from exc

    def try_call(
        target: Device,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
    ) -> dict[str, Any] | None:
        try:
            return call(target, method, path, payload)
        except ToolError as exc:
            logger.debug("Optional %s %s failed on %s: %s", method, path, target.name, exc)
            return None

    def request(
        device: str | None,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
    ) -> dict[str, Any]:
        return call(resolve(device), method, path, payload)

    def fetch_shows(target: Device, optional: bool = False) -> dict[str, dict[str, Any]] | None:
        data = try_call(target, "GET", "/api/shows") if optional else call(target, "GET", "/api/shows")
        return _variant_index(data)

    def fetch_raw_presets(target: Device, optional: bool = False) -> list[dict[str, Any]] | None:
        data = try_call(target, "GET", "/api/presets") if optional else call(target, "GET", "/api/presets")
        if not isinstance(data, dict):
            return None
        raw = data.get("presets")
        if not isinstance(raw, list):
            return None
        return [item for item in raw if isinstance(item, dict)]

    def fetch_status(target: Device) -> dict[str, Any]:
        return call(target, "GET", "/api/status")

    def current_state(
        target: Device,
        shows_index: dict[str, dict[str, Any]] | None,
        presets: list[dict[str, Any]] | None,
        status: dict[str, Any] | None = None,
    ) -> dict[str, Any] | None:
        if status is None:
            status = try_call(target, "GET", "/api/status")
        if not isinstance(status, dict):
            return None
        if "current_show" not in status and "show" not in status:
            return None
        return _canonical_state(target, status, shows_index, presets, state_cache)

    def read_back_state(
        target: Device,
        expected: dict[str, Any],
        shows_index: dict[str, dict[str, Any]] | None,
        presets: list[dict[str, Any]] | None,
    ) -> dict[str, Any] | None:
        last_state: dict[str, Any] | None = None
        for attempt in range(5):
            status = try_call(target, "GET", "/api/status")
            if not isinstance(status, dict) or ("current_show" not in status and "show" not in status):
                return None
            state = _canonical_state(target, status, shows_index, presets, state_cache)
            last_state = state
            if expected.get("show") is None:
                return state
            if state.get("show") != expected.get("show"):
                if attempt < 4:
                    time.sleep(0.02)
                    continue
                return None
            expected_variant = expected.get("variant")
            actual_variant = state.get("variant")
            variant_ok = (
                expected_variant is None
                or actual_variant is None
                or expected_variant == actual_variant
            )
            expected_params = expected.get("params") or {}
            actual_params = state.get("params") or {}
            params_ok = _value_subset(expected_params, actual_params)
            if variant_ok and params_ok:
                return state
            if attempt < 4:
                time.sleep(0.02)
                continue
            # The show transitioned and the device reports canonical values,
            # even if they differ slightly from the requested inputs (for
            # example rounding or normalization). Return what the device uses.
            return state
        return last_state

    def mutation_result(
        target: Device,
        state: dict[str, Any],
        changed: bool,
        warning: str | None = None,
    ) -> dict[str, Any]:
        result = {
            "device": target.name,
            "show": state.get("show"),
            "variant": state.get("variant"),
            "params": state.get("params", {}),
            "active_preset": state.get("active_preset"),
            "changed": changed,
        }
        if warning:
            result["warning"] = warning
        return result

    def update_cache(target: Device, state: dict[str, Any]) -> None:
        state_cache[target.name] = {
            "state": _state_fields(state),
            "active_preset": copy.deepcopy(state.get("active_preset")),
        }

    def find_preset(
        target: Device,
        payload: dict[str, Any],
        presets: list[dict[str, Any]] | None,
        shows_index: dict[str, dict[str, Any]] | None,
        action: str,
    ) -> dict[str, Any] | None:
        if presets is None:
            return None
        if "index" in payload:
            index = payload["index"]
            for preset in presets:
                if preset["index"] == index:
                    return preset
            message = (
                f"Preset index {index} is not defined on device {target.name!r}. "
                f"{_available_presets(presets)} Use list_presets to discover saved presets."
            )
            raise ToolError(message)

        name = payload["name"]
        for preset in presets:
            if preset["name"] == name:
                return preset
        # A caller may have passed a curated show variant where a preset name
        # was expected; point them at the right tool when we can.
        if shows_index is not None:
            for show_name, show_entry in shows_index.items():
                if name in show_entry["by_name"]:
                    raise ToolError(
                        f"Saved preset {name!r} was not found on device {target.name!r}; "
                        f"{name!r} is a curated variant of show {show_name!r}, not a saved preset. "
                        f'Use set_show(device="{target.name}", name="{show_name}", variant="{name}") '
                        f"instead. {_available_presets(presets)}"
                    )
        raise ToolError(
            f"Saved preset {name!r} was not found on device {target.name!r}. "
            f"{_available_presets(presets)} Use list_presets to discover saved presets."
        )

    def preset_matches_state(preset: dict[str, Any], state: dict[str, Any]) -> bool:
        if preset.get("show") != state.get("show"):
            return False
        preset_variant = preset.get("variant")
        state_variant = state.get("variant")
        if preset_variant is not None and state_variant is not None and preset_variant != state_variant:
            return False
        return _params_equal(preset.get("params", {}), state.get("params", {}))

    def preset_id(preset: dict[str, Any]) -> dict[str, Any]:
        return {"index": preset["index"], "name": preset["name"]}

    @mcp.tool()
    def list_devices() -> dict[str, Any]:
        """List configured ledz devices and identify the default device."""
        return {"default": registry.default, "devices": registry.as_list()}

    @mcp.tool()
    def get_status(device: str | None = None) -> dict[str, Any]:
        """Get canonical device status: show, variant, effective params, active preset, brightness, and network state.

        The canonical fields are 'show', 'variant' (curated variant name or
        null), 'params' (effective, normalized parameters), and 'active_preset'
        ({index, name} for the saved preset currently applied, or null). These
        match the fields returned by load_preset and set_show. 'current_show'
        and 'show_params' are retained as aliases of 'show' and 'params'.
        """
        target = resolve(device)
        status = fetch_status(target)
        shows_index = fetch_shows(target, optional=True)
        raw_presets = fetch_raw_presets(target, optional=True)
        presets = _normalize_presets(raw_presets, shows_index)
        return _canonical_state(target, status, shows_index, presets, state_cache)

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
        """Replaces the device's current show and parameters. This overwrites any loaded preset. If the user asked for a saved preset, use `load_preset` instead.

        Use variant to apply a curated per-show variant discovered from
        list_shows (for example name="Solid", variant="red"). variant and params
        are mutually exclusive: pass at most one, never both. For custom
        parameters, pass params as a JSON object (for example Solid takes
        {"colors": [[255, 0, 0]]} for solid red or
        {"colors": [[255, 0, 0], [0, 0, 255]], "gradient": true} for a gradient;
        MorseCode takes {"message": "HELLO"}). Omitted parameters use the
        show's defaults. Solid also accepts the legacy
        {"r": 255, "g": 0, "b": 0} single-color form, which is converted to a
        colors array. Curated show variants are distinct from user-defined
        device presets managed by list_presets, get_preset, save_preset,
        load_preset, and delete_preset.

        Applying the requested show/variant completes the request; do not
        follow with brightness, timer, schedule, preset, or layout changes
        unless the user explicitly requested them. Do not call set_show after
        load_preset unless changing to a different show.

        Returns the resulting effective state (device, show, variant, params,
        active_preset) and changed (false when the state was already active).
        If the value passed as variant is actually a saved preset name, the
        error points to load_preset.
        """
        show_name = name.strip()
        if not show_name:
            raise ToolError("Show name must not be empty")
        if params is not None and variant is not None:
            raise ToolError("Pass either 'params' or 'variant', not both")
        variant_name = variant.strip() if variant is not None else None
        if variant is not None and not variant_name:
            raise ToolError("Variant must not be empty")
        normalized_params = None
        if params is not None:
            normalized_params = (
                _normalize_solid_params(params) if show_name.lower() == "solid" else params
            )

        target = resolve(device)
        shows_index = fetch_shows(target, optional=True)
        raw_presets = fetch_raw_presets(target, optional=True)
        presets = _normalize_presets(raw_presets, shows_index)

        if shows_index is not None:
            show_entry = shows_index.get(show_name)
            if show_entry is None:
                available = ", ".join(shows_index) if shows_index else "(none)"
                raise ToolError(f"Unknown show {show_name!r}. Available shows: {available}")

        payload: dict[str, Any] = {"name": show_name}
        target_params: dict[str, Any] | None = None
        if variant_name is not None:
            if shows_index is not None:
                show_entry = shows_index[show_name]
                matched = show_entry["by_name"].get(variant_name)
                if matched is None:
                    valid = ", ".join(v["name"] for v in show_entry["variants"]) or "(none)"
                    parts = [
                        f"Unknown variant {variant_name!r} for show {show_name!r}. "
                        f"Valid variants for show {show_name!r}: {valid}."
                    ]
                    if presets:
                        matched_preset = next(
                            (p for p in presets if p["name"].lower() == variant_name.lower()),
                            None,
                        )
                        if matched_preset is not None:
                            parts.append(
                                f"{matched_preset['name']!r} is a saved preset name, not a show variant. "
                                f'Use load_preset(device="{target.name}", '
                                f"name=\"{matched_preset['name']}\") instead."
                            )
                    raise ToolError(" ".join(parts))
                target_params = copy.deepcopy(matched["params"])
            payload["variant"] = variant_name
        elif normalized_params is not None:
            target_params = copy.deepcopy(normalized_params)
            payload["params"] = target_params
        elif shows_index is not None:
            # No params/variant supplied: the device uses the show defaults.
            target_params = {}

        if target_params is not None and shows_index is not None and variant_name is None:
            variant_name = _infer_variant(show_name, target_params, shows_index)

        status = try_call(target, "GET", "/api/status")
        before = current_state(target, shows_index, presets, status)
        changed = True
        if before is not None and target_params is not None:
            if before.get("show") == show_name:
                before_variant = before.get("variant")
                variant_ok = variant_name is None or before_variant in (None, variant_name)
                if variant_ok and _params_equal(before.get("params", {}), target_params):
                    changed = False

        if not changed and before is not None:
            state = before
            state["active_preset"] = _derive_active_preset(
                target.name, _state_fields(state), presets, state_cache
            )
            update_cache(target, state)
            return mutation_result(target, state, False)

        data = call(target, "POST", "/api/show", payload)
        expected = {
            "show": show_name,
            "variant": variant_name if variant_name is not None else payload.get("variant"),
            "params": copy.deepcopy(target_params) if target_params is not None else {},
        }
        read_back = read_back_state(target, expected, shows_index, presets)
        if read_back is not None:
            state = read_back
        else:
            state = {
                "device": target.name,
                "show": show_name,
                "variant": expected["variant"],
                "params": expected["params"],
            }
            state["active_preset"] = _derive_active_preset(
                target.name, _state_fields(state), presets, state_cache
            )

        warning: str | None = None
        previous = last_mutation.get(target.name)
        if previous is not None and previous.get("tool") == "load_preset" and changed:
            warning = (
                f"set_show replaced preset {previous.get('name')!r}. "
                "Use load_preset to apply a saved preset without overwriting it."
            )
            logger.warning("%s: %s", target.name, warning)

        update_cache(target, state)
        last_mutation[target.name] = {"tool": "set_show", "state": _state_fields(state)}
        result = mutation_result(target, state, changed, warning)
        if isinstance(data, dict):
            # Preserve any extra response metadata the device provided without
            # overwriting the canonical state fields.
            for key, value in data.items():
                if key not in result and key != "success":
                    result[key] = value
        return result

    @mcp.tool()
    def set_brightness(brightness: int, device: str | None = None) -> dict[str, Any]:
        """Set global LED brightness as an integer from 0 (off) to 255 (maximum).

        Only call this when the user explicitly asks to change brightness.
        Setting a show, variant, or preset does not require changing
        brightness.
        """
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

        Only call this when the user explicitly asks to change strip layout.
        Do not change layout as part of applying a show, variant, or preset
        unless explicitly requested.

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
        """List saved user-defined presets with stable indices, effective state, and active flag.

        Returns device, presets, and active_preset. Each preset entry includes
        its stable 'index' (slot), 'name', 'show', 'variant' (curated variant
        name or null), effective 'params', and whether it is currently 'active'.
        Presets are sorted by index so the same index always refers to the same
        preset across calls. The top-level 'active_preset' ({index, name} or
        null) identifies the currently applied saved preset. Use get_preset to
        fetch one preset's details without listing everything. Saved presets
        are distinct from curated show variants (see list_shows).
        """
        target = resolve(device)
        raw_presets = fetch_raw_presets(target)
        shows_index = fetch_shows(target, optional=True)
        presets = _normalize_presets(raw_presets, shows_index) or []
        status = try_call(target, "GET", "/api/status")
        state = current_state(target, shows_index, presets, status)
        active_preset = state.get("active_preset") if state is not None else None

        entries: list[dict[str, Any]] = []
        for preset in presets:
            entry = copy.deepcopy(preset)
            entry["active"] = active_preset is not None and (
                entry["index"] == active_preset.get("index")
                and entry["name"] == active_preset.get("name")
            )
            entries.append(entry)
        return {
            "device": target.name,
            "presets": entries,
            "active_preset": active_preset,
        }

    @mcp.tool()
    def get_preset(
        index: int | None = None,
        name: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Get one saved preset's details by slot index (0-7) or name.

        Returns the preset's stable index, name, show, variant, effective
        params, active flag, and whether it is currently active, without
        listing every preset. Use list_presets to discover saved presets.
        """
        payload = _preset_payload(index, name)
        target = resolve(device)
        raw_presets = fetch_raw_presets(target)
        shows_index = fetch_shows(target, optional=True)
        presets = _normalize_presets(raw_presets, shows_index)
        preset = find_preset(target, payload, presets, shows_index, "get")
        if preset is None:
            # Device did not return a preset list; fall back to a minimal view.
            if "index" in payload:
                preset = {"index": payload["index"], "name": None, "show": None, "variant": None, "params": {}}
            else:
                preset = {"index": None, "name": payload["name"], "show": None, "variant": None, "params": {}}
        status = try_call(target, "GET", "/api/status")
        state = current_state(target, shows_index, presets, status)
        active_preset = state.get("active_preset") if state is not None else None
        active = active_preset is not None and (
            preset.get("index") == active_preset.get("index")
            and preset.get("name") == active_preset.get("name")
        )
        result = {"device": target.name, **copy.deepcopy(preset), "active": active}
        return result

    @mcp.tool()
    def save_preset(name: str, device: str | None = None) -> dict[str, Any]:
        """Save the device's current show, parameters, and layout as a named preset."""
        preset_name = name.strip()
        if not preset_name:
            raise ToolError("Preset name must not be empty")
        target = resolve(device)
        data = call(target, "POST", "/api/presets", {"name": preset_name})
        # Saving may make the current state match the new preset; drop any
        # cached override so get_status/list_presets can derive it fresh.
        state_cache.pop(target.name, None)
        last_mutation[target.name] = {"tool": "save_preset", "name": preset_name}
        result = dict(data) if isinstance(data, dict) else {}
        result["device"] = target.name
        result["changed"] = True
        return result

    @mcp.tool()
    def load_preset(
        index: int | None = None,
        name: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Atomically applies a saved preset, including its show, variant, and parameters. After a successful call the device is already in the requested state; do not call `set_show` afterward unless changing to a different show.

        Pass either slot index (0-7) or preset name. Returns the resulting
        effective state (device, show, variant, params, active_preset) and
        changed (false when this preset is already active). This overwrites the
        current show/parameters with the preset; use set_show only when
        intentionally configuring a different show or custom parameters.
        """
        payload = _preset_payload(index, name)
        target = resolve(device)
        shows_index = fetch_shows(target, optional=True)
        raw_presets = fetch_raw_presets(target)
        presets = _normalize_presets(raw_presets, shows_index)
        preset = find_preset(target, payload, presets, shows_index, "load")

        status = try_call(target, "GET", "/api/status")
        before = current_state(target, shows_index, presets, status)
        target_active = preset_id(preset) if preset is not None else None
        changed = True
        if before is not None and preset is not None:
            before_active = before.get("active_preset")
            if before_active == target_active:
                changed = False
            elif before_active is None and preset_matches_state(preset, before):
                changed = False

        if not changed and before is not None:
            state = before
            if target_active is not None:
                state["active_preset"] = copy.deepcopy(target_active)
            update_cache(target, state)
            return mutation_result(target, state, False)

        data = call(target, "POST", "/api/presets/load", payload)
        if preset is not None:
            expected = {
                "show": preset.get("show"),
                "variant": preset.get("variant"),
                "params": copy.deepcopy(preset.get("params", {})),
            }
        else:
            # Minimal fallback if the device did not provide a preset list.
            response_show = data.get("show_name") if isinstance(data, dict) else None
            response_name = data.get("name") if isinstance(data, dict) else None
            expected = {
                "show": response_show,
                "variant": None,
                "params": {},
            }
            preset = {
                "index": payload.get("index"),
                "name": response_name or payload.get("name"),
                "show": response_show,
                "variant": None,
                "params": {},
            }
            target_active = preset_id(preset) if preset["index"] is not None or preset["name"] else None

        read_back = read_back_state(target, expected, shows_index, presets)
        if read_back is not None:
            state = read_back
        else:
            state = {
                "device": target.name,
                "show": expected["show"],
                "variant": expected["variant"],
                "params": expected["params"],
            }
        if preset is not None and preset.get("variant"):
            state["variant"] = preset["variant"]
        if target_active is not None:
            state["active_preset"] = copy.deepcopy(target_active)
        else:
            state["active_preset"] = _derive_active_preset(
                target.name, _state_fields(state), presets, state_cache
            )
        update_cache(target, state)
        last_mutation[target.name] = {
            "tool": "load_preset",
            "name": preset.get("name"),
            "state": _state_fields(state),
        }
        return mutation_result(target, state, changed)

    @mcp.tool()
    def delete_preset(
        index: int | None = None,
        name: str | None = None,
        device: str | None = None,
    ) -> dict[str, Any]:
        """Delete a saved preset by slot index (0-7) or name."""
        payload = _preset_payload(index, name)
        target = resolve(device)
        shows_index = fetch_shows(target, optional=True)
        raw_presets = fetch_raw_presets(target)
        presets = _normalize_presets(raw_presets, shows_index)
        preset = find_preset(target, payload, presets, shows_index, "delete")
        data = call(target, "DELETE", "/api/presets", payload)
        if preset is not None:
            cached = state_cache.get(target.name)
            cached_active = cached.get("active_preset") if cached is not None else None
            if cached_active is not None and (
                cached_active.get("index") == preset.get("index")
                and cached_active.get("name") == preset.get("name")
            ):
                state_cache.pop(target.name, None)
        result = dict(data) if isinstance(data, dict) else {}
        result["device"] = target.name
        if preset is not None:
            result["deleted"] = {"index": preset.get("index"), "name": preset.get("name")}
        result["changed"] = True
        return result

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
        """Set a one-shot countdown timer (1 second to 7 days) to turn off LEDs or load a preset.

        Only call this when the user explicitly asks to create a countdown
        timer. Do not create timers when applying a show, variant, or preset.
        """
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

        Only call this when the user explicitly asks to create or modify a
        recurring schedule/timer. Do not use it when applying a show, variant,
        or preset.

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
        """Pause or resume a schedule in place without deleting it.

        Only call this when the user explicitly asks to pause or resume a timer
        or schedule. Do not pause timers when applying a show, variant, or
        preset.
        """
        _check_index("index", index, 0, 11)
        return request(device, "POST", "/api/timers/pause", {"index": index, "paused": paused})

    @mcp.tool()
    def cancel_timer(index: int, device: str | None = None) -> dict[str, Any]:
        """Cancel and clear a timer or schedule slot (index 0-11).

        Only call this when the user explicitly asks to cancel or delete a
        timer or schedule. Do not cancel timers when applying a show, variant,
        or preset.
        """
        _check_index("index", index, 0, 11)
        return request(device, "DELETE", "/api/timers", {"index": index})

    @mcp.tool()
    def set_timezone(tz: str, device: str | None = None) -> dict[str, Any]:
        """Set the device's POSIX timezone string, e.g. CET-1CEST,M3.5.0,M10.5.0/3.

        Only call this when the user explicitly asks to change the timezone.
        Do not change the timezone when applying a show, variant, or preset.
        """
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
