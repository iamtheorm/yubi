# ==============================================================================
# Yubi Engineering Campus Challenge — Problem 1: High-Precision Bond Pricing Engine
# One-command reproducible execution harness (`make run` completes in < 15s)
# ==============================================================================

CMAKE  ?= $(shell command -v cmake 2>/dev/null || echo /opt/homebrew/bin/cmake)
UV     ?= $(shell command -v uv 2>/dev/null || echo /Users/orm/.local/bin/uv)
PYTEST ?= $(shell [ -x .venv/bin/pytest ] && echo .venv/bin/pytest || echo pytest)
PYTHON ?= $(shell [ -x .venv/bin/python ] && echo .venv/bin/python || echo python3)
NODE   ?= $(shell command -v node 2>/dev/null || echo /opt/homebrew/opt/node@24/bin/node)
NPM    ?= $(shell command -v npm 2>/dev/null || echo /opt/homebrew/opt/node@24/bin/npm)

.PHONY: run build test invariants bench check-submission ui-build ui docker-build docker-run clean

run: build ui-build test bench check-submission
	@echo "[OK] End-to-end build (C++20 + UI), invariant verification, and 100k-bond benchmark completed."
	@echo "[UI] Tenor Fixed-Income Workstation live at http://localhost:8000 (Ctrl+C to stop)"
	$(PYTHON) -m uvicorn src.runner.server:app --host 0.0.0.0 --port 8000

build:
	$(CMAKE) -S . -B build -DCMAKE_BUILD_TYPE=Release
	$(CMAKE) --build build -j

test: build
	./build/yubi_tests
	$(PYTEST) -v

invariants: build
	$(PYTEST) tests/invariants tests/adversarial -v

bench: build
	./build/yubi_bench 100000

check-submission:
	@$(PYTHON) -c 'import pathlib, sys; words = len(pathlib.Path("SUBMISSION.md").read_text().split()); print(f"[AUDIT] SUBMISSION.md word count: {words} / 800 max"); sys.exit(0 if words <= 800 else 1)'

ui-build:
	@if [ -n "$(shell command -v npm 2>/dev/null || ([ -x /opt/homebrew/opt/node@24/bin/npm ] && echo yes))" ]; then \
		PATH="$(dir $(NODE)):$$PATH" $(NODE) $(NPM) --prefix ui run build; \
	elif [ -f ui/dist/index.html ]; then \
		echo "[UI] Using pre-built ui/dist bundle"; \
	else \
		echo "[ERR] npm not found and ui/dist/index.html missing"; exit 1; \
	fi

ui: build ui-build test bench
	@echo "[UI] Tenor Fixed-Income Workstation listening at http://127.0.0.1:8000"
	$(PYTHON) -m uvicorn src.runner.server:app --host 127.0.0.1 --port 8000 --reload

docker-build:
	docker build -t yubi-bond-engine:latest .

docker-run: docker-build
	@echo "[DOCKER] Building & verifying everything, then serving Tenor at http://localhost:8000"
	docker run --rm -p 8000:8000 yubi-bond-engine:latest

clean:
	rm -rf build ui/dist
