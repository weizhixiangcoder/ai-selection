import dbus
import json
import os
from pathlib import Path
import subprocess
import time

if os.environ.get("AI_SELECTION_ISOLATED_NATIVE_PROBE") != "1":
    raise SystemExit("Isolated experiment only")
ROOT = Path("/tmp/ai-selection-wps-source-strict-20261103")
state = json.loads((ROOT / "environment.json").read_text())
env = dict(os.environ, DISPLAY=state["DISPLAY"])
bus = dbus.bus.BusConnection(state["DBUS_SESSION_BUS_ADDRESS"])
control = dbus.Interface(bus.get_object("org.example.SelectionFocusProbe", "/probe", introspect=False), "org.example.SelectionFocusProbe")

def xdo(*args):
    return subprocess.check_output(["xdotool", *map(str, args)], env=env, text=True, timeout=5).strip()

def pid(window):
    return int(subprocess.check_output(["/tmp/wps-source-xres", str(window)], env=env, text=True, timeout=3))

host = xdo("search", "--onlyvisible", "--name", "AI_SELECTION_SYNTHETIC_NATIVE").splitlines()[0]
documents = xdo("search", "--onlyvisible", "--class", "^wps$").splitlines()
if len(documents) != 1:
    raise RuntimeError("Expected exactly one synthetic WPS document window")
document = documents[0]
host_pid, document_pid = pid(host), pid(document)
for number in range(1, 21):
    xdo("key", "Escape")
    xdo("windowactivate", "--sync", host)
    vertical = round(220 + ((number - 1) % 12) * 32.5)
    xdo("mousemove", 900, vertical, "click", 1)
    time.sleep(.25)
    control.Begin(dbus.UInt32(number), timeout=3)
    results = {"round": number, "host_and_document_pid_differ": host_pid != document_pid}
    for label, expected_pid in (("document_before", document_pid), ("host_before", host_pid), ("unrelated_before", os.getpid())):
        results[label] = str(control.Verify(dbus.UInt32(expected_pid), timeout=3))
    xdo("mousemove", 405, vertical, "click", "--repeat", 2, "--delay", 100, 1)
    time.sleep(.5)
    results["document_after"] = str(control.Verify(dbus.UInt32(document_pid), timeout=3))
    control.Observe(timeout=3)
    control.Barrier(timeout=3)
    with (ROOT / "source-rounds.jsonl").open("a") as stream:
        stream.write(json.dumps(results) + "\n")
    print(json.dumps(results), flush=True)
    xdo("key", "Escape")
    time.sleep(.15)

frontend = dbus.Interface(bus.get_object("org.fcitx.Fcitx5", "/org/freedesktop/portal/inputmethod", introspect=False), "org.fcitx.Fcitx.InputMethod1")
contexts = []
uuids = []
results = []
for number in range(1, 3):
    path, uuid = frontend.CreateInputContext(dbus.Array([dbus.Struct(("program", "wps"), signature="ss")], signature="(ss)"), timeout=3)
    context = dbus.Interface(bus.get_object("org.fcitx.Fcitx5", path, introspect=False), "org.fcitx.Fcitx.InputContext1")
    contexts.append(context)
    uuids.append(bytes(uuid))
    context.FocusIn(timeout=3)
    results.append(str(control.Verify(dbus.UInt32(os.getpid()), timeout=3)))
    context.FocusOut(timeout=3)
control.Barrier(timeout=3)
(ROOT / "same-process.json").write_text(json.dumps({"distinct_UUIDs": uuids[0] != uuids[1], "same_program": True, "same_sender_process": True, "results": results, "document_identity_proven": False}, indent=2) + "\n")
for context in contexts:
    context.DestroyIC(timeout=3)
control.Barrier(timeout=3)
