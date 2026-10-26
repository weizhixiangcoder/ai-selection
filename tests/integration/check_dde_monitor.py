"""Check the real DDE registration using an empty, private X display; never select text."""
import argparse
import ast
import json
import os
from pathlib import Path
import select
import socket
import struct
import subprocess
import time
import uuid


def registered_pids():
    output = subprocess.run(["gdbus", "call", "--session", "--dest", "org.deepin.dde.XEventMonitor1",
        "--object-path", "/org/deepin/dde/XEventMonitor1",
        "--method", "org.deepin.dde.XEventMonitor1.DebugGetPidAreasMap"],
        check=True, capture_output=True, text=True, timeout=5).stdout
    return json.loads(ast.literal_eval(output)[0])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    arguments = parser.parse_args()
    if not os.environ.get("DISPLAY") or not os.environ.get("DBUS_SESSION_BUS_ADDRESS"):
        raise RuntimeError("Requires a real DDE/X11 session; no desktop input will be generated")
    display = None
    agent = None
    parent = None
    child = None
    reader, writer = os.pipe()
    try:
        display = subprocess.Popen(["Xephyr", "-displayfd", str(writer), "-screen", "800x600",
            "-nolisten", "tcp", "-no-host-grab", "-ac"], pass_fds=(writer,),
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.close(writer)
        writer = None
        if not select.select([reader], [], [], 10)[0]:
            raise RuntimeError("Private X display allocation timed out")
        number = os.read(reader, 64).strip().decode("ascii")
        if not number.isdigit():
            raise RuntimeError("Invalid private X display")
        parent, child = socket.socketpair()
        environment = {**os.environ, "DISPLAY": f":{number}"}
        agent = subprocess.Popen([str(arguments.build.resolve() / "ai-selection-agent"), "--ipc-fd", str(child.fileno()),
            "--log-level", "debug", "--selection-backend", "dde"], pass_fds=(child.fileno(),), env=environment,
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        child.close()
        child = None
        parent.settimeout(0.2)
        buffer = bytearray()
        messages = []

        def send(kind, generation="", payload=None):
            frame = json.dumps({"version": 1, "type": kind, "message_id": str(uuid.uuid4()),
                "agent_generation": generation, "payload": payload or {}}).encode()
            parent.sendall(struct.pack(">I", len(frame)) + frame)

        def wait_for(predicate):
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline and agent.poll() is None:
                if predicate():
                    return
                try:
                    received = parent.recv(65536)
                except socket.timeout:
                    continue
                if not received:
                    break
                buffer.extend(received)
                while len(buffer) >= 4:
                    length = struct.unpack(">I", buffer[:4])[0]
                    if length <= 0 or length > 1048576:
                        raise RuntimeError("Invalid agent frame size")
                    if len(buffer) < length + 4:
                        break
                    messages.append(json.loads(buffer[4:length + 4]))
                    del buffer[:length + 4]
            raise RuntimeError("DDE agent registration/lock check timed out")

        send("Hello")
        wait_for(lambda: any(message["type"] == "Hello" for message in messages))
        generation = next(message["agent_generation"] for message in messages if message["type"] == "Hello")
        wait_for(lambda: any(message["type"] == "LockState" and message["payload"].get("known") for message in messages))
        state = next(message["payload"] for message in reversed(messages) if message["type"] == "LockState")
        send("PolicyUpdate", generation, {"enabled": True, "session_generation": str(uuid.uuid4())})
        if state.get("locked", True):
            wait_for(lambda: any(message["type"] == "PolicyAck" for message in messages))
            policy = next(message["payload"] for message in reversed(messages) if message["type"] == "PolicyAck")
            if policy.get("enabled") or str(agent.pid) in registered_pids():
                raise RuntimeError("Real locked session did not prevent registration")
            print("PASS real DDE: locked session correctly blocks capture and monitor registration", flush=True)
            print("SKIP unlocked native registration: unlock manually and rerun; no lock state was modified", flush=True)
        else:
            wait_for(lambda: any(message["type"] == "Capabilities" and message["payload"].get("dde_mouse") for message in messages))
            if str(agent.pid) not in registered_pids():
                raise RuntimeError("Registration is not attributed to the actual agent PID")
            print("PASS real DDE: unlocked guard, valid native monitor registration and actual agent PID", flush=True)
        if any(message["type"] in ("Candidate", "SelectionReady") for message in messages):
            raise RuntimeError("Unexpected selection on empty private display")
        send("Shutdown", generation)
        agent.communicate(timeout=8)
        if agent.returncode != 0 or str(agent.pid) in registered_pids():
            raise RuntimeError("Agent did not exit cleanly or leaked its registration")
        print("PASS real DDE: clean shutdown without leaked registration; no real desktop input or text reads", flush=True)
    finally:
        for endpoint in (parent, child):
            if endpoint is not None:
                endpoint.close()
        os.close(reader)
        if writer is not None:
            os.close(writer)
        for process in (agent, display):
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.communicate(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.communicate(timeout=5)


if __name__ == "__main__":
    main()
