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

# Single command: builds/verifies C++20 + UI, runs 100k benchmark, and serves Tenor on port 8000
CMD ["make", "run"]
