"""Entry point for the ledz MCP server."""

from __future__ import annotations

import logging
import os
import sys

from .client import LedzClient
from .config import DeviceConfigError, DeviceRegistry
from .server import create_server


def main() -> None:
    level_name = os.environ.get("LEDZ_MCP_LOG_LEVEL", "INFO").upper()
    logging.basicConfig(
        level=getattr(logging, level_name, logging.INFO),
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
        stream=sys.stderr,
    )
    logger = logging.getLogger("ledz_mcp")

    try:
        registry = DeviceRegistry.from_env()
    except DeviceConfigError as exc:
        print(f"ledz-mcp: {exc}", file=sys.stderr)
        raise SystemExit(2) from exc

    transport = os.environ.get("LEDZ_MCP_TRANSPORT", "streamable-http").strip().lower()
    if transport not in ("stdio", "streamable-http", "sse"):
        print(
            "ledz-mcp: LEDZ_MCP_TRANSPORT must be 'stdio', 'streamable-http', or 'sse'",
            file=sys.stderr,
        )
        raise SystemExit(2)

    server = create_server(registry, LedzClient(registry.timeout))
    logger.info(
        "Serving %d ledz device(s) over %s (default: %s)",
        len(registry.as_list()),
        transport,
        registry.default or "none",
    )

    if transport == "streamable-http":
        host = os.environ.get("LEDZ_MCP_HOST", "0.0.0.0").strip() or "0.0.0.0"
        try:
            port = int(os.environ.get("LEDZ_MCP_PORT", "8000"))
            if not 1 <= port <= 65535:
                raise ValueError
        except ValueError:
            print("ledz-mcp: LEDZ_MCP_PORT must be an integer between 1 and 65535", file=sys.stderr)
            raise SystemExit(2)
        path = os.environ.get("LEDZ_MCP_PATH", "/mcp").strip() or "/mcp"
        if not path.startswith("/"):
            path = "/" + path
        server.run(transport="streamable-http", host=host, port=port, streamable_http_path=path)
    else:
        server.run(transport=transport)


if __name__ == "__main__":
    main()
