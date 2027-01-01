"""Optional developer QA. Python 3 stdlib only; app itself requires no Python.
Isolated save files and port 8877; does not mutate the demonstration workspace.
"""
import json
import pathlib
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent
EXE = ROOT / ("raftaar_pro.exe" if sys.platform == "win32" else "raftaar_pro")
BASE = "http://127.0.0.1:8877"
checks = 0


def check(condition, label):
    global checks
    checks += 1
    if not condition:
        raise AssertionError(label)


def call(path, data=None, error=False):
    body = urllib.parse.urlencode(data).encode() if data is not None else None
    try:
        with urllib.request.urlopen(BASE + path, data=body, timeout=10) as r:
            result = json.load(r)
        check(not error, "Expected API rejection")
        return result
    except urllib.error.HTTPError as ex:
        result = json.load(ex)
        check(error and ex.code == 400 and "error" in result, "Unexpected API error: " + str(result))
        return result


def boot(data):
    proc = subprocess.Popen([str(EXE), "--port", "8877", "--data", str(data)],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(60):
        if proc.poll() is not None:
            raise RuntimeError("QA engine exited before startup")
        try:
            with urllib.request.urlopen(BASE + "/api/health", timeout=.3) as response:
                if json.load(response).get("version") == "2.0":
                    return proc
        except (OSError, urllib.error.URLError):
            time.sleep(.1)
    proc.terminate()
    proc.wait()
    raise RuntimeError("QA engine failed to start")


def stop(proc):
    proc.terminate()
    proc.wait(timeout=5)


with tempfile.TemporaryDirectory(prefix="raftaar-qa-") as scratch:
    save = pathlib.Path(scratch) / "qa.data"
    proc = boot(save)
    try:
        state = call("/api/state")
        check(len(state["zones"]) == 24 and len(state["edges"]) == 46, "Network size")
        check(len(state["parcels"]) == 10, "Fictional demo seed")
        check(call("/api/track?id=1001")["customer"] == "Areeba / design samples", "Hash-indexed tracking endpoint")
        call("/api/track?id=999999", error=True)
        check(call("/api/route?from=0&to=5")["km"] == 23, "Known shortest distance")
        result = call("/api/compare?from=0&to=5")
        d, bfs, bf = [r["route"] for r in result["results"]]
        check(d["km"] == bf["km"] and len(bfs["path"]) <= len(d["path"]), "Algorithm comparison")
        call("/api/book", dict(name="QA <b> & parcel", phone="", **{"from": 0, "to": 5}, priority=3, weight=2))
        check(len(call("/api/state")["parcels"]) == 11, "POST body booking")
        call("/api/undo", {})
        check(len(call("/api/state")["parcels"]) == 10, "Undo booking")
        call("/api/book", dict(name="QA next", phone="", **{"from": 0, "to": 5}, priority=1, weight=2))
        check(call("/api/state")["parcels"][0]["id"] == 1012, "Undone tracking IDs are not reused")
        call("/api/book", dict(name="Invalid", **{"from": 0, "to": 0}, priority=1, weight=1), error=True)
        call("/api/book", dict(name="Invalid", **{"from": 0, "to": 5}, priority=1, weight="nan"), error=True)
        call("/api/road", dict(id=3, closed=0, traffic=3))
        distance = call("/api/route?from=0&to=5&metric=distance")
        fastest = call("/api/route?from=0&to=5&metric=time")
        check(fastest["minutes"] < distance["minutes"], "Traffic changes fastest path")
        call("/api/road", dict(id=3, closed=1, traffic=3))
        check(call("/api/route?from=0&to=5")["km"] == 24, "Closure reroutes")
        call("/api/undo", {})
        check(not call("/api/state")["edges"][3]["closed"], "Undo road closure")
        call("/api/dispatch", dict(batch=1))
        state = call("/api/state")
        check(sum(r["parcel"] >= 0 for r in state["riders"]) == 6, "Batch assigns available fleet")
        call("/api/rider", dict(id=2, online=0), error=True)
        for _ in range(12):
            call("/api/advance", {})
        state = call("/api/state")
        check(sum(p["status"] == "Delivered" for p in state["parcels"]) == 6, "Hop simulation completes deliveries")
        check(sum(r["deliveries"] for r in state["riders"]) == 6, "Rider delivery counters")
        check(call("/api/multistop?from=0&stops=1,4,8")["order"], "Multi-stop result")
        call("/api/multistop?from=0&stops=1,1", error=True)
        # Force a disk failure: temp path is a directory, so opening it must fail.
        before = call("/api/state")
        obstruction = pathlib.Path(str(save) + ".tmp")
        obstruction.mkdir()
        call("/api/cancel", dict(id=1012), error=True)
        obstruction.rmdir()
        after = call("/api/state")
        check(before == after, "Failed persistence rolls back state and undo history")
        call("/api/cancel", dict(id=1012))
        state = call("/api/state")
        with urllib.request.urlopen(BASE + "/api/export") as response:
            check("Locked fare PKR" in response.read().decode(), "CSV manifest")
        with urllib.request.urlopen(BASE + "/") as response:
            check("DSA laboratory" in response.read().decode(), "Dashboard HTML")
        stop(proc)
        proc = boot(save)
        restored = call("/api/state")
        check(restored["parcels"] == state["parcels"] and restored["riders"] == state["riders"], "Restart preserves full lifecycle")
        check(restored["edges"] == state["edges"] and restored["step"] == state["step"], "Restart preserves traffic and clock")
        check(restored["undo"] == 0, "Undo is explicitly session-scoped")
        print(f"PASS: {checks} integration checks; lifecycle, traffic, undo, API validation, disk-failure rollback, CSV and restart persistence.")
    finally:
        if proc.poll() is None:
            stop(proc)
