import json
import os
from pathlib import Path
import shlex
import shutil
import signal
import subprocess
import threading
import time
import zipfile

if os.environ.get("AI_SELECTION_ISOLATED_NATIVE_PROBE") != "1":
    raise SystemExit("Isolated experiment only: read repro/README.md before opting in")

ROOT = Path("/tmp/ai-selection-wps-native-validation-20261103")
REPO = Path("/home/wzx/ai-selection")
ROOT.mkdir(mode=0o700, exist_ok=True)
processes = []
streams = []
stop = threading.Event()

def launch(arguments, environment, filename, **kwargs):
    stream = open(ROOT / filename, "wb")
    streams.append(stream)
    process = subprocess.Popen(arguments, env=environment, stdout=stream, stderr=stream,
                               start_new_session=True, **kwargs)
    processes.append(process)
    return process

def finish(*args):
    stop.set()

signal.signal(signal.SIGTERM, finish)
signal.signal(signal.SIGINT, finish)
for folder in ("runtime", "config/internal.ai-selection", "wm-runtime", "addon/fcitx5/addon", "services"):
    (ROOT / folder).mkdir(mode=0o700, parents=True, exist_ok=True)
bridge = (REPO / "src/fcitx-bridge/bridge.cpp").read_text()
needle = "auto *context = instance_->inputContextManager().lastFocusedInputContext();"
assert bridge.count(needle) == 1
bridge = bridge.replace("#include \"bridge.h\"", "#include \"bridge.h\"\nvoid selectionNativeCaptureProbe(fcitx::InputContext *);")
bridge = bridge.replace(needle, needle + "\n    selectionNativeCaptureProbe(context);")
(ROOT / "bridge.cpp").write_text(bridge)
probe = (REPO / "tests/integration/fcitx_focus_order_fixture.cpp").read_text()
probe = probe.replace("synthetic-order-editor", "wps")
probe = probe.replace("              << \"}\";", """              << ",\\\"event_wps\\\":" << (context && context->program() == "wps" ? "true" : "false")
              << ",\\\"focused_wps\\\":" << (focused && focused->program() == "wps" ? "true" : "false")
              << "}";""")
(ROOT / "probe.cpp").write_text(probe)
flags = shlex.split(subprocess.check_output(["pkg-config", "--cflags", "--libs", "Fcitx5Core"], text=True))
subprocess.run(["g++", "-std=c++17", "-shared", "-fPIC", "-O0", "-g", "-I" + str(REPO / "src"),
                "-I" + str(REPO / "src/fcitx-bridge"), str(ROOT / "bridge.cpp"), str(ROOT / "probe.cpp"),
                "-o", str(ROOT / "libselection-native-probe.so"), *flags], check=True)
(ROOT / "addon/fcitx5/addon/selection-native-probe.conf").write_text(
    "[Addon]\nName=Selection Native Probe\nType=SharedLibrary\nLibrary=libselection-native-probe\n"
    "Category=Module\nOnDemand=False\n[Addon/Dependencies]\n0=dbusfrontend\n")
shutil.copyfile("/usr/share/dbus-1/services/org.a11y.Bus.service", ROOT / "services/org.a11y.Bus.service")
template = (REPO / "tests/integration/session-bus.conf").read_text()
(ROOT / "bus.conf").write_text(template.replace("@SERVICE_DIR@", str(ROOT / "services")))
(ROOT / "config/internal.ai-selection/ai-selection-dev.conf").write_text(
    "[ai]\nmode=local\n[local]\nendpoint=http://127.0.0.1:18892/api/chat\nmodel=synthetic-validation\n"
    "[capture]\nenabled=true\nprimaryCompatibility=true\nprimaryCompatibilityAcknowledged=true\n"
    "[writeback]\nfcitxEnabled=true\n[ui]\nlanguage=en_US\n")
document = ROOT / "AI_SELECTION_SYNTHETIC_NATIVE.docx"
paragraphs = "".join(f"<w:p><w:pPr><w:spacing w:after=\"0\" w:line=\"480\" w:lineRule=\"exact\"/></w:pPr><w:r><w:rPr><w:sz w:val=\"36\"/></w:rPr><w:t>Alpha{number:02d} synthetic validation row {number:02d}</w:t></w:r></w:p>" for number in range(1, 13))
with zipfile.ZipFile(document, "w") as archive:
    archive.writestr("[Content_Types].xml", "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/></Types>")
    archive.writestr("_rels/.rels", "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/></Relationships>")
    archive.writestr("word/document.xml", "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"><w:body>" + paragraphs + "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1080\" w:right=\"1080\" w:bottom=\"1080\" w:left=\"1080\"/></w:sectPr></w:body></w:document>")
shutil.copyfile(document, ROOT / "original.docx")
gate_read, gate_write = os.pipe()
try:
    bus_address = ROOT / "bus-address"
    address_stream = open(bus_address, "wb")
    daemon = subprocess.Popen(["dbus-daemon", "--nofork", "--config-file=" + str(ROOT / "bus.conf"), "--print-address=1"], stdout=address_stream, stderr=subprocess.DEVNULL, start_new_session=True)
    processes.append(daemon)
    for attempt in range(100):
        if bus_address.stat().st_size:
            break
        time.sleep(.05)
    address = bus_address.read_text().strip()
    base = dict(os.environ, DISPLAY=":1", DBUS_SESSION_BUS_ADDRESS=address, QT_IM_MODULE="fcitx",
                QT_SCALE_FACTOR="1", XDG_SESSION_TYPE="x11", GIO_USE_VFS="local", GTK_USE_PORTAL="0")
    for variable in ("AT_SPI_BUS_ADDRESS", "AI_SELECTION_SYNTHETIC_SESSION", "QT_QPA_PLATFORMTHEME", "QT_PLUGIN_PATH", "SESSION_MANAGER"):
        base.pop(variable, None)
    if Path("/tmp/.X11-unix/X1").exists():
        raise RuntimeError("Occupied display")
    launch(["Xephyr", ":1", "-screen", "1400x1050", "-no-host-grab", "-ac", "-nolisten", "tcp"], os.environ.copy(), "xephyr.log")
    for attempt in range(100):
        if subprocess.run(["xdpyinfo"], env=base, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
            break
        time.sleep(.05)
    desktop = launch([str(REPO / "build/selection-fixture"), "--desktop-services"], dict(base, AI_SELECTION_SYNTHETIC_SESSION="1"), "desktop.log")
    addonenv = dict(base, FCITX_ADDON_DIRS=str(ROOT) + ":/usr/lib/x86_64-linux-gnu/fcitx5",
                    XDG_DATA_DIRS=str(ROOT / "addon") + ":/usr/local/share:/usr/share",
                    XDG_CONFIG_HOME=str(ROOT / "fcitx-config"), AI_SELECTION_PROBE_GATE_FD=str(gate_read))
    fcitx = launch(["fcitx5", "--disable=all", "--enable=dbus,dbusfrontend,keyboard,selection-native-probe"], addonenv, "native-raw.log", pass_fds=(gate_read,))
    time.sleep(1)
    wm = launch(["dbus-run-session", "--", "kwin_x11", "--replace"], dict(base, XDG_RUNTIME_DIR=str(ROOT / "wm-runtime")), "wm.log")
    time.sleep(2)
    gui = launch(["/usr/bin/ai-selection", "--background", "--log-level", "debug"], dict(base, XDG_RUNTIME_DIR=str(ROOT / "runtime"), XDG_CONFIG_HOME=str(ROOT / "config")), "product.log")
    time.sleep(2)
    wps = launch(["/usr/bin/wps", "-multiply", str(document)], base, "wps.log")
    (ROOT / "environment.json").write_text(json.dumps({"DISPLAY": ":1", "DBUS_SESSION_BUS_ADDRESS": address,
        "gui_pid": gui.pid, "fcitx_pid": fcitx.pid, "session_pid": os.getpid()}, indent=2))
    print("READY private native-WPS diagnostic environment", flush=True)
    while not stop.wait(1):
        if gui.poll() is not None or fcitx.poll() is not None:
            raise RuntimeError("Diagnostic process exited")
finally:
    for process in reversed(processes):
        if process.poll() is None:
            try:
                os.killpg(process.pid, signal.SIGTERM)
                process.wait(timeout=5)
            except ProcessLookupError:
                pass
            except subprocess.TimeoutExpired:
                os.killpg(process.pid, signal.SIGKILL)
                process.wait(timeout=5)
    os.close(gate_read)
    os.close(gate_write)
    for stream in streams:
        stream.close()
