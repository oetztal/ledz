FROM python:3.12-slim

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    LEDZ_MCP_TRANSPORT=streamable-http \
    LEDZ_MCP_HOST=0.0.0.0 \
    LEDZ_MCP_PORT=8000

WORKDIR /app

COPY pyproject.toml README.md ./
COPY ledz_mcp ./ledz_mcp

RUN pip install --no-cache-dir .

RUN useradd --create-home --uid 10001 ledz
USER ledz

EXPOSE 8000

HEALTHCHECK --interval=30s --timeout=3s --start-period=5s --retries=3 \
    CMD ["python", "-c", "import os, socket; s = socket.create_connection(('127.0.0.1', int(os.environ.get('LEDZ_MCP_PORT', '8000'))), 2); s.close()"]

ENTRYPOINT ["ledz-mcp"]
