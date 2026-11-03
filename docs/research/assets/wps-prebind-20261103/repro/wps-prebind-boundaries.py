import dbus
import json
import os
from pathlib import Path
import time

ROOT = Path("/tmp/ai-selection-wps-prebind-boundaries-20261103")
if os.environ.get("AI_SELECTION_ISOLATED_NATIVE_PROBE") != "1":
    raise SystemExit("Isolated probe only")
state = json.loads((ROOT / "environment.json").read_text())
bus = dbus.bus.BusConnection(state["DBUS_SESSION_BUS_ADDRESS"])
control = dbus.Interface(bus.get_object("org.example.SelectionFocusProbe", "/probe", introspect=False), "org.example.SelectionFocusProbe")
frontend = dbus.Interface(bus.get_object("org.fcitx.Fcitx5", "/org/freedesktop/portal/inputmethod", introspect=False), "org.fcitx.Fcitx.InputMethod1")
bridge = dbus.Interface(bus.get_object("org.deepin.AISelection.FcitxBridge1", "/org/deepin/AISelection/FcitxBridge1", introspect=False), "org.deepin.AISelection.FcitxBridge1")

def create():
    path, unused = frontend.CreateInputContext(dbus.Array([dbus.Struct(("program", "wps"), signature="ss")], signature="(ss)"), timeout=3)
    return dbus.Interface(bus.get_object("org.fcitx.Fcitx5", path, introspect=False), "org.fcitx.Fcitx.InputContext1")

for number, scenario in enumerate(("same_uuid_restore", "same_program_other_uuid", "destroyed_then_new", "protected_at_bind", "terminal_at_bind", "protected_after_bind", "terminal_after_bind", "no_focus_at_bind"), 1):
    context = create()
    context.FocusIn(timeout=3)
    if scenario == "protected_at_bind":
        context.SetCapability(dbus.UInt64(1 << 3), timeout=3)
    if scenario == "terminal_at_bind":
        context.SetCapability(dbus.UInt64(1 << 32), timeout=3)
    if scenario == "no_focus_at_bind":
        context.FocusOut(timeout=3)
    control.Begin(dbus.UInt32(number), timeout=3)
    other = None
    if scenario == "destroyed_then_new":
        context.DestroyIC(timeout=3)
        context = None
        other = create()
        other.FocusIn(timeout=3)
    elif scenario == "same_program_other_uuid":
        context.FocusOut(timeout=3)
        other = create()
        other.FocusIn(timeout=3)
    elif scenario == "same_uuid_restore":
        context.FocusOut(timeout=3)
        control.Observe(timeout=3)
        context.FocusIn(timeout=3)
    elif scenario in ("protected_after_bind", "terminal_after_bind"):
        context.SetCapability(dbus.UInt64(1 << (3 if scenario == "protected_after_bind" else 32)), timeout=3)
    control.Observe(timeout=3)
    control.Barrier(timeout=3)
    with (ROOT / "boundaries.jsonl").open("a") as output:
        output.write(json.dumps({"round": number, "scenario": scenario}) + "\n")
    if other is not None:
        other.DestroyIC(timeout=3)
    if context is not None:
        context.DestroyIC(timeout=3)
control.Barrier(timeout=3)
print("Completed 8 synthetic UUID boundary observations; no Capture/Commit")
