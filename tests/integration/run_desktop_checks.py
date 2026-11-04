"""Run synthetic-only desktop checks on a private X display and session bus."""
import argparse
import json
import os
import re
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


def records(output):
    return [json.loads(line) for line in output.splitlines() if line.startswith(b'{"')]


def logging_checks(build):
    process = None
    executable = str(build / "ai-selection")
    with tempfile.TemporaryDirectory(prefix="logging-check-") as directory, tempfile.NamedTemporaryFile() as output:
        environment = os.environ.copy()
        environment["XDG_CONFIG_HOME"] = directory

        def collected():
            return records(Path(output.name).read_bytes())

        def wait_for(predicate):
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if predicate():
                    return
                time.sleep(0.05)
            raise RuntimeError("logging activation or propagation timed out")

        def activate(*arguments):
            result = subprocess.run([executable, "--diagnostic-only", *arguments], env=environment,
                                    capture_output=True, timeout=5)
            if result.returncode:
                raise RuntimeError(f"synthetic activation failed: {result.returncode}, "
                                   f"stderr={result.stderr.decode(errors='replace')}, records={collected()}")
            return result

        try:
            for arguments in [("--log-level", "verbose"), ("--debug", "--log-level", "debug")]:
                invalid = subprocess.run([executable, "--diagnostic-only", *arguments], env=environment,
                                         capture_output=True, timeout=5)
                assert invalid.returncode == 64, "invalid logging options accepted"
            process = subprocess.Popen([executable, "--diagnostic-only", "--debug", "--quit-after-ms", "15000"],
                                       env=environment, stdout=subprocess.DEVNULL, stderr=output)
            activation = Path(environment["XDG_RUNTIME_DIR"]) / "ai-selection-activation"
            wait_for(lambda: any(record["event"] == "agent.handshake.ready" for record in collected()))
            assert activation.exists() and process.poll() is None
            assert any(record["event"] == "app.start" for record in collected())
            assert any(record["event"] == "agent.start" for record in collected())
            result = activate("--debug")
            assert b"original stderr/journal" in result.stdout, "missing existing-instance output hint"
            wait_for(lambda: {record["component"] for record in collected()
                             if record["event"] == "logging.enabled"} == {"app", "agent"})
            activate("--settings")
            wait_for(lambda: any(record["event"] == "settings.open" for record in collected()))
            activate("--background", "--log-level", "off")
            wait_for(lambda: any(record["event"] == "logging.disabled" and record["component"] == "agent"
                                 for record in collected()))
            count = len(collected())
            activate("--settings")
            time.sleep(0.1)
            assert len(collected()) == count, "logs still emitted after disabling"
            activate("--debug")
            wait_for(lambda: len(collected()) > count and collected()[-1]["component"] == "agent")
            activate("--log-level", "off")
            wait_for(lambda: collected()[-1]["event"] == "logging.disabled" and collected()[-1]["component"] == "agent")
            count = len(collected())
            terminate(process)
            assert len(collected()) == count, "shutdown logs still emitted while off"
            process = None
            print("PASS log CLI validation / default off / startup and live agent propagation / disable", flush=True)
        finally:
            terminate(process)


def fcitx_host_checks(build):
    process = None
    replacement = None
    with tempfile.TemporaryDirectory(prefix="ai-selection-fcitx-") as directory:
        addon = Path(directory) / "fcitx5" / "addon"
        addon.mkdir(parents=True)
        shutil.copyfile(Path(__file__).resolve().parents[2] / "src/fcitx-bridge/ai-selection-bridge.conf",
                        addon / "ai-selection-bridge.conf")
        environment = os.environ.copy()
        system_addons = [str(folder) for folder in Path("/usr/lib").glob("*/fcitx5")]
        system_addons.append("/usr/lib/fcitx5")
        environment.update(FCITX_ADDON_DIRS=":".join([str(build), *system_addons]), QT_IM_MODULE="fcitx",
                           XDG_DATA_DIRS=f"{directory}:/usr/local/share:/usr/share")
        try:
            with tempfile.TemporaryFile() as logs:
                process = subprocess.Popen(["fcitx5", "--disable=all",
                    "--enable=dbus,dbusfrontend,keyboard,ai-selection-bridge"], env=environment,
                    stdout=logs, stderr=logs)
                time.sleep(1)
                result = subprocess.run([str(build / "fcitx-host-tests")], env=environment,
                                        capture_output=True, timeout=30)
                if result.returncode:
                    logs.seek(0)
                    raise RuntimeError(f"Fcitx Qt host failed: {result.stdout.decode(errors='replace')} "
                                       f"{result.stderr.decode(errors='replace')} {logs.read().decode(errors='replace')}")
                print("PASS actual Fcitx5 addon / synthetic Qt replacement / undo / password / CLIPBOARD unchanged", flush=True)
                replacement = subprocess.Popen(["fcitx5", "-r", "--disable=all",
                    "--enable=dbus,dbusfrontend,keyboard,ai-selection-bridge"], env=environment,
                    stdout=logs, stderr=logs)
                process.wait(timeout=10)
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline:
                    owner = subprocess.run(["gdbus", "call", "--session", "--dest", "org.freedesktop.DBus",
                        "--object-path", "/org/freedesktop/DBus", "--method",
                        "org.freedesktop.DBus.GetConnectionUnixProcessID",
                        "org.deepin.AISelection.FcitxBridge1"], capture_output=True, text=True, timeout=2)
                    if owner.returncode == 0 and owner.stdout.strip() == f"(uint32 {replacement.pid},)":
                        break
                    if replacement.poll() is not None:
                        raise RuntimeError("Replacement Fcitx exited before Bridge ownership")
                    time.sleep(0.05)
                else:
                    raise RuntimeError("Replacement Fcitx did not acquire Bridge service")
                subprocess.run([str(build / "fcitx-host-tests")], env=environment,
                               check=True, capture_output=True, timeout=30)
                print("PASS actual Fcitx5 -r handover / new Bridge owner / Qt replacement after restart", flush=True)
        finally:
            terminate(replacement)
            terminate(process)


def inside(build):
    daemon = None
    try:
        control = Path(os.environ["XDG_RUNTIME_DIR"]) / "keyring"
        control.mkdir(mode=0o700)
        daemon = subprocess.Popen(["gnome-keyring-daemon", "--foreground", "--unlock", "--components=secrets",
                                   "--control-directory=" + str(control)], stdin=subprocess.PIPE,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        daemon.stdin.write(b"synthetic-fixture-password\n")
        daemon.stdin.close()
        for attempt in range(100):
            status = subprocess.run(["dbus-send", "--session", "--print-reply", "--dest=org.freedesktop.DBus",
                                     "/org/freedesktop/DBus", "org.freedesktop.DBus.NameHasOwner",
                                     "string:org.freedesktop.secrets"], capture_output=True, timeout=2)
            if b"boolean true" in status.stdout:
                break
            if daemon.poll() is not None:
                raise RuntimeError("Private keyring exited before registration")
            time.sleep(0.05)
        else:
            raise RuntimeError("Private keyring registration timed out")
        desktop_checks(build)
    finally:
        terminate(daemon)


def desktop_checks(build):
    if os.environ.get("AI_SELECTION_FOCUS_TEST") == "1":
        manager = None
        try:
            with tempfile.TemporaryFile() as diagnostics:
                manager = subprocess.Popen(["kwin_x11", "--no-lockscreen"], stdout=diagnostics, stderr=diagnostics)
                deadline = time.monotonic() + 10
                while time.monotonic() < deadline:
                    if manager.poll() is not None:
                        raise RuntimeError("Private window manager exited before focus validation")
                    supported = subprocess.run(["xprop", "-root", "_NET_SUPPORTING_WM_CHECK"],
                                               capture_output=True, timeout=2)
                    if b"window id #" in supported.stdout:
                        break
                    time.sleep(0.05)
                else:
                    raise RuntimeError("Private window manager did not become ready")
                subprocess.run([str(build / "scope-controller-tests"), "writebackRequestsOriginalHostFocus"],
                               check=True, timeout=45)
        finally:
            terminate(manager)
        return
    if os.environ.get("AI_SELECTION_WRITEBACK_ONLY") == "1":
        subprocess.run([str(build / "agent-wake-tests")], check=True, timeout=60)
        subprocess.run([str(build / "scope-controller-tests"), "fcitxConfirmationOneShotAndInvalidation",
                        "wpsReadOnlyCompatibilityCapabilityAllowsDelayedWriteback",
                        "lateFcitxCapabilityAfterWritebackTerminalIsIgnored",
                        "invalidatedSelectionRejectsLateFcitxCapability",
                        "agentUnavailableAfterUnknownPreservesWritebackResult",
                        "repeatedAgentUnavailablePreservesUnknownWritebackResult"], check=True, timeout=60)
        fcitx_host_checks(build)
        return
    if os.environ.get("AI_SELECTION_SETTINGS_ONLY") == "1":
        subprocess.run([str(build / "settings-feedback-tests")], check=True, timeout=45)
        return
    if os.environ.get("AI_SELECTION_CONTROLLER_ONLY") == "1":
        subprocess.run([str(build / "settings-feedback-tests")], check=True, timeout=45)
        subprocess.run([str(build / "scope-controller-tests")], check=True, timeout=60)
        subprocess.run([str(build / "interface-tests")], check=True, timeout=15)
        return
    if os.environ.get("AI_SELECTION_FCITX_ONLY") == "1":
        subprocess.run([str(build / "scope-controller-tests"), "fcitxConfirmationOneShotAndInvalidation",
                        "lateFcitxCapabilityAfterWritebackTerminalIsIgnored",
                        "invalidatedSelectionRejectsLateFcitxCapability",
                        "agentUnavailableAfterUnknownPreservesWritebackResult",
                        "repeatedAgentUnavailablePreservesUnknownWritebackResult"],
                       check=True, timeout=30)
        fcitx_host_checks(build)
        return
    if os.environ.get("AI_SELECTION_HOSTS_ONLY") == "1":
        from real_host_checks import check_real_hosts
        check_real_hosts(build)
        return
    fixture = None
    try:
        fixture = subprocess.Popen([str(build / "selection-fixture")], stdout=subprocess.DEVNULL)
        time.sleep(2)
        if fixture.poll() is not None:
            raise RuntimeError("synthetic fixture did not start")
        subprocess.run([str(build / "active-selection-tests")], check=True, timeout=30)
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
        for name, expected in [("safe-viewport", "SAFE_VIEWPORT_TEXT"), ("safe-password", None)]:
            subprocess.run(["gdbus", "call", "--session", "--dest", "internal.SelectionFixture", "--object-path", "/fixture",
                "--method", "internal.SelectionFixture.SelectControl", name], check=True, capture_output=True, timeout=5)
            point = subprocess.run(["gdbus", "call", "--session", "--dest", "internal.SelectionFixture", "--object-path", "/fixture",
                "--method", "internal.SelectionFixture.ControlPoint", name], check=True, capture_output=True, text=True, timeout=5).stdout
            horizontal = re.search(r"'x': <(-?\d+)>", point).group(1)
            vertical = re.search(r"'y': <(-?\d+)>", point).group(1)
            output = subprocess.run([str(build / "selection-probe"), "--pid", str(fixture.pid), "--host-point", f"{horizontal},{vertical}"],
                                    check=True, capture_output=True, text=True, timeout=12)
            result = json.loads(output.stdout)
            if expected is None:
                assert result.get("error") == "POLICY_BLOCKED" and "text" not in result, result
            else:
                assert result.get("text") == expected, result
            print(f"PASS synthetic point/viewport privacy {name}", flush=True)
        rounding_environment = os.environ.copy()
        rounding_environment["QT_SCALE_FACTOR_ROUNDING_POLICY"] = "PassThrough"
        smoke = subprocess.run([str(build / "ai-selection"), "--diagnostic-only", "--quit-after-ms", "800"], env=rounding_environment,
                               check=True, timeout=12, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        assert not records(smoke.stderr), "application logs enabled by default"
        assert b"setHighDpiScaleFactorRoundingPolicy must be called" not in smoke.stderr, smoke.stderr
        print("PASS DTK window / private agent lifecycle", flush=True)
        logging_checks(build)
        settings_tests = build / "settings-feedback-tests"
        if settings_tests.exists():
            output = subprocess.run([str(settings_tests)], check=True, timeout=45, stderr=subprocess.PIPE)
            assert b"synthetic-ui-fixture" not in output.stderr and b"fixture.invalid" not in output.stderr
            events = records(output.stderr)
            codes = {record.get("code") for record in events if record["event"] == "settings.save.rejected"}
            assert {"ENDPOINT_HTTPS_REQUIRED", "ENDPOINT_RESPONSES_REQUIRED", "ENDPOINT_QUERY_FORBIDDEN", "MODEL_EMPTY"} <= codes
            assert any(record["event"] == "credentials.save.result" and record["success"] for record in events)
            assert any(record["event"] == "model.request.failed" and record["code"] == "CONFIG_INVALID" for record in events)
            print("PASS isolated settings save / test feedback / diagnostic privacy", flush=True)
        subprocess.run([str(build / "scope-controller-tests")], check=True, timeout=60)
        subprocess.run([str(build / "interface-tests")], check=True, timeout=15)
        subprocess.run([str(build / "primary-selection-tests")], check=True, timeout=20)
        subprocess.run([str(build / "x11-source-tests")], check=True, timeout=20)
        subprocess.run([str(build / "x11-gesture-tests")], check=True, timeout=30)
        terminate(fixture)
        fixture = None
        subprocess.run([str(build / "agent-wake-tests")], check=True, timeout=20)
        fcitx_host_checks(build)
        if os.environ.get("AI_SELECTION_REAL_HOST_CHECKS") == "1":
            from real_host_checks import check_real_hosts
            check_real_hosts(build)
        guard_tests = build / "desktop-guard-tests"
        if guard_tests.exists():
            for attempt in range(3):
                subprocess.run([str(guard_tests), str(build / "ai-selection-agent")], check=True, timeout=45)
                print(f"PASS isolated selection/lock lifecycle repetition {attempt + 1}/3", flush=True)
    finally:
        terminate(fixture)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--inside", action="store_true")
    parser.add_argument("--writeback-only", action="store_true", help="Check writeback guards and delayed UI in an isolated desktop")
    parser.add_argument("--focus-only", action="store_true", help="Check original-host focus using a private X11 window manager")
    parser.add_argument("--fcitx-only", action="store_true", help="Only check the actual Fcitx5 addon with a synthetic Qt host")
    parser.add_argument("--controller-only", action="store_true", help="Only check controller and bilingual UI with synthetic model responses")
    parser.add_argument("--settings-only", action="store_true", help="Only check settings with isolated configuration and synthetic credentials")
    parser.add_argument("--real-hosts", action="store_true", help="Also check installed Deepin Editor, Firefox and Deepin Terminal using synthetic documents")
    parser.add_argument("--host", action="append", choices=("editor", "browser", "terminal", "wps", "pdf"),
                        help="Limit optional real-host checks; repeat to select several")
    parser.add_argument("--hosts-only", action="store_true", help="Run optional host checks without the fixture suite")
    parser.add_argument("--browser-a11y", choices=("default", "forced"), default="default",
                        help="Default Firefox accessibility settings or explicit compatibility baseline")
    arguments = parser.parse_args()
    if (arguments.host or arguments.hosts_only) and not arguments.real_hosts:
        parser.error("--host and --hosts-only require --real-hosts")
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
            environment["AI_SELECTION_REAL_HOST_CHECKS"] = "1" if arguments.real_hosts else "0"
            environment["AI_SELECTION_WRITEBACK_ONLY"] = "1" if arguments.writeback_only else "0"
            environment["AI_SELECTION_FOCUS_TEST"] = "1" if arguments.focus_only else "0"
            environment["AI_SELECTION_FCITX_ONLY"] = "1" if arguments.fcitx_only else "0"
            environment["AI_SELECTION_CONTROLLER_ONLY"] = "1" if arguments.controller_only else "0"
            environment["AI_SELECTION_SETTINGS_ONLY"] = "1" if arguments.settings_only else "0"
            environment["AI_SELECTION_REAL_HOSTS"] = ",".join(arguments.host or ("editor", "browser", "terminal"))
            environment["AI_SELECTION_HOSTS_ONLY"] = "1" if arguments.hosts_only else "0"
            environment["AI_SELECTION_BROWSER_A11Y"] = arguments.browser_a11y
            for variable, suffix in [("XDG_RUNTIME_DIR", "runtime"), ("XDG_CONFIG_HOME", "config"),
                                     ("XDG_CACHE_HOME", "cache"), ("XDG_DATA_HOME", "data")]:
                folder = Path(directory) / suffix
                folder.mkdir(mode=0o700)
                environment[variable] = str(folder)
            subprocess.run(["dbus-run-session", f"--config-file={config}", "--", sys.executable, str(Path(__file__).resolve()),
                            "--inside", "--build", str(build)], env=environment, check=True, timeout=180)
    finally:
        os.close(reader)
        if writer is not None:
            os.close(writer)
        terminate(display)


if __name__ == "__main__":
    main()
