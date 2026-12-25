import asyncio
import copy
import json
from typing import Any

from mcp import Client

from ledz_mcp.client import LedzError
from ledz_mcp.config import Device, DeviceRegistry
from ledz_mcp.server import create_server


class FakeClient:
    def __init__(self) -> None:
        self.calls: list[tuple[Device, str, str, dict[str, Any] | None]] = []
        self.error: LedzError | None = None
        self.response: dict[str, Any] = {"ok": True}

    def request(self, device, method, path, payload=None):
        self.calls.append((device, method, path, payload))
        if self.error is not None:
            raise self.error
        return self.response


class FakeLedzDevice(FakeClient):
    """Small in-memory ledz device supporting status/show/preset flows."""

    def __init__(self) -> None:
        super().__init__()
        self.shows = [
            {
                "name": "Solid",
                "description": "Static light",
                "variants": [
                    {
                        "name": "red",
                        "label": "Red",
                        "params": {"colors": [[255, 0, 0]], "gradient": False},
                    },
                    {
                        "name": "blue",
                        "label": "Blue",
                        "params": {"colors": [[0, 0, 255]], "gradient": False},
                    },
                ],
            },
            {
                "name": "Starlight",
                "description": "Random stars",
                "variants": [
                    {
                        "name": "cool",
                        "label": "Cool blue sparks",
                        "params": {
                            "probability": 0.1,
                            "r": 80,
                            "g": 160,
                            "b": 255,
                            "length": 100,
                            "fade": 300,
                        },
                    }
                ],
            },
            {"name": "Rainbow", "description": "Spectrum", "variants": []},
            {"name": "ColorRun", "description": "Dots", "variants": []},
        ]
        self.presets = [
            {
                "index": 0,
                "name": "party",
                "show_name": "Solid",
                "params": {"colors": [[0, 0, 255]], "gradient": False},
                "layout_reverse": False,
                "layout_mirror": False,
                "layout_dead_leds": 0,
            },
            {
                "index": 3,
                "name": "Short Sparks",
                "show_name": "Starlight",
                "params": {
                    "probability": 0.1,
                    "r": 80,
                    "g": 160,
                    "b": 255,
                    "length": 100,
                    "fade": 300,
                },
                "layout_reverse": False,
                "layout_mirror": False,
                "layout_dead_leds": 0,
            },
        ]
        self.status = {
            "device_id": "AABBCC",
            "device_name": "ledz",
            "brightness": 128,
            "current_show": "Rainbow",
            "show_params": {},
            "wifi_connected": True,
            "ip_address": "192.168.1.50",
        }

    def _show_variant(self, show_name, variant_name):
        for show in self.shows:
            if show["name"] != show_name:
                continue
            for variant in show["variants"]:
                if variant["name"] == variant_name:
                    return variant
        return None

    def request(self, device, method, path, payload=None):
        self.calls.append((device, method, path, payload))
        if self.error is not None:
            raise self.error

        if (method, path) == ("GET", "/api/shows"):
            return {"shows": copy.deepcopy(self.shows)}
        if (method, path) == ("GET", "/api/presets"):
            return {"presets": copy.deepcopy(self.presets)}
        if (method, path) == ("GET", "/api/status"):
            return copy.deepcopy(self.status)
        if (method, path) == ("POST", "/api/show"):
            show_name = payload["name"]
            if "variant" in payload:
                variant = self._show_variant(show_name, payload["variant"])
                if variant is None:
                    raise LedzError(
                        device.name
                        + f": HTTP 400: Unknown variant '{payload['variant']}' for show '{show_name}'"
                    )
                params = copy.deepcopy(variant["params"])
            else:
                params = copy.deepcopy(payload.get("params", {}))
            self.status["current_show"] = show_name
            self.status["show_params"] = params
            return {"success": True}
        if (method, path) == ("POST", "/api/presets/load"):
            preset = None
            if "index" in payload:
                preset = next((p for p in self.presets if p["index"] == payload["index"]), None)
            else:
                preset = next((p for p in self.presets if p["name"] == payload["name"]), None)
            if preset is None:
                raise LedzError(f"{device.name}: HTTP 404: Preset not found")
            self.status["current_show"] = preset["show_name"]
            self.status["show_params"] = copy.deepcopy(preset["params"])
            return {"success": True, "name": preset["name"], "show_name": preset["show_name"]}
        if (method, path) == ("POST", "/api/presets"):
            name = payload["name"]
            existing = next((p for p in self.presets if p["name"] == name), None)
            if existing is None:
                index = next(i for i in range(8) if all(p["index"] != i for p in self.presets))
                existing = {"index": index, "name": name, "show_name": self.status["current_show"], "params": copy.deepcopy(self.status["show_params"])}
                self.presets.append(existing)
            return {"success": True, "index": existing["index"], "name": name}
        if (method, path) == ("DELETE", "/api/presets"):
            if "index" in payload:
                target = next((p for p in self.presets if p["index"] == payload["index"]), None)
            else:
                target = next((p for p in self.presets if p["name"] == payload["name"]), None)
            if target is None:
                raise LedzError(f"{device.name}: HTTP 404: Preset not found")
            self.presets.remove(target)
            return {"success": True}
        return super().request(device, method, path, payload)


def _registry(default: str | None = "living-room") -> DeviceRegistry:
    return DeviceRegistry(
        {
            "living-room": "http://ledz-aabbcc.local",
            "desk": "http://192.168.1.50",
        },
        default=default,
    )


def _wohnzimmer_registry() -> DeviceRegistry:
    return DeviceRegistry({"wohnzimmer": "http://ledz-wohn.local"}, default="wohnzimmer")


def call_tool(server, name: str, arguments: dict[str, Any] | None = None):
    async def run():
        async with Client(server) as client:
            return await client.call_tool(name, arguments or {})

    return asyncio.run(run())


def tool_payload(result):
    return json.loads(result.content[0].text)


def find_call(
    fake: FakeClient,
    method: str,
    path: str,
) -> tuple[Device, str, str, dict[str, Any] | None]:
    for call in fake.calls:
        if call[1] == method and call[2] == path:
            return call
    raise AssertionError(f"No {method} {path} call in {[(c[1], c[2]) for c in fake.calls]}")


def test_tool_list_contains_core_tools():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    async def run():
        async with Client(server) as client:
            return {tool.name for tool in (await client.list_tools()).tools}

    tools = asyncio.run(run())
    assert {
        "list_devices",
        "get_status",
        "list_shows",
        "set_show",
        "set_brightness",
        "get_layout",
        "set_layout",
        "list_presets",
        "get_preset",
        "save_preset",
        "load_preset",
        "delete_preset",
        "list_timers",
        "set_countdown",
        "set_schedule",
        "pause_timer",
        "cancel_timer",
        "set_timezone",
        "get_ota_status",
        "check_ota_update",
        "install_ota_update",
        "restart_device",
    } <= tools


def test_set_show_uses_default_device_and_forwards_params():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    params = {"colors": [[255, 0, 0]], "gradient": False}
    result = call_tool(server, "set_show", {"name": "Solid", "params": params})

    assert not result.is_error
    device, method, path, payload = find_call(fake, "POST", "/api/show")
    assert device.name == "living-room"
    assert (method, path) == ("POST", "/api/show")
    assert payload == {"name": "Solid", "params": params}


def test_set_show_converts_legacy_solid_rgb_params():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(
        server,
        "set_show",
        {"name": "Solid", "params": {"r": 255, "g": 0, "b": 0}},
    )

    assert not result.is_error
    device, method, path, payload = find_call(fake, "POST", "/api/show")
    assert device.name == "living-room"
    assert (method, path) == ("POST", "/api/show")
    assert payload == {"name": "Solid", "params": {"colors": [[255, 0, 0]]}}


def test_set_show_converts_lowercase_solid_rgb_params():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(server, "set_show", {"name": " solid ", "params": {"r": 0, "g": 255, "b": 0}})

    _, _, _, payload = find_call(fake, "POST", "/api/show")
    assert payload == {"name": "solid", "params": {"colors": [[0, 255, 0]]}}


def test_set_show_forwards_trimmed_variant():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(server, "set_show", {"name": " Solid ", "variant": " red "})

    assert not result.is_error
    device, method, path, payload = find_call(fake, "POST", "/api/show")
    assert device.name == "living-room"
    assert (method, path) == ("POST", "/api/show")
    assert payload == {"name": "Solid", "variant": "red"}


def test_set_show_rejects_blank_variant_without_device_call():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(server, "set_show", {"name": "Solid", "variant": "  "})

    assert result.is_error
    assert "Variant" in result.content[0].text
    assert fake.calls == []


def test_set_show_rejects_variant_and_params_without_device_call():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(
        server,
        "set_show",
        {"name": "Solid", "params": {"colors": [[255, 0, 0]]}, "variant": "red"},
    )

    assert result.is_error
    assert "not both" in result.content[0].text
    assert fake.calls == []


def test_list_shows_passes_through_variants():
    fake = FakeClient()
    fake.response = {
        "shows": [
            {
                "name": "Solid",
                "description": "Static light",
                "variants": [
                    {
                        "name": "red",
                        "label": "Red",
                        "params": {"colors": [[255, 0, 0]], "gradient": False},
                    }
                ],
            },
            {"name": "ColorRun", "description": "Colored dots", "variants": []},
        ]
    }
    server = create_server(_registry(), fake)

    result = call_tool(server, "list_shows")

    assert not result.is_error
    device, method, path, payload = fake.calls[0]
    assert device.name == "living-room"
    assert (method, path, payload) == ("GET", "/api/shows", None)
    assert json.loads(result.content[0].text) == fake.response


def test_list_presets_returns_enriched_entries_in_stable_order():
    fake = FakeLedzDevice()
    # Return slots out of order to prove the MCP server sorts by stable index.
    fake.presets.reverse()
    server = create_server(_wohnzimmer_registry(), fake)

    result = call_tool(server, "list_presets", {"device": "wohnzimmer"})

    assert not result.is_error
    payload = tool_payload(result)
    assert payload["device"] == "wohnzimmer"
    assert payload["active_preset"] is None
    assert [p["index"] for p in payload["presets"]] == [0, 3]
    party, short_sparks = payload["presets"]
    assert party["index"] == 0
    assert party["name"] == "party"
    assert party["show"] == "Solid"
    assert party["variant"] == "blue"
    assert party["params"] == {"colors": [[0, 0, 255]], "gradient": False}
    assert party["active"] is False
    assert short_sparks["index"] == 3
    assert short_sparks["name"] == "Short Sparks"
    assert short_sparks["show"] == "Starlight"
    assert short_sparks["variant"] == "cool"
    assert short_sparks["params"]["length"] == 100
    assert short_sparks["active"] is False

    # A second call preserves the same ordering and indices.
    again = tool_payload(call_tool(server, "list_presets", {"device": "wohnzimmer"}))
    assert [p["index"] for p in again["presets"]] == [0, 3]


def test_get_preset_by_index_and_name():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    by_index = tool_payload(call_tool(server, "get_preset", {"device": "wohnzimmer", "index": 3}))
    by_name = tool_payload(
        call_tool(server, "get_preset", {"device": "wohnzimmer", "name": "Short Sparks"})
    )

    assert by_index == by_name
    assert by_index["device"] == "wohnzimmer"
    assert by_index["index"] == 3
    assert by_index["name"] == "Short Sparks"
    assert by_index["show"] == "Starlight"
    assert by_index["variant"] == "cool"
    assert by_index["params"]["length"] == 100
    assert by_index["active"] is False


def test_load_preset_returns_effective_state_and_get_status_matches():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    loaded = call_tool(
        server,
        "load_preset",
        {"device": "wohnzimmer", "name": "Short Sparks"},
    )
    assert not loaded.is_error
    mutation = tool_payload(loaded)

    assert mutation["device"] == "wohnzimmer"
    assert mutation["show"] == "Starlight"
    assert mutation["variant"] == "cool"
    assert mutation["params"] == {
        "probability": 0.1,
        "r": 80,
        "g": 160,
        "b": 255,
        "length": 100,
        "fade": 300,
    }
    assert mutation["active_preset"] == {"index": 3, "name": "Short Sparks"}
    assert mutation["changed"] is True
    assert not any(method == "POST" and path == "/api/show" for _, method, path, _ in fake.calls)

    status = tool_payload(call_tool(server, "get_status", {"device": "wohnzimmer"}))
    for key in ("device", "show", "variant", "params", "active_preset"):
        assert status[key] == mutation[key]
    assert status["current_show"] == "Starlight"
    assert status["show_params"] == mutation["params"]
    assert status["brightness"] == 128


def test_load_preset_by_index_and_repeat_is_idempotent():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    first = tool_payload(call_tool(server, "load_preset", {"device": "wohnzimmer", "index": 3}))
    assert first["changed"] is True
    load_calls = [c for c in fake.calls if c[1] == "POST" and c[2] == "/api/presets/load"]
    assert len(load_calls) == 1

    second = tool_payload(call_tool(server, "load_preset", {"device": "wohnzimmer", "index": 3}))
    assert second["changed"] is False
    assert second["show"] == first["show"]
    assert second["variant"] == first["variant"]
    assert second["params"] == first["params"]
    assert second["active_preset"] == first["active_preset"]
    load_calls = [c for c in fake.calls if c[1] == "POST" and c[2] == "/api/presets/load"]
    assert len(load_calls) == 1


def test_load_preset_by_name_after_index_is_idempotent():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    tool_payload(call_tool(server, "load_preset", {"device": "wohnzimmer", "index": 3}))
    second = tool_payload(
        call_tool(server, "load_preset", {"device": "wohnzimmer", "name": "Short Sparks"})
    )
    assert second["changed"] is False
    assert second["active_preset"] == {"index": 3, "name": "Short Sparks"}


def test_list_presets_marks_active_preset():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)
    tool_payload(call_tool(server, "load_preset", {"device": "wohnzimmer", "name": "Short Sparks"}))

    payload = tool_payload(call_tool(server, "list_presets", {"device": "wohnzimmer"}))
    assert payload["active_preset"] == {"index": 3, "name": "Short Sparks"}
    assert [p["active"] for p in payload["presets"]] == [False, True]

    preset = tool_payload(call_tool(server, "get_preset", {"device": "wohnzimmer", "index": 3}))
    assert preset["active"] is True


def test_set_show_wrong_variant_lists_variants_and_suggests_load_preset():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    result = call_tool(
        server,
        "set_show",
        {"device": "wohnzimmer", "name": "Starlight", "variant": "Short Sparks"},
    )

    assert result.is_error
    text = result.content[0].text
    assert "Unknown variant" in text
    assert "Valid variants for show 'Starlight': cool" in text
    assert "saved preset" in text
    assert "load_preset" in text
    assert 'name="Short Sparks"' in text
    assert not any(c[1] == "POST" and c[2] == "/api/show" for c in fake.calls)


def test_set_show_unknown_show_lists_available_shows():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    result = call_tool(
        server,
        "set_show",
        {"device": "wohnzimmer", "name": "NoSuchShow", "variant": "red"},
    )

    assert result.is_error
    text = result.content[0].text
    assert "Unknown show" in text
    assert "Solid" in text and "Starlight" in text and "Rainbow" in text
    assert not any(c[1] == "POST" and c[2] == "/api/show" for c in fake.calls)


def test_unknown_preset_name_lists_available_presets():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    result = call_tool(
        server,
        "load_preset",
        {"device": "wohnzimmer", "name": "Missing"},
    )

    assert result.is_error
    text = result.content[0].text
    assert "not found" in text
    assert "0='party'" in text
    assert "3='Short Sparks'" in text
    assert not any(c[1] == "POST" and c[2] == "/api/presets/load" for c in fake.calls)


def test_set_show_returns_effective_state_and_is_idempotent():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)
    params = {"probability": 0.2, "r": 255, "g": 180, "b": 50, "length": 500, "fade": 200}

    first = tool_payload(
        call_tool(
            server,
            "set_show",
            {"device": "wohnzimmer", "name": "Starlight", "params": params},
        )
    )
    assert first["device"] == "wohnzimmer"
    assert first["show"] == "Starlight"
    assert first["variant"] is None
    assert first["params"] == params
    assert first["active_preset"] is None
    assert first["changed"] is True

    second = tool_payload(
        call_tool(
            server,
            "set_show",
            {"device": "wohnzimmer", "name": "Starlight", "params": params},
        )
    )
    assert second["changed"] is False
    assert second["params"] == params
    assert second["show"] == "Starlight"
    assert len([c for c in fake.calls if c[1] == "POST" and c[2] == "/api/show"]) == 1

    status = tool_payload(call_tool(server, "get_status", {"device": "wohnzimmer"}))
    for key in ("device", "show", "variant", "params", "active_preset"):
        assert status[key] == first[key]


def test_set_show_after_load_preset_warns_and_clears_active_preset():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)
    tool_payload(call_tool(server, "load_preset", {"device": "wohnzimmer", "name": "Short Sparks"}))

    result = tool_payload(
        call_tool(
            server,
            "set_show",
            {"device": "wohnzimmer", "name": "Solid", "variant": "red"},
        )
    )
    assert result["changed"] is True
    assert result["active_preset"] is None
    assert "warning" in result
    assert "Short Sparks" in result["warning"]
    assert "load_preset" in result["warning"]
    assert result["params"] == {"colors": [[255, 0, 0]], "gradient": False}


def test_set_show_variant_resolves_and_reports_canonical_state():
    fake = FakeLedzDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    result = tool_payload(
        call_tool(
            server,
            "set_show",
            {"device": "wohnzimmer", "name": " Solid ", "variant": " red "},
        )
    )
    assert result["show"] == "Solid"
    assert result["variant"] == "red"
    assert result["params"] == {"colors": [[255, 0, 0]], "gradient": False}
    assert result["changed"] is True


def test_load_preset_preserves_explicit_variant_metadata_in_status():
    fake = FakeLedzDevice()
    fake.presets[1]["variant"] = "custom-short"
    server = create_server(_wohnzimmer_registry(), fake)

    loaded = tool_payload(
        call_tool(server, "load_preset", {"device": "wohnzimmer", "name": "Short Sparks"})
    )
    assert loaded["variant"] == "custom-short"
    status = tool_payload(call_tool(server, "get_status", {"device": "wohnzimmer"}))
    assert status["variant"] == "custom-short"
    assert status["active_preset"] == {"index": 3, "name": "Short Sparks"}


def test_mutation_reports_device_normalized_params_matching_get_status():
    class RoundingDevice(FakeLedzDevice):
        def request(self, device, method, path, payload=None):
            result = super().request(device, method, path, payload)
            if "show_params" in self.status and isinstance(self.status["show_params"].get("probability"), float):
                self.status["show_params"]["probability"] = round(
                    self.status["show_params"]["probability"], 2
                )
            return result

    fake = RoundingDevice()
    server = create_server(_wohnzimmer_registry(), fake)

    mutation = tool_payload(
        call_tool(
            server,
            "set_show",
            {
                "device": "wohnzimmer",
                "name": "Starlight",
                "params": {
                    "probability": 0.126,
                    "r": 255,
                    "g": 180,
                    "b": 50,
                    "length": 500,
                    "fade": 200,
                },
            },
        )
    )
    status = tool_payload(call_tool(server, "get_status", {"device": "wohnzimmer"}))
    assert mutation["params"]["probability"] == 0.13
    assert status["params"]["probability"] == 0.13
    assert status["params"] == mutation["params"]


def test_tool_descriptions_distinguish_variants_from_presets_and_state_semantics():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    async def run():
        async with Client(server) as client:
            tools = (await client.list_tools()).tools
            return {tool.name: tool.description or "" for tool in tools}

    descriptions = asyncio.run(run())
    assert "variant" in descriptions["list_shows"]
    assert "variant" in descriptions["set_show"]
    assert "preset" in descriptions["set_show"].lower()
    set_show_description = descriptions["set_show"].lower()
    load_preset_description = descriptions["load_preset"].lower()
    assert "overwrites any loaded preset" in set_show_description
    assert "use `load_preset` instead" in set_show_description
    assert "atomically applies a saved preset" in load_preset_description
    assert "do not call `set_show` afterward unless changing to a different show" in load_preset_description
    assert "use `load_preset` instead" in set_show_description
    assert "variant" in descriptions["get_status"].lower()
    assert "active_preset" in descriptions["get_status"]
    assert "params" in descriptions["get_status"].lower()
    assert "index" in descriptions["list_presets"].lower()
    assert "active" in descriptions["list_presets"].lower()
    assert "get_preset" in descriptions["list_presets"]


def test_dangerous_tool_descriptions_require_explicit_request():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    async def run():
        async with Client(server) as client:
            tools = (await client.list_tools()).tools
            return {
                tool.name: " ".join((tool.description or "").lower().split())
                for tool in tools
            }

    descriptions = asyncio.run(run())
    for tool in (
        "set_brightness",
        "set_layout",
        "set_countdown",
        "set_schedule",
        "pause_timer",
        "cancel_timer",
        "set_timezone",
    ):
        assert "only call this when the user explicitly" in descriptions[tool], tool
    assert "does not require changing brightness" in descriptions["set_brightness"]
    assert "recurring schedule/timer" in descriptions["set_schedule"]
    assert "do not follow with brightness, timer, schedule, preset, or layout" in descriptions[
        "set_show"
    ]


def test_explicit_device_selection():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(server, "set_brightness", {"brightness": 128, "device": "desk"})

    device, method, path, payload = fake.calls[0]
    assert device.name == "desk"
    assert (method, path, payload) == ("POST", "/api/brightness", {"value": 128})


def test_device_validation_is_case_insensitive_and_lists_configured_names():
    fake = FakeClient()
    server = create_server(
        DeviceRegistry({"jungs": "http://ledz-jungs.local"}, default="jungs"), fake
    )

    listing = tool_payload(call_tool(server, "list_devices"))
    assert listing["devices"][0]["name"] == "jungs"
    assert listing["default"] == "jungs"

    for device_name in ("jungs", "Jungs"):
        result = call_tool(server, "set_brightness", {"brightness": 1, "device": device_name})
        assert not result.is_error
        assert fake.calls[-1][0].name == "jungs"

    calls_before = len(fake.calls)
    rejected = call_tool(
        server, "set_brightness", {"brightness": 1, "device": "jungs-leds"}
    )
    assert rejected.is_error
    assert "Unknown device" in rejected.content[0].text
    assert "jungs" in rejected.content[0].text
    assert len(fake.calls) == calls_before


def test_multiple_devices_without_default_returns_tool_error():
    fake = FakeClient()
    server = create_server(_registry(default=None), fake)

    result = call_tool(server, "get_status")

    assert result.is_error
    assert "Multiple devices" in result.content[0].text
    assert fake.calls == []


def test_validation_errors_are_tool_errors():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    cases = [
        ("set_brightness", {"brightness": 256}, "brightness"),
        ("set_show", {"name": "  "}, "Show name"),
        ("set_show", {"name": "Solid", "params": {"r": 255, "g": 0}}, "missing: b"),
        (
            "set_show",
            {"name": "Solid", "params": {"colors": [[255, 0, 0]], "r": 255}},
            "not both",
        ),
        (
            "set_show",
            {"name": "Solid", "params": {"r": 256, "g": 0, "b": 0}},
            "between 0 and 255",
        ),
        (
            "set_show",
            {"name": "Solid", "params": {"r": "255", "g": 0, "b": 0}},
            "must be an integer",
        ),
        ("set_layout", {}, "at least one"),
        ("load_preset", {}, "either 'index' or 'name'"),
        (
            "load_preset",
            {"index": 0, "name": "x"},
            "not both",
        ),
        ("set_countdown", {"duration_seconds": 0}, "duration_seconds"),
        ("set_schedule", {"hour": 24, "minute": 0}, "hour"),
        ("set_schedule", {"hour": 8, "minute": 0, "days": []}, "at least one weekday"),
        (
            "set_schedule",
            {"hour": 8, "minute": 0, "days": ["funday"]},
            "Unknown weekday",
        ),
        ("pause_timer", {"index": 12, "paused": True}, "index"),
    ]

    for tool, args, expected in cases:
        result = call_tool(server, tool, args)
        assert result.is_error, tool
        assert expected in result.content[0].text, (tool, result.content[0].text)
    assert fake.calls == []


def test_api_errors_are_tool_errors():
    fake = FakeClient()
    fake.error = LedzError("living-room: HTTP 404: Preset not found")
    server = create_server(_registry(), fake)

    result = call_tool(server, "load_preset", {"name": "missing"})

    assert result.is_error
    assert "Preset not found" in result.content[0].text


def test_user_preset_tools_target_presets_api():
    fake = FakeLedzDevice()
    server = create_server(_registry(), fake)

    list_result = call_tool(server, "list_presets")
    assert not list_result.is_error
    payload = tool_payload(list_result)
    assert [p["name"] for p in payload["presets"]] == ["party", "Short Sparks"]
    assert find_call(fake, "GET", "/api/presets")

    saved = tool_payload(call_tool(server, "save_preset", {"name": " night "}))
    assert saved["name"] == "night"
    assert find_call(fake, "POST", "/api/presets")[3] == {"name": "night"}

    loaded = tool_payload(call_tool(server, "load_preset", {"name": "party"}))
    assert loaded["active_preset"] == {"index": 0, "name": "party"}
    assert find_call(fake, "POST", "/api/presets/load")[3] == {"name": "party"}

    deleted = tool_payload(call_tool(server, "delete_preset", {"name": "night"}))
    assert deleted["deleted"]["name"] == "night"
    assert find_call(fake, "DELETE", "/api/presets")[3] == {"name": "night"}


def test_countdown_action_and_slot():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(
        server,
        "set_countdown",
        {
            "duration_seconds": 600,
            "action": "load_preset",
            "preset_index": 2,
            "index": 4,
        },
    )

    _, method, path, payload = fake.calls[0]
    assert (method, path) == ("POST", "/api/timers/countdown")
    assert payload == {
        "duration": 600,
        "action": 0,
        "preset_index": 2,
        "index": 4,
    }


def test_schedule_days_mask_and_brightness():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(
        server,
        "set_schedule",
        {
            "hour": 18,
            "minute": 30,
            "action": "load_preset",
            "preset_index": 1,
            "days": ["mon", "wed", "Fri"],
            "brightness": 64,
        },
    )

    _, method, path, payload = fake.calls[0]
    assert (method, path) == ("POST", "/api/timers/schedule")
    assert payload == {
        "hour": 18,
        "minute": 30,
        "action": 0,
        "preset_index": 1,
        "days": (1 << 1) | (1 << 3) | (1 << 5),
        "brightness": 64,
    }


def test_delete_preset_uses_delete_method():
    fake = FakeClient()
    fake.response = {"success": True}
    server = create_server(_registry(), fake)

    call_tool(server, "delete_preset", {"name": "party"})

    _, method, path, payload = find_call(fake, "DELETE", "/api/presets")
    assert (method, path, payload) == ("DELETE", "/api/presets", {"name": "party"})


def test_install_ota_force_query():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(server, "install_ota_update", {"force": True})

    _, method, path, payload = fake.calls[0]
    assert (method, path, payload) == ("POST", "/api/ota/update?force=true", None)


def test_list_devices():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(server, "list_devices")

    assert not result.is_error
    payload = json.loads(result.content[0].text)
    assert payload["default"] == "living-room"
    assert [d["name"] for d in payload["devices"]] == ["living-room", "desk"]
