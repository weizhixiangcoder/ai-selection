"""Probe installed applications using only synthetic documents on a private display."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


def check_real_hosts(build):
    if os.environ.get("AI_SELECTION_SYNTHETIC_SESSION") != "1":
        raise RuntimeError("Real-host checks require the isolated desktop wrapper")
    for executable in ("firefox", "deepin-terminal", "xdotool"):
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
        cases = [
            ("browser", ["firefox", "--no-remote", "--profile", str(profile), "--width", "900", "--height", "600", page.as_uri()],
             "AI_SELECTION_SYNTHETIC_BROWSER", "SAFEBROWSERTEXT", range(125, 200, 15)),
            ("terminal", ["deepin-terminal", "-e", "bash", "--noprofile", "--norc", "-c",
                "printf '\\033[2J\\033[HSAFETERMINALTEXT synthetic material\\n'; sleep 60"],
             "", "SAFETERMINALTEXT", range(35, 125, 15)),
        ]
        for name, command, title, expected, verticals in cases:
            with tempfile.TemporaryFile() as stderr:
                process = subprocess.Popen(command, env=environment, stdout=subprocess.DEVNULL, stderr=stderr)
                try:
                    window = None
                    deadline = time.monotonic() + 15
                    while time.monotonic() < deadline and process.poll() is None:
                        arguments = ["search", "--onlyvisible", "--name", title] if title else ["search", "--onlyvisible", "--pid", process.pid]
                        found = subprocess.run(["xdotool", *map(str, arguments)], capture_output=True, text=True)
                        if found.returncode == 0:
                            window = found.stdout.splitlines()[-1]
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
                        probe = subprocess.Popen([str(build / "selection-probe"), "--pid", pid,
                            "--host-point", f"90,{vertical}", "--primary"], stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, text=True)
                        try:
                            if probe.stdout.readline().strip() != "READY":
                                raise RuntimeError(f"{name}: synthetic selection probe not ready")
                            xdo("mousemove", "--window", window, 90, vertical)
                            xdo("click", "--repeat", 2, "--delay", 90, 1)
                            output, errors = probe.communicate(timeout=10)
                            if probe.returncode:
                                results.append({"error": "FRESH_SELECTION_UNAVAILABLE"})
                                continue
                            result = json.loads(output)
                        finally:
                            if probe.poll() is None:
                                probe.kill()
                                probe.communicate(timeout=5)
                        results.append(result)
                        if expected in result.get("text", ""):
                            print(f"PASS isolated installed {name}: selected synthetic text ({result.get('capture_method')})", flush=True)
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
