#!/usr/bin/env python3
import argparse
from collections import Counter
import hashlib
import itertools
import json
import os
from pathlib import Path
import queue
import re
import shlex
import subprocess
import tempfile
import threading
import time

import dbus
from dbus.lowlevel import MethodCallMessage


ROOT = Path(__file__).resolve().parents[2]
SERVICE = "org.deepin.AISelection.FcitxBridge1"
FRONTEND = "org.fcitx.Fcitx5"
IC_INTERFACE = "org.fcitx.Fcitx.InputContext1"
CONTROL = "org.example.SelectionFocusProbe"


def validate(records, rounds):
    allowed_events = {"READY", "BEGIN", "BARRIER", "GATE_ENTER", "GATE_RELEASE", "CAPTURE_READ",
                      "NATIVE_CREATE", "NATIVE_DESTROY", "NATIVE_FOCUS_IN", "NATIVE_FOCUS_OUT"}
    keys = {"event", "round", "sequence", "monotonic_us", "focused", "target_known", "focused_target",
            "same_as_event", "same_as_latest_in"}
    for index, event in enumerate(records):
        assert set(event) == keys and event["event"] in allowed_events, "Unbounded native event"
        assert event["sequence"] == index + 1, "Lost or reordered native event"
        if index:
            assert event["monotonic_us"] >= records[index - 1]["monotonic_us"], "Nonmonotonic time"
    summary = {}
    for item in rounds:
        events = [event for event in records if event["round"] == item["round"]]
        names = [event["event"] for event in events]
        captures = [event for event in events if event["event"] == "CAPTURE_READ"]
        assert len(captures) == 1 and names[0] == "BEGIN" and "BARRIER" in names, "Incomplete round"
        capture = captures[0]
        expected = "CAPTURE_NO_CONTEXT" if not capture["focused"] else (
            "CAPTURE_READY" if capture["focused_target"] else "CAPTURE_PROGRAM_MISMATCH")
        assert item["code"] == expected, "Reply disagrees with actual Capture read"
        scenario = item["scenario"]
        if scenario == "settled_in":
            assert item["code"] == "CAPTURE_READY"
        if scenario in ("settled_out", "in_then_out", "explicit_gap", "destroyed"):
            assert item["code"] == "CAPTURE_NO_CONTEXT"
        if scenario in ("in_then_out", "explicit_gap"):
            assert names.index("NATIVE_FOCUS_IN") < names.index("NATIVE_FOCUS_OUT") < names.index("CAPTURE_READ")
        if scenario in ("queued_in", "queued_cycle", "queued_burst", "ungated_in", "ungated_cycle", "explicit_gap"):
            assert "NATIVE_FOCUS_IN" in names, "Missing actual FocusIn dispatch"
        if scenario == "queued_cycle" and item["code"] == "CAPTURE_NO_CONTEXT":
            assert "NATIVE_FOCUS_IN" in names[names.index("CAPTURE_READ") + 1:], "No focus recovery evidence"
        if scenario == "other_ic":
            assert capture["focused"] and not capture["focused_target"]
            assert item["code"] == "CAPTURE_PROGRAM_MISMATCH"
        if scenario.startswith("queued_"):
            assert names.index("GATE_ENTER") < names.index("GATE_RELEASE") < names.index("CAPTURE_READ")
        capture_index = names.index("CAPTURE_READ")
        item["in_after_capture"] = "NATIVE_FOCUS_IN" in names[capture_index + 1:]
        item["out_before_capture"] = "NATIVE_FOCUS_OUT" in names[:capture_index]
        key = item["client_topology"] + "/" + scenario
        summary.setdefault(key, Counter())[item["code"]] += 1
    return {key: dict(counts) for key, counts in summary.items()}


def stop(process):
    if process is not None and process.poll() is None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait(timeout=5)


def run(output, repetitions, shared_header=None):
    output.mkdir(parents=True, exist_ok=False)
    records = []
    rounds = []
    events = queue.Queue()
    reader_errors = []
    reader = None
    complete = False
    fixture = daemon = None
    connections = []
    with tempfile.TemporaryDirectory(prefix="selection-native-order-") as directory:
        temporary = Path(directory)
        source = (ROOT / "src/fcitx-bridge/bridge.cpp").read_text()
        needle = "auto *context = instance_->inputContextManager().lastFocusedInputContext();"
        if source.count(needle) != 1:
            raise RuntimeError("Capture instrumentation point changed; inspect manually")
        source = source.replace('#include "bridge.h"', '#include "bridge.h"\nvoid selectionNativeCaptureProbe(fcitx::InputContext *);', 1)
        source = source.replace(needle, needle + "\n    selectionNativeCaptureProbe(context);", 1)
        include_directory = ROOT / "src/fcitx-bridge"
        if shared_header:
            header = (ROOT / "src/fcitx-bridge/bridge.h").read_text()
            member = "fcitx::dbus::Bus connection_;"
            constructor = "connection_(fcitx::dbus::BusType::Session)"
            if header.count(member) != 1 or source.count(constructor) != 1:
                raise RuntimeError("Shared-bus experiment points changed; inspect manually")
            (temporary / "bridge.h").write_text(header.replace(member, "fcitx::dbus::Bus &connection_;", 1))
            source = source.replace('#include "bridge.h"', '#include "bridge.h"\n#include <fcitx/addonmanager.h>\n'
                                    '#include "dbus_public.h"', 1)
            source = source.replace(constructor,
                'connection_(*instance->addonManager().addon("dbus", true)->call<fcitx::IDBusModule::bus>())', 1)
            (temporary / "dbus_public.h").write_bytes(shared_header.read_bytes())
            include_directory = temporary
        generated = temporary / "instrumented-bridge.cpp"
        generated.write_text(source)
        generated_fixture = temporary / "probe.cpp"
        fixture_source = (ROOT / "tests/integration/fcitx_focus_order_fixture.cpp").read_text()
        generated_fixture.write_text(fixture_source.replace('#include "fcitx-bridge/bridge.h"', '#include "bridge.h"', 1))
        binary = temporary / "libselection-native-probe.so"
        flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "Fcitx5Core"], text=True))
        subprocess.run(["g++", "-std=c++17", "-shared", "-fPIC", "-O0", "-g", "-I" + str(ROOT / "src"),
                        "-I" + str(include_directory), str(generated),
                        str(generated_fixture),
                        "-o", str(binary), *flags], check=True)
        addon = temporary / "fcitx5/addon"
        addon.mkdir(parents=True)
        (addon / "selection-native-probe.conf").write_text(
            "[Addon]\nName=Selection Native Probe\nType=SharedLibrary\nLibrary=libselection-native-probe\n"
            "Category=Module\nOnDemand=False\n[Addon/Dependencies]\n0=dbusfrontend\n")
        services = temporary / "empty-services"
        services.mkdir()
        config = temporary / "bus.conf"
        config.write_text((ROOT / "tests/integration/session-bus.conf").read_text().replace("@SERVICE_DIR@", str(services)))
        gate_read, gate_write = os.pipe()
        try:
            daemon = subprocess.Popen(["dbus-daemon", "--nofork", "--print-address=1", "--config-file=" + str(config)],
                                      stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            address = daemon.stdout.readline().strip()
            if not address.startswith("unix:") or address == os.environ.get("DBUS_SESSION_BUS_ADDRESS"):
                raise RuntimeError("Private bus allocation failed")
            environment = os.environ.copy()
            for name in ("DISPLAY", "WAYLAND_DISPLAY", "SESSION_MANAGER", "AT_SPI_BUS_ADDRESS", "DBUS_SESSION_BUS_PID"):
                environment.pop(name, None)
            runtime = temporary / "runtime"
            runtime.mkdir(mode=0o700)
            environment.update(DBUS_SESSION_BUS_ADDRESS=address, XDG_CONFIG_HOME=str(temporary / "config"),
                               XDG_DATA_HOME=str(temporary / "data"), XDG_CACHE_HOME=str(temporary / "cache"),
                               XDG_RUNTIME_DIR=str(runtime), XDG_DATA_DIRS=str(temporary) + ":/usr/local/share:/usr/share",
                               FCITX_ADDON_DIRS=str(temporary) + ":/usr/lib/x86_64-linux-gnu/fcitx5:/usr/lib/fcitx5",
                               AI_SELECTION_PROBE_GATE_FD=str(gate_read))
            with (temporary / "fixture-stderr.log").open("w") as errors:
                fixture = subprocess.Popen(["fcitx5", "--disable=all", "--enable=dbus,dbusfrontend,keyboard,selection-native-probe"],
                                           env=environment, pass_fds=(gate_read,), stdout=subprocess.PIPE,
                                           stderr=errors, text=True, bufsize=1)

            def collect():
                try:
                    for line in fixture.stdout:
                        event = json.loads(line)
                        records.append(event)
                        events.put(event)
                except (ValueError, OSError) as error:
                    reader_errors.append(type(error).__name__)

            reader = threading.Thread(target=collect, daemon=True)
            reader.start()

            def wait_event(name, number=0):
                deadline = time.monotonic() + 10
                while True:
                    try:
                        event = events.get(timeout=max(0, deadline - time.monotonic()))
                    except queue.Empty:
                        if name == "READY":
                            print((temporary / "fixture-stderr.log").read_text())
                        raise RuntimeError("Native probe event deadline exceeded") from None
                    if event["event"] == name and event["round"] != number:
                        raise RuntimeError("Native probe handshake round mismatch")
                    if event["event"] == name:
                        return event

            wait_event("READY")
            client = dbus.bus.BusConnection(address)
            connections.append(client)
            control = dbus.Interface(client.get_object(CONTROL, "/probe", introspect=False), CONTROL)
            frontend = dbus.Interface(client.get_object(FRONTEND, "/org/freedesktop/portal/inputmethod", introspect=False),
                                      "org.fcitx.Fcitx.InputMethod1")
            same_server_connection = client.get_name_owner(FRONTEND) == client.get_name_owner(SERVICE)
            if same_server_connection != bool(shared_header):
                raise RuntimeError("Unexpected server connection topology")
            context_path, _ = frontend.CreateInputContext(dbus.Array([
                dbus.Struct(("program", "synthetic-order-editor"), signature="ss"),
                dbus.Struct(("display", "x11:"), signature="ss")], signature="(ss)"), timeout=2)
            context = dbus.Interface(client.get_object(FRONTEND, context_path, introspect=False), IC_INTERFACE)
            bridge = dbus.Interface(client.get_object(SERVICE, "/org/deepin/AISelection/FcitxBridge1", introspect=False), SERVICE)
            peer = dbus.bus.BusConnection(address)
            connections.append(peer)
            peer_bridge = dbus.Interface(peer.get_object(SERVICE, "/org/deepin/AISelection/FcitxBridge1", introspect=False), SERVICE)
            other_path, _ = frontend.CreateInputContext(dbus.Array([
                dbus.Struct(("program", "synthetic-other-editor"), signature="ss")], signature="(ss)"), timeout=2)
            other = dbus.Interface(client.get_object(FRONTEND, other_path, introspect=False), IC_INTERFACE)

            def routed(connection):
                connection.flush()
                connection.call_blocking("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                         "GetId", "", (), timeout=2)

            def send(destination, path, interface, member):
                message = MethodCallMessage(destination, path, interface, member)
                message.set_no_reply(True)
                client.send_message(message)

            number = 0
            scenarios = ("settled_in", "settled_out", "in_then_out", "explicit_gap", "other_ic",
                         "queued_in", "queued_cycle", "queued_burst", "ungated_in", "ungated_cycle")
            topologies = (("same_client", client, bridge), ("separate_clients", peer, peer_bridge))
            for (topology, capture_client, active_bridge), scenario in itertools.product(topologies, scenarios):
                for _ in range(repetitions):
                    other.FocusOut(timeout=2)
                    context.FocusOut(timeout=2)
                    number += 1
                    control.Begin(dbus.UInt32(number), timeout=2)
                    if scenario in ("settled_in", "in_then_out", "explicit_gap", "queued_cycle", "ungated_cycle"):
                        context.FocusIn(timeout=2)
                    if scenario in ("in_then_out", "explicit_gap"):
                        context.FocusOut(timeout=2)
                    if scenario == "other_ic":
                        other.FocusIn(timeout=2)
                    if scenario.startswith("queued_"):
                        send(CONTROL, "/probe", CONTROL, "Gate")
                        client.flush()
                        wait_event("GATE_ENTER", number)
                    if scenario in ("queued_cycle", "ungated_cycle"):
                        send(FRONTEND, str(context_path), IC_INTERFACE, "FocusOut")
                    if scenario in ("queued_in", "queued_cycle", "queued_burst", "ungated_in", "ungated_cycle"):
                        send(FRONTEND, str(context_path), IC_INTERFACE, "FocusIn")
                        if scenario == "queued_burst":
                            send(FRONTEND, str(context_path), IC_INTERFACE, "FocusOut")
                            send(FRONTEND, str(context_path), IC_INTERFACE, "FocusIn")
                        client.flush()
                    if scenario.startswith("queued_"):
                        if capture_client is not client:
                            routed(client)
                        message = MethodCallMessage(SERVICE, "/org/deepin/AISelection/FcitxBridge1", SERVICE, "Capture")
                        message.append("synthetic selection", "synthetic-order-editor", signature="ss")
                        replies = []
                        pending = capture_client.send_message_with_reply(message, replies.append, timeout_s=2)
                        routed(capture_client)
                        os.write(gate_write, b"1")
                        pending.block()
                        if len(replies) != 1 or replies[0].get_type() != dbus.lowlevel.MESSAGE_TYPE_METHOD_RETURN:
                            raise RuntimeError("Queued Capture transport failed")
                        result = str(replies[0].get_args_list()[0])
                    else:
                        result = str(active_bridge.Capture("synthetic selection", "synthetic-order-editor", timeout=2))
                    code = "CAPTURE_READY" if re.fullmatch("[0-9a-f]{32}", result) else result
                    if code not in ("CAPTURE_READY", "CAPTURE_NO_CONTEXT", "CAPTURE_PROGRAM_MISMATCH"):
                        raise RuntimeError("Unexpected bounded Capture result")
                    if code == "CAPTURE_READY":
                        active_bridge.Cancel(result, timeout=2)
                    if scenario == "explicit_gap":
                        context.FocusIn(timeout=2)
                    other.FocusOut(timeout=2)
                    context.FocusOut(timeout=2)
                    control.Barrier(timeout=2)
                    wait_event("BARRIER", number)
                    rounds.append({"round": number, "client_topology": topology, "scenario": scenario, "code": code})
            number += 1
            control.Begin(dbus.UInt32(number), timeout=2)
            context.FocusIn(timeout=2)
            context.DestroyIC(timeout=2)
            result = str(bridge.Capture("synthetic selection", "synthetic-order-editor", timeout=2))
            control.Barrier(timeout=2)
            wait_event("BARRIER", number)
            rounds.append({"round": number, "client_topology": "same_client", "scenario": "destroyed", "code": result})
            other.DestroyIC(timeout=2)
            control.Quit(timeout=2)
            fixture.wait(timeout=5)
            reader.join(timeout=5)
            if fixture.returncode or reader.is_alive() or reader_errors:
                raise RuntimeError("Native probe did not finish cleanly")
            summary = validate(records, rounds)
            manifest = {"completed": True, "production_changed": False, "private_bus": True,
                        "desktop_input": False, "commits_sent": 0, "repetitions": repetitions,
                        "source_sha256": hashlib.sha256((ROOT / "src/fcitx-bridge/bridge.cpp").read_bytes()).hexdigest(),
                        "server_connections_shared": same_server_connection, "summary": summary}
            if shared_header:
                manifest["module_header_sha256"] = hashlib.sha256(shared_header.read_bytes()).hexdigest()
            (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
            complete = True
            print(json.dumps(summary, indent=2))
        finally:
            os.close(gate_read)
            os.close(gate_write)
            for connection in connections:
                connection.close()
            stop(fixture)
            if reader is not None:
                reader.join(timeout=5)
            stop(daemon)
            (output / "native-events.jsonl").write_text("".join(json.dumps(event) + "\n" for event in records))
            (output / "rounds.jsonl").write_text("".join(json.dumps(item) + "\n" for item in rounds))
            if not complete:
                (output / "manifest.json").write_text(json.dumps({"completed": False, "invalid_reason": "experiment_did_not_complete"}) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Private Fcitx native focus-order experiment; no desktop input or commit")
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--repetitions", type=int, default=100)
    parser.add_argument("--shared-bus-header", type=Path,
                        help="Test-only shared module bus variant, using a separately verified official dbus_public.h")
    arguments = parser.parse_args()
    if not 1 <= arguments.repetitions <= 1000:
        parser.error("repetitions must be between 1 and 1000")
    run(arguments.output.resolve(), arguments.repetitions, arguments.shared_bus_header)
