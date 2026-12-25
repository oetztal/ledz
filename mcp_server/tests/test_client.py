import io
import json
import urllib.error
from unittest.mock import patch

import pytest

from ledz_mcp.client import LedzClient, LedzError
from ledz_mcp.config import Device


class FakeResponse:
    def __init__(self, body: bytes, status: int = 200) -> None:
        self._body = body
        self.status = status

    def read(self) -> bytes:
        return self._body

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        return False


def test_post_builds_json_request():
    captured = {}

    def fake_urlopen(request, timeout):
        captured["request"] = request
        captured["timeout"] = timeout
        return FakeResponse(b'{"success": true}')

    device = Device("living-room", "http://ledz-aabbcc.local")
    with patch("urllib.request.urlopen", side_effect=fake_urlopen):
        result = LedzClient(timeout=3).request(
            device, "POST", "/api/show", {"name": "Solid", "params": {"r": 255}}
        )

    assert result == {"success": True}
    request = captured["request"]
    assert captured["timeout"] == 3
    assert request.full_url == "http://ledz-aabbcc.local/api/show"
    assert request.get_method() == "POST"
    assert json.loads(request.data) == {"name": "Solid", "params": {"r": 255}}
    assert request.get_header("Content-type") == "application/json"


def test_get_without_body():
    def fake_urlopen(request, timeout):
        assert request.data is None
        assert request.get_method() == "GET"
        return FakeResponse(b"{}")

    device = Device("desk", "http://192.168.1.50")
    with patch("urllib.request.urlopen", side_effect=fake_urlopen):
        assert LedzClient().request(device, "GET", "/api/status") == {}


def test_base_path_preserved():
    def fake_urlopen(request, timeout):
        assert request.full_url == "http://example.test/ledz/api/status"
        return FakeResponse(b"{}")

    device = Device("proxy", "http://example.test/ledz")
    with patch("urllib.request.urlopen", side_effect=fake_urlopen):
        LedzClient().request(device, "GET", "/api/status")


def test_http_error_includes_device_and_api_error():
    error = urllib.error.HTTPError(
        "http://ledz-aabbcc.local/api/presets/load",
        404,
        "Not Found",
        None,
        io.BytesIO(b'{"success":false,"error":"Preset not found"}'),
    )
    device = Device("living-room", "http://ledz-aabbcc.local")
    with patch("urllib.request.urlopen", side_effect=error):
        with pytest.raises(LedzError, match="living-room: HTTP 404: Preset not found"):
            LedzClient().request(device, "POST", "/api/presets/load", {"name": "x"})


def test_success_false_is_error():
    device = Device("living-room", "http://ledz-aabbcc.local")
    with patch(
        "urllib.request.urlopen",
        return_value=FakeResponse(b'{"success":false,"error":"Queue full"}'),
    ):
        with pytest.raises(LedzError, match="living-room: Queue full"):
            LedzClient().request(device, "POST", "/api/show", {"name": "Solid"})


def test_connection_error_is_wrapped():
    device = Device("living-room", "http://ledz-aabbcc.local")
    with patch(
        "urllib.request.urlopen",
        side_effect=urllib.error.URLError("Connection refused"),
    ):
        with pytest.raises(LedzError, match="living-room .*request failed: Connection refused"):
            LedzClient().request(device, "GET", "/api/status")


def test_invalid_json_response_is_wrapped():
    device = Device("living-room", "http://ledz-aabbcc.local")
    with patch("urllib.request.urlopen", return_value=FakeResponse(b"<html>oops</html>")):
        with pytest.raises(LedzError, match="invalid JSON response"):
            LedzClient().request(device, "GET", "/api/status")
