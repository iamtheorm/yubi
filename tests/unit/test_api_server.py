"""Integration tests for FastAPI workstation & benchmark C-ABI endpoints."""

from __future__ import annotations

from fastapi.testclient import TestClient

from src.runner.server import app

client = TestClient(app)


def test_health_and_presets() -> None:
    r = client.get("/api/v1/health")
    assert r.status_code == 200
    assert r.json()["zero_alloc_hot_path"] is True

    p = client.get("/api/v1/presets")
    assert p.status_code == 200
    assert len(p.json()["presets"]) == 6

    root = client.get("/")
    if root.status_code == 200:
        assert "Tenor" in root.text


def test_workstation_full_evaluation_and_benchmark() -> None:
    w = client.post("/api/v1/workstation", json={})
    assert w.status_code == 200
    body = w.json()
    assert body["valuation"]["ok"] is True
    assert body["valuation"]["elasticity"] is not None
    assert len(body["cashflows"]) > 0
    assert len(body["curve_samples"]) == 60
    assert len(body["price_yield_curve"]) > 50
    assert len(body["demand_curve"]) > 50
    assert len(body["blotter"]) == 6
    assert body["invariants"]["all_passed"] is True

    b = client.post("/api/v1/benchmark", json={"num_bonds": 5000, "num_threads": 4})
    assert b.status_code == 200
    bdata = b.json()
    assert bdata["sample_count"] == 5000
    assert bdata["multi_thread_bonds_per_sec"] > 10_000


def test_all_six_institutional_presets_pass_all_invariants() -> None:
    presets = client.get("/api/v1/presets").json()["presets"]
    for p in presets:
        resp = client.post(
            "/api/v1/workstation",
            json={
                "bond": p,
                "mode": p["default_mode"],
                "input_value": p["default_input"],
            },
        )
        assert resp.status_code == 200
        inv = resp.json()["invariants"]
        assert inv["all_passed"] is True, f"Preset {p['isin']} failed invariant: {inv['checks']}"
