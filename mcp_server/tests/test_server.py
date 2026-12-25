import asyncio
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


def _registry(default: str | None = "living-room") -> DeviceRegistry:
    return DeviceRegistry(
        {
            "living-room": "http://ledz-aabbcc.local",
            "desk": "http://192.168.1.50",
        },
        default=default,
    )


def call_tool(server, name: str, arguments: dict[str, Any] | None = None):
    async def run():
        async with Client(server) as client:
            return await client.call_tool(name, arguments or {})

    return asyncio.run(run())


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
    device, method, path, payload = fake.calls[0]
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
    device, method, path, payload = fake.calls[0]
    assert device.name == "living-room"
    assert (method, path) == ("POST", "/api/show")
    assert payload == {"name": "Solid", "params": {"colors": [[255, 0, 0]]}}


def test_set_show_converts_lowercase_solid_rgb_params():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(server, "set_show", {"name": " solid ", "params": {"r": 0, "g": 255, "b": 0}})

    _, _, _, payload = fake.calls[0]
    assert payload == {"name": "solid", "params": {"colors": [[0, 255, 0]]}}


def test_set_show_forwards_trimmed_variant():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    result = call_tool(server, "set_show", {"name": " Solid ", "variant": " red "})

    assert not result.is_error
    device, method, path, payload = fake.calls[0]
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


def test_user_preset_tools_target_presets_api():
    fake = FakeClient()
    fake.response = {"presets": [{"index": 0, "name": "party"}]}
    server = create_server(_registry(), fake)

    list_result = call_tool(server, "list_presets")
    assert not list_result.is_error
    assert json.loads(list_result.content[0].text) == fake.response
    call_tool(server, "save_preset", {"name": " party "})
    call_tool(server, "load_preset", {"name": "party"})
    call_tool(server, "delete_preset", {"index": 2})

    assert [(method, path, payload) for _, method, path, payload in fake.calls] == [
        ("GET", "/api/presets", None),
        ("POST", "/api/presets", {"name": "party"}),
        ("POST", "/api/presets/load", {"name": "party"}),
        ("DELETE", "/api/presets", {"index": 2}),
    ]


def test_tool_descriptions_distinguish_variants_from_presets():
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


def test_explicit_device_selection():
    fake = FakeClient()
    server = create_server(_registry(), fake)

    call_tool(server, "set_brightness", {"brightness": 128, "device": "desk"})

    device, method, path, payload = fake.calls[0]
    assert device.name == "desk"
    assert (method, path, payload) == ("POST", "/api/brightness", {"value": 128})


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
    server = create_server(_registry(), fake)

    call_tool(server, "delete_preset", {"name": "party"})

    _, method, path, payload = fake.calls[0]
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
