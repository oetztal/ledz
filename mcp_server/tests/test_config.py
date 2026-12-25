import json

import pytest

from ledz_mcp.config import DeviceConfigError, DeviceRegistry


def test_inline_devices_with_default_and_timeout():
    registry = DeviceRegistry.from_env(
        {
            "LEDZ_DEVICES": "living-room=http://ledz-aabbcc.local/, desk=http://192.168.1.50",
            "LEDZ_DEFAULT_DEVICE": "DESK",
            "LEDZ_HTTP_TIMEOUT": "2.5",
        }
    )

    assert registry.default == "desk"
    assert registry.timeout == 2.5
    assert registry.resolve() == registry.resolve("desk")
    assert registry.resolve("Living-Room").url == "http://ledz-aabbcc.local"
    assert registry.as_list() == [
        {"name": "living-room", "url": "http://ledz-aabbcc.local", "default": False},
        {"name": "desk", "url": "http://192.168.1.50", "default": True},
    ]


def test_single_device_is_default():
    registry = DeviceRegistry.from_env({"LEDZ_DEVICES": "http://ledz-aabbcc.local"})

    assert registry.default == "default"
    assert registry.resolve().url == "http://ledz-aabbcc.local"


def test_single_device_url_env():
    registry = DeviceRegistry.from_env({"LEDZ_DEVICE_URL": "http://192.168.1.50"})

    assert registry.resolve().name == "default"


def test_devices_file_config(tmp_path):
    config = tmp_path / "devices.json"
    config.write_text(
        json.dumps(
            {
                "devices": {
                    "porch": "https://porch.example:8443/ledz/",
                    "tree": "http://192.168.1.51",
                },
                "default": "porch",
                "timeout": 8,
            }
        ),
        encoding="utf-8",
    )

    registry = DeviceRegistry.from_env({"LEDZ_DEVICES_FILE": str(config)})

    assert registry.timeout == 8
    assert registry.default == "porch"
    assert registry.resolve().url == "https://porch.example:8443/ledz"


def test_multiple_devices_without_default_require_selection():
    registry = DeviceRegistry.from_env(
        {"LEDZ_DEVICES": "a=http://one.local,b=http://two.local"}
    )

    assert registry.default is None
    with pytest.raises(DeviceConfigError, match="Multiple devices"):
        registry.resolve()
    with pytest.raises(DeviceConfigError, match="Unknown device 'c'"):
        registry.resolve("c")
    assert registry.resolve("b").url == "http://two.local"


@pytest.mark.parametrize(
    ("env", "match"),
    [
        ({}, "No ledz devices configured"),
        ({"LEDZ_DEVICES": "a=http://one.local,a=http://two.local"}, "Duplicate device name"),
        ({"LEDZ_DEVICES": "a=ftp://one.local"}, "must be http"),
        ({"LEDZ_DEVICES": "bad name=http://one.local"}, "Invalid device name"),
        ({"LEDZ_DEVICES": "a=,b=http://two.local"}, "empty URL"),
        ({"LEDZ_DEVICES": "a=http://one.local", "LEDZ_DEFAULT_DEVICE": "missing"}, "not configured"),
        ({"LEDZ_DEVICES": "a=http://one.local", "LEDZ_HTTP_TIMEOUT": "nope"}, "Invalid timeout"),
        ({"LEDZ_DEVICES": "a=http://one.local", "LEDZ_HTTP_TIMEOUT": "0"}, "between 0 and 300"),
        ({"LEDZ_DEVICES": "a=http://one.local,b"}, "must have the form"),
    ],
)
def test_invalid_configuration(env, match):
    with pytest.raises(DeviceConfigError, match=match):
        DeviceRegistry.from_env(env)


def test_devices_and_file_together_is_rejected(tmp_path):
    config = tmp_path / "devices.json"
    config.write_text('{"devices": {"a": "http://one.local"}}', encoding="utf-8")

    with pytest.raises(DeviceConfigError, match="not both"):
        DeviceRegistry.from_env(
            {"LEDZ_DEVICES_FILE": str(config), "LEDZ_DEVICES": "a=http://one.local"}
        )


def test_invalid_devices_file(tmp_path):
    bad_json = tmp_path / "bad.json"
    bad_json.write_text("not json", encoding="utf-8")
    with pytest.raises(DeviceConfigError, match="not valid JSON"):
        DeviceRegistry.from_env({"LEDZ_DEVICES_FILE": str(bad_json)})

    wrong_shape = tmp_path / "shape.json"
    wrong_shape.write_text("[]", encoding="utf-8")
    with pytest.raises(DeviceConfigError, match="'devices' object"):
        DeviceRegistry.from_env({"LEDZ_DEVICES_FILE": str(wrong_shape)})

    missing = tmp_path / "missing.json"
    with pytest.raises(DeviceConfigError, match="Cannot read devices file"):
        DeviceRegistry.from_env({"LEDZ_DEVICES_FILE": str(missing)})
