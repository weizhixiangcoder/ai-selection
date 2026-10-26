"""Probe installed applications using only synthetic documents on a private display."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def check_anchor(build, window, horizontal, vertical, host="editor"):
    for executable in ("gdbus", "xprop"):
        if not shutil.which(executable):
            raise RuntimeError(f"Missing full-chain prerequisite: {executable}")

    def xdo(*arguments):
        return subprocess.run(["xdotool", *map(str, arguments)], check=True, capture_output=True,
                              text=True, timeout=5).stdout.strip()

    desktop = None
    application = None
    with tempfile.TemporaryDirectory(prefix="selection-product-") as configuration, tempfile.NamedTemporaryFile() as log:
        try:
            desktop = subprocess.Popen([str(build / "selection-fixture"), "--desktop-services"],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(0.5)
            application = subprocess.Popen([str(build / "ai-selection"), "--background", "--debug"],
                                           env={**os.environ, "XDG_CONFIG_HOME": configuration},
                                           stdout=subprocess.DEVNULL, stderr=log)

            def events():
                return [json.loads(line) for line in Path(log.name).read_bytes().splitlines() if line.startswith(b'{"')]

            def wait_for(predicate):
                deadline = time.monotonic() + 15
                while time.monotonic() < deadline and application.poll() is None:
                    if predicate():
                        return
                    time.sleep(0.05)
                raise RuntimeError(f"Full {host} chain timed out: {events()}")

            wait_for(lambda: any(event["event"] == "capture.monitor.ready" for event in events())
                     and any(event["event"] == "capture.atspi.ready" and event["available"] for event in events()))
            time.sleep(0.2)
            xdo("windowraise", window)
            xdo("windowfocus", window)
            subprocess.run(["xprop", "-root", "-f", "_NET_ACTIVE_WINDOW", "32x", "-set", "_NET_ACTIVE_WINDOW", str(window)],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=5)
            for gesture in ("double-click", "drag"):
                xdo("mousemove", "--window", window, 650, vertical + 5)
                xdo("click", 1)
                time.sleep(0.6)
                previous = sum(event["event"] == "selection.ready" for event in events())
                gesture_vertical = vertical if gesture == "double-click" else vertical + 5
                xdo("mousemove", "--window", window, horizontal if gesture == "double-click" else 40, gesture_vertical)
                for method in ("Press", "Release"):
                    endpoint = horizontal if gesture == "double-click" else (40 if method == "Press" else 230)
                    subprocess.run(["gdbus", "call", "--session", "--dest", "org.deepin.dde.XEventMonitor1",
                        "--object-path", "/org/deepin/dde/XEventMonitor1", "--method", f"org.deepin.dde.XEventMonitor1.{method}",
                        str(endpoint), str(gesture_vertical)], check=True, capture_output=True, timeout=5)
                    if method == "Press":
                        time.sleep(0.1)
                        if gesture == "double-click":
                            xdo("click", "--repeat", 2, "--delay", 90, 1)
                        else:
                            xdo("mousedown", 1)
                            time.sleep(0.1)
                            xdo("mousemove", "--window", window, 120, gesture_vertical)
                            time.sleep(0.1)
                            xdo("mousemove", "--window", window, 230, gesture_vertical)
                            time.sleep(0.1)
                            xdo("mouseup", 1)
                wait_for(lambda: sum(event["event"] == "selection.ready" for event in events()) > previous)
                windows = xdo("search", "--onlyvisible", "--pid", application.pid).splitlines()
                geometries = [xdo("getwindowgeometry", "--shell", item) for item in windows]
                if not any("WIDTH=40\nHEIGHT=40" in geometry for geometry in geometries):
                    raise RuntimeError(f"{host}: selection reached controller but no visible AI anchor")
                print(f"PASS isolated installed {host}: {gesture}, actual product agent/controller and visible AI anchor (synthetic DDE services)", flush=True)
            if host == "browser":
                blocked_codes = ("POLICY_BLOCKED", "CAPTURE_TIMEOUT")
                previous = sum(event["event"] == "capture.rejected" and event.get("code") in blocked_codes for event in events())
                ready = sum(event["event"] == "selection.ready" for event in events())
                point_result = subprocess.run([str(build / "selection-probe"), "--pid", xdo("getwindowpid", window), "--password-point"],
                                              check=True, capture_output=True, text=True, timeout=10)
                point = json.loads(point_result.stdout)
                if "x" not in point or "y" not in point:
                    raise RuntimeError("Browser synthetic password geometry unavailable")
                password_horizontal, password_vertical = point["x"], point["y"]
                xdo("mousemove", password_horizontal, password_vertical)
                subprocess.run(["gdbus", "call", "--session", "--dest", "org.deepin.dde.XEventMonitor1",
                    "--object-path", "/org/deepin/dde/XEventMonitor1", "--method", "org.deepin.dde.XEventMonitor1.Press",
                    str(password_horizontal), str(password_vertical)], check=True, capture_output=True, timeout=5)
                xdo("click", "--repeat", 2, "--delay", 90, 1)
                subprocess.run(["gdbus", "call", "--session", "--dest", "org.deepin.dde.XEventMonitor1",
                    "--object-path", "/org/deepin/dde/XEventMonitor1", "--method", "org.deepin.dde.XEventMonitor1.Release",
                    str(password_horizontal), str(password_vertical)], check=True, capture_output=True, timeout=5)
                wait_for(lambda: sum(event["event"] == "capture.rejected" and event.get("code") in blocked_codes for event in events()) > previous)
                if sum(event["event"] == "selection.ready" for event in events()) != ready:
                    raise RuntimeError("Browser password selection reached the controller")
                visible = subprocess.run(["xdotool", "search", "--onlyvisible", "--pid", str(application.pid)], capture_output=True, text=True, timeout=5)
                geometries = [xdo("getwindowgeometry", "--shell", item) for item in visible.stdout.splitlines()]
                if any("WIDTH=40\nHEIGHT=40" in geometry for geometry in geometries):
                    raise RuntimeError("Browser password selection exposed an AI anchor")
                print("PASS isolated installed browser: password selection blocked, no AI anchor", flush=True)
        finally:
            for process in (application, desktop):
                if process is not None and process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)


def check_real_hosts(build):
    if os.environ.get("AI_SELECTION_SYNTHETIC_SESSION") != "1":
        raise RuntimeError("Real-host checks require the isolated desktop wrapper")
    hosts = os.environ.get("AI_SELECTION_REAL_HOSTS", "editor,browser,terminal").split(",")
    prerequisites = {"editor": "deepin-editor", "browser": "firefox", "terminal": "deepin-terminal"}
    for executable in ("xdotool", *(prerequisites[host] for host in hosts)):
        if not shutil.which(executable):
            raise RuntimeError(f"Missing optional real-host prerequisite: {executable}")

    def xdo(*arguments):
        return subprocess.run(["xdotool", *map(str, arguments)], check=True, capture_output=True,
                              text=True, timeout=5).stdout.strip()

    with tempfile.TemporaryDirectory(prefix="selection-hosts-") as temporary:
        directory = Path(temporary)
        profile = directory / "firefox-profile"
        profile.mkdir()
        (profile / "user.js").write_text('user_pref("accessibility.force_disabled", -1);\n'
            'user_pref("browser.shell.checkDefaultBrowser", false);\n'
            'user_pref("browser.startup.homepage_override.mstone", "ignore");\n'
            'user_pref("datareporting.policy.dataSubmissionEnabled", false);\n'
            'user_pref("toolkit.telemetry.enabled", false);\n')
        page = directory / "synthetic.html"
        page.write_text('<!doctype html><title>AI_SELECTION_SYNTHETIC_BROWSER</title>'
            '<body style="margin:30px;font:24px monospace"><p>SAFEBROWSERTEXT synthetic material</p>'
            '<input type="password" value="SYNTHETIC_PASSWORD"></body>')
        environment = os.environ.copy()
        environment.update(MOZ_ACCESSIBILITY_ATSPI_ENABLED="1", MOZ_ENABLE_WAYLAND="0")
        document = directory / "AI_SELECTION_SYNTHETIC_EDITOR.txt"
        document.write_text("SAFEEDITORTEXT synthetic material\n")
        cases = [
            ("editor", ["deepin-editor", str(document)],
             document.name, "SAFEEDITORTEXT", range(55, 80, 5)),
            ("browser", ["firefox", "--no-remote", "--profile", str(profile), "--width", "900", "--height", "600", page.as_uri()],
             "AI_SELECTION_SYNTHETIC_BROWSER", "SAFEBROWSERTEXT", range(125, 200, 15)),
            ("terminal", ["deepin-terminal", "-e", "bash", "--noprofile", "--norc", "-c",
                "printf '\\033[2J\\033[HSAFETERMINALTEXT synthetic material\\n'; sleep 60"],
             "", "SAFETERMINALTEXT", range(35, 125, 15)),
        ]
        for name, command, title, expected, verticals in cases:
            if name not in hosts:
                continue
            with tempfile.TemporaryFile() as stderr:
                process = subprocess.Popen(command, env=environment, stdout=subprocess.DEVNULL, stderr=stderr)
                try:
                    window = None
                    deadline = time.monotonic() + 30
                    while time.monotonic() < deadline and process.poll() is None:
                        arguments = ["search", "--onlyvisible", "--name", title] if title else ["search", "--onlyvisible", "--pid", process.pid]
                        found = subprocess.run(["xdotool", *map(str, arguments)], capture_output=True, text=True)
                        if found.returncode == 0:
                            candidates = []
                            for candidate in found.stdout.splitlines():
                                geometry = dict(line.split("=", 1) for line in xdo("getwindowgeometry", "--shell", candidate).splitlines())
                                area = int(geometry["WIDTH"]) * int(geometry["HEIGHT"])
                                if area > 10000:
                                    candidates.append((area, candidate))
                            if candidates:
                                window = max(candidates)[1]
                                break
                        time.sleep(0.2)
                    if window is None:
                        raise RuntimeError(f"{name}: no private test window")
                    xdo("windowmove", window, 0, 0)
                    xdo("windowsize", window, 900, 600)
                    xdo("windowfocus", window)
                    pid = xdo("getwindowpid", window)
                    time.sleep(2)
                    results = []
                    for vertical in verticals:
                        xdo("mousemove", "--window", window, 650, vertical)
                        xdo("click", 1)
                        time.sleep(0.6)
                        trigger_reader, trigger_writer = os.pipe()
                        probe = subprocess.Popen([str(build / "selection-probe"), "--pid", pid,
                            "--host-point", f"90,{vertical}", "--primary", "--capture-fd", str(trigger_reader)], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True, pass_fds=(trigger_reader,))
                        os.close(trigger_reader)
                        try:
                            if probe.stdout.readline().strip() != "READY":
                                raise RuntimeError(f"{name}: synthetic selection probe not ready")
                            xdo("mousemove", "--window", window, 90, vertical)
                            xdo("click", "--repeat", 2, "--delay", 90, 1)
                            os.write(trigger_writer, b"1")
                            os.close(trigger_writer)
                            trigger_writer = None
                            output, errors = probe.communicate(timeout=10)
                            if probe.returncode:
                                results.append({"error": "FRESH_SELECTION_UNAVAILABLE"})
                                continue
                            result = json.loads(output)
                        finally:
                            if trigger_writer is not None:
                                os.close(trigger_writer)
                            if probe.poll() is None:
                                probe.kill()
                                probe.communicate(timeout=5)
                        results.append(result)
                        if expected in result.get("text", ""):
                            print(f"PASS isolated installed {name}: selected synthetic text ({result.get('capture_method')})", flush=True)
                            if name in ("editor", "browser"):
                                check_anchor(build, window, 90, vertical, name)
                            break
                    else:
                        print(json.dumps(results[-1]), flush=True)
                        errors = sorted({result.get("error", "NO_SAFE_SELECTION") for result in results})
                        raise RuntimeError(f"{name}: {errors}")
                finally:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)
