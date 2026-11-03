import dbus
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import time

if os.environ.get("AI_SELECTION_ISOLATED_NATIVE_PROBE") != "1":
    raise SystemExit("Isolated experiment only: read repro/README.md before opting in")

ROOT = Path("/tmp/ai-selection-wps-prebind-batch-20261103")
state = json.loads((ROOT / "environment.json").read_text())
env = dict(os.environ, DISPLAY=state["DISPLAY"])
bus = dbus.bus.BusConnection(state["DBUS_SESSION_BUS_ADDRESS"])
control = dbus.Interface(bus.get_object("org.example.SelectionFocusProbe", "/probe", introspect=False),
                         "org.example.SelectionFocusProbe")
gui = state["gui_pid"]

def xdo(*arguments):
    return subprocess.check_output(["xdotool", *map(str, arguments)], env=env, text=True, timeout=4).strip()

host = xdo("search", "--onlyvisible", "--name", "AI_SELECTION_SYNTHETIC_NATIVE").splitlines()[0]

def records(filename):
    return [json.loads(line) for line in (ROOT / filename).read_bytes().splitlines()
            if line.startswith(b"{\"")]

def visible_anchor():
    windows = subprocess.run(["xdotool", "search", "--onlyvisible", "--pid", str(gui)],
                             env=env, capture_output=True, text=True, timeout=4)
    for window in windows.stdout.splitlines():
        data = dict(line.split("=", 1) for line in xdo("getwindowgeometry", "--shell", window).splitlines())
        if data["WIDTH"] == "42" and data["HEIGHT"] == "42":
            return True
    return False

def run(number, paused):
    xdo("key", "Escape")
    xdo("windowactivate", "--sync", host)
    vertical = round(220 + ((number - 1) % 12) * 32.5)
    xdo("mousemove", 900, vertical, "click", 1)
    time.sleep(.2)
    control.Barrier(timeout=3)
    baseline = len(records("product.log"))
    control.Begin(dbus.UInt32(number), timeout=3)
    started = time.monotonic_ns() // 1000
    stopped = False
    try:
        if paused:
            os.kill(gui, signal.SIGSTOP)
            stopped = True
        xdo("mousemove", 405, vertical, "click", "--repeat", 2, "--delay", 100, 1)
        input_finished = time.monotonic_ns() // 1000
        deadline = time.monotonic() + 3
        reply = None
        while time.monotonic() < deadline:
            reply = next((row for row in records("product.log")[baseline:]
                          if row["event"] in ("writeback.capture.reply", "selection.rejected")), None)
            if reply:
                break
            time.sleep(.005)
        time.sleep(.2)
        control.Observe(timeout=3)
        anchor_before_resume = visible_anchor()
        control.Barrier(timeout=3)
    finally:
        if stopped:
            os.kill(gui, signal.SIGCONT)
    time.sleep(.15)
    native = [row for row in records("native-raw.log") if row["round"] == number]
    captures = [row for row in native if row["event"] == "CAPTURE_READ"]
    result = {"round": number, "group": "gui_paused" if paused else "normal",
              "input_started_us": started, "input_finished_us": input_finished,
              "capture_code": reply.get("code") if reply else None,
              "selection_rejection": reply.get("reason") if reply and reply["event"] == "selection.rejected" else None,
              "capture_request_id": reply.get("request_id") if reply else None,
              "native_capture_count": len(captures), "anchor_before_resume": anchor_before_resume,
              "anchor_after_resume": visible_anchor(), "gui_resumed": True}
    with (ROOT / "rounds.jsonl").open("a") as output:
        output.write(json.dumps(result) + "\n")
    print(json.dumps(result), flush=True)
    xdo("key", "Escape")
    time.sleep(.15)

if __name__ == "__main__":
    for number in range(int(sys.argv[1]), int(sys.argv[2]) + 1):
        run(number, paused=number % 2 == 0)
