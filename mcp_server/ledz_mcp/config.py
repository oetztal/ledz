"""Device registry configuration for the ledz MCP server."""

from __future__ import annotations

import json
import os
import re
from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from urllib.parse import urlsplit, urlunsplit

_NAME_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]*$")
_DEFAULT_TIMEOUT = 5.0


class DeviceConfigError(ValueError):
    """Raised when the device configuration is missing or invalid."""


@dataclass(frozen=True)
class Device:
    name: str
    url: str


def _normalize_url(name: str, url: str) -> str:
    url = url.strip()
    if not url:
        raise DeviceConfigError(f"Device {name!r} has an empty URL")
    parts = urlsplit(url)
    if parts.scheme not in ("http", "https") or not parts.netloc:
        raise DeviceConfigError(f"Device {name!r} URL must be http:// or https://, got {url!r}")
    if parts.query or parts.fragment:
        raise DeviceConfigError(f"Device {name!r} URL must not contain a query or fragment")
    path = parts.path.rstrip("/")
    return urlunsplit((parts.scheme, parts.netloc, path, "", ""))


def _parse_timeout(value: object, source: str) -> float:
    try:
        timeout = float(value)
    except (TypeError, ValueError) as exc:
        raise DeviceConfigError(f"Invalid timeout in {source}: {value!r}") from exc
    if not 0 < timeout <= 300:
        raise DeviceConfigError(f"Timeout in {source} must be between 0 and 300 seconds, got {value!r}")
    return timeout


def _parse_inline_devices(raw: str) -> dict[str, str]:
    entries = [entry.strip() for entry in raw.split(",") if entry.strip()]
    if not entries:
        raise DeviceConfigError("LEDZ_DEVICES is empty")

    devices: dict[str, str] = {}
    for entry in entries:
        if "=" in entry:
            name, url = entry.split("=", 1)
        elif len(entries) == 1:
            name, url = "default", entry
        else:
            raise DeviceConfigError(
                f"LEDZ_DEVICES entry {entry!r} must have the form name=http://host; "
                "a bare URL is only allowed when configuring a single device"
            )
        name = name.strip()
        if any(existing.lower() == name.lower() for existing in devices):
            raise DeviceConfigError(f"Duplicate device name {name!r} (names are case-insensitive)")
        devices[name] = url.strip()
    return devices


class DeviceRegistry:
    """Resolved set of ledz devices, with optional default and timeout."""

    def __init__(
        self,
        devices: Mapping[str, str],
        default: str | None = None,
        timeout: float = _DEFAULT_TIMEOUT,
    ) -> None:
        if not devices:
            raise DeviceConfigError("No ledz devices configured")

        resolved: dict[str, Device] = {}
        by_lower: dict[str, Device] = {}
        for raw_name, raw_url in devices.items():
            name = str(raw_name).strip()
            if not _NAME_RE.match(name):
                raise DeviceConfigError(
                    f"Invalid device name {name!r}: use letters, digits, '.', '_' or '-'"
                )
            key = name.lower()
            if key in by_lower:
                raise DeviceConfigError(f"Duplicate device name {name!r} (names are case-insensitive)")
            device = Device(name=name, url=_normalize_url(name, str(raw_url)))
            resolved[name] = device
            by_lower[key] = device

        self._devices = resolved
        self._by_lower = by_lower
        self.timeout = _parse_timeout(timeout, "configuration")

        if default is not None:
            default = default.strip()
            if not default:
                default = None
        if default is not None:
            if default.lower() not in self._by_lower:
                names = ", ".join(resolved)
                raise DeviceConfigError(f"Default device {default!r} is not configured (available: {names})")
            default = self._by_lower[default.lower()].name
        elif len(resolved) == 1:
            default = next(iter(resolved))

        self.default = default

    @classmethod
    def from_env(cls, env: Mapping[str, str] | None = None) -> DeviceRegistry:
        env = os.environ if env is None else env

        file_path = env.get("LEDZ_DEVICES_FILE", "").strip()
        inline = env.get("LEDZ_DEVICES", "").strip()
        single_url = env.get("LEDZ_DEVICE_URL", "").strip()

        devices: Mapping[str, str] | None = None
        default = env.get("LEDZ_DEFAULT_DEVICE") or None
        timeout: object = env.get("LEDZ_HTTP_TIMEOUT") or _DEFAULT_TIMEOUT

        if file_path:
            devices, file_default, file_timeout = _load_devices_file(file_path)
            if default is None:
                default = file_default
            if not env.get("LEDZ_HTTP_TIMEOUT"):
                timeout = file_timeout
        elif inline:
            devices = _parse_inline_devices(inline)
        elif single_url:
            devices = {"default": single_url}
        else:
            raise DeviceConfigError(
                "No ledz devices configured. Set LEDZ_DEVICES (e.g. "
                "'living-room=http://ledz-aabbcc.local'), LEDZ_DEVICES_FILE, "
                "or LEDZ_DEVICE_URL (single device)."
            )

        if inline and file_path:
            raise DeviceConfigError("Set either LEDZ_DEVICES or LEDZ_DEVICES_FILE, not both")

        return cls(devices, default=default, timeout=_parse_timeout(timeout, "environment"))

    def resolve(self, device: str | None = None) -> Device:
        if device is not None:
            key = device.strip().lower()
            if key in self._by_lower:
                return self._by_lower[key]
            names = ", ".join(self._devices)
            raise DeviceConfigError(f"Unknown device {device!r}. Configured devices: {names}")

        if self.default is not None:
            return self._devices[self.default]

        names = ", ".join(self._devices)
        raise DeviceConfigError(
            f"Multiple devices are configured; pass 'device' (one of: {names}) "
            "or set LEDZ_DEFAULT_DEVICE"
        )

    def as_list(self) -> list[dict[str, object]]:
        return [
            {"name": device.name, "url": device.url, "default": device.name == self.default}
            for device in self._devices.values()
        ]


def _load_devices_file(path: str) -> tuple[dict[str, str], str | None, object]:
    try:
        raw = Path(path).read_text(encoding="utf-8")
    except OSError as exc:
        raise DeviceConfigError(f"Cannot read devices file {path!r}: {exc}") from exc

    try:
        data = json.loads(raw)
    except json.JSONDecodeError as exc:
        raise DeviceConfigError(f"Devices file {path!r} is not valid JSON: {exc}") from exc

    if not isinstance(data, dict) or not isinstance(data.get("devices"), dict):
        raise DeviceConfigError(
            f"Devices file {path!r} must be a JSON object with a 'devices' object mapping names to URLs"
        )

    devices = data["devices"]
    for name, url in devices.items():
        if not isinstance(name, str) or not isinstance(url, str):
            raise DeviceConfigError(f"Devices file {path!r}: all device names and URLs must be strings")

    default = data.get("default")
    if default is not None and not isinstance(default, str):
        raise DeviceConfigError(f"Devices file {path!r}: 'default' must be a string")
    timeout = data.get("timeout", _DEFAULT_TIMEOUT)
    return dict(devices), default, timeout
