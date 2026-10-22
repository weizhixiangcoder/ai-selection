"""Run synthetic-only desktop checks on a private X display and session bus."""
import argparse
import json
import os
from pathlib import Path
import select
import shutil
import subprocess
import sys
import tempfile
import time


def terminate(process):
    if process is not None and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=4)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=4)


def inside(build):
    fixture = None
    try:
        fixture = subprocess.Popen([str(build / "selection-fixture")], stdout=subprocess.DEVNULL)
        time.sleep(2)
        if fixture.poll() is not None:
            raise RuntimeError("synthetic fixture did not start")
        for name, expected in [("safe-editable", "  SAFE 中文🙂 tail  "), ("safe-readonly", "SAFE_READ_ONLY"), ("safe-password", None)]:
            output = subprocess.run([str(build / "selection-probe"), "--pid", str(fixture.pid), "--control", name],
                                    check=True, capture_output=True, text=True, timeout=12)
            result = json.loads(output.stdout)
            if expected is None:
                assert result.get("error") == "POLICY_BLOCKED" and "text" not in result, result
            else:
                assert result.get("text") == expected, result
                assert result.get("write_capability") == "unsupported", result
            print(f"PASS synthetic AT-SPI {name}", flush=True)
        subprocess.run([str(build / "ai-selection"), "--diagnostic-only", "--quit-after-ms", "800"],
                       check=True, timeout=12, stdout=subprocess.DEVNULL)
        print("PASS DTK window / private agent lifecycle", flush=True)
        terminate(fixture)
        fixture = None
        guard_tests = build / "desktop-guard-tests"
        if guard_tests.exists():
            subprocess.run([str(guard_tests), str(build / "ai-selection-agent")], check=True, timeout=20)
    finally:
        terminate(fixture)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--inside", action="store_true")
    arguments = parser.parse_args()
    build = arguments.build.resolve()
    if arguments.inside:
        inside(build)
        return
    if not os.environ.get("DISPLAY"):
        raise RuntimeError("Xephyr requires a parent X display; no real desktop input is sent")
    reader, writer = os.pipe()
    display = None
    try:
        display = subprocess.Popen(["Xephyr", "-displayfd", str(writer), "-screen", "1024x768", "-nolisten", "tcp", "-no-host-grab", "-ac"],
                                   pass_fds=(writer,), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        os.close(writer)
        writer = None
        if not select.select([reader], [], [], 10)[0]:
            raise RuntimeError("Xephyr display allocation timed out")
        number = os.read(reader, 64).strip().decode("ascii")
        if not number.isdigit():
            raise RuntimeError("Xephyr failed to allocate an isolated display")
        with tempfile.TemporaryDirectory(prefix="ai-selection-check-") as directory:
            services = Path(directory) / "services"
            services.mkdir(mode=0o700)
            shutil.copyfile("/usr/share/dbus-1/services/org.a11y.Bus.service", services / "org.a11y.Bus.service")
            config = Path(directory) / "session-bus.conf"
            template = Path(__file__).with_name("session-bus.conf").read_text()
            config.write_text(template.replace("@SERVICE_DIR@", str(services)))
            environment = os.environ.copy()
            for variable in ("AT_SPI_BUS_ADDRESS", "SESSION_MANAGER", "DBUS_SESSION_BUS_ADDRESS", "DBUS_SESSION_BUS_PID"):
                environment.pop(variable, None)
            environment.update(DISPLAY=f":{number}", QT_QPA_PLATFORM="xcb", XDG_SESSION_TYPE="x11",
                               QT_LINUX_ACCESSIBILITY_ALWAYS_ON="1", AI_SELECTION_SYNTHETIC_SESSION="1",
                               XDG_CURRENT_DESKTOP="", QT_QPA_PLATFORMTHEME="generic", QT_STYLE_OVERRIDE="Fusion",
                               GIO_USE_VFS="local", GTK_USE_PORTAL="0")
            for variable, suffix in [("XDG_RUNTIME_DIR", "runtime"), ("XDG_CONFIG_HOME", "config"),
                                     ("XDG_CACHE_HOME", "cache"), ("XDG_DATA_HOME", "data")]:
                folder = Path(directory) / suffix
                folder.mkdir(mode=0o700)
                environment[variable] = str(folder)
            subprocess.run(["dbus-run-session", f"--config-file={config}", "--", sys.executable, str(Path(__file__).resolve()),
                            "--inside", "--build", str(build)], env=environment, check=True, timeout=65)
    finally:
        os.close(reader)
        if writer is not None:
            os.close(writer)
        terminate(display)


if __name__ == "__main__":
    main()
