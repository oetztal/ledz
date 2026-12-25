"""Minimal HTTP client for the ledz JSON API."""

from __future__ import annotations

import json
import socket
import urllib.error
import urllib.request
from typing import Any

from .config import Device

_USER_AGENT = "ledz-mcp/0.1.0"


class LedzError(RuntimeError):
    """Raised when a request to a ledz device fails."""


class LedzClient:
    def __init__(self, timeout: float = 5.0) -> None:
        self.timeout = timeout

    def request(
        self,
        device: Device,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
    ) -> dict[str, Any]:
        url = f"{device.url}{path}"
        data = None
        headers = {"Accept": "application/json", "User-Agent": _USER_AGENT}
        if payload is not None:
            data = json.dumps(payload).encode("utf-8")
            headers["Content-Type"] = "application/json"

        request = urllib.request.Request(url, data=data, headers=headers, method=method)

        try:
            with urllib.request.urlopen(request, timeout=self.timeout) as response:
                raw = response.read()
                status = response.status
        except urllib.error.HTTPError as exc:
            detail = _error_detail(exc.read())
            raise LedzError(f"{device.name}: HTTP {exc.code}: {detail}") from exc
        except (urllib.error.URLError, socket.timeout, TimeoutError, OSError) as exc:
            reason = getattr(exc, "reason", exc)
            raise LedzError(f"{device.name} ({device.url}): request failed: {reason}") from exc

        if not raw:
            return {}

        try:
            result = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise LedzError(f"{device.name}: invalid JSON response from {path} (HTTP {status})") from exc

        if not isinstance(result, dict):
            raise LedzError(f"{device.name}: unexpected response from {path}: expected a JSON object")

        if result.get("success") is False:
            detail = result.get("error") or "request failed"
            raise LedzError(f"{device.name}: {detail}")

        return result


def _error_detail(raw: bytes) -> str:
    if raw:
        try:
            body = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            body = None
        if isinstance(body, dict) and body.get("error"):
            return str(body["error"])
        text = raw.decode("utf-8", errors="replace").strip()
        if text:
            return text[:300]
    return "request failed"
