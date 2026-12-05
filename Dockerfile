# syntax=docker/dockerfile:1
# ==============================================================================
# Yubi Engineering Campus Challenge — Problem 1: High-Precision Bond Pricing Engine
# Strictly Pinned Multi-Stage Production Container Definition
# ==============================================================================

FROM node:22.14.0-bookworm-slim AS ui-builder
WORKDIR /ui
COPY ui/package.json ui/package-lock.json ./
RUN npm ci --no-audit --no-fund
COPY ui/ ./
RUN npm run build

FROM python:3.12.9-slim-bookworm AS runtime

ENV DEBIAN_FRONTEND=noninteractive \
    PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    UV_COMPILE_BYTECODE=1

RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential \
        cmake \
        make \
    && rm -rf /var/lib/apt/lists/*

COPY --from=ghcr.io/astral-sh/uv:0.6.6 /uv /usr/local/bin/uv

WORKDIR /app

# Strictly enforce pinned Python lockfile (uv.lock)
COPY pyproject.toml uv.lock README.md ./
RUN uv sync --frozen --no-install-project

# Copy core C++20 engine, invariant suites, write-up, and compiled institutional UI
COPY CMakeLists.txt Makefile SUBMISSION.md ./
COPY .agents/ ./.agents/
COPY src/ ./src/
COPY tests/ ./tests/
COPY ui/package.json ui/package-lock.json ./ui/
COPY --from=ui-builder /ui/dist ./ui/dist

# Pre-compile C++20 release kernel with strict IEEE-754 flags
RUN make build

EXPOSE 8000

# By default runs the full verification + 100k-bond benchmark (`make run`) and exits 0
# for automated evaluation. When SERVE_UI=1 (e.g. `make docker-run`), also starts the
# Tenor web workstation on port 8000 after verification passes.
CMD ["sh", "-c", "make run && if [ \"${SERVE_UI:-0}\" = \"1\" ]; then echo '[UI] Tenor live at http://127.0.0.1:8000'; exec .venv/bin/python -m uvicorn src.runner.server:app --host 0.0.0.0 --port 8000; fi"]
