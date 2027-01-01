"""Exercise the actual Activity, JNI compiler and persisted palette on an emulator."""
from pathlib import Path
import re
import subprocess
import time
import xml.etree.ElementTree as ET

def adb(*args):
    return subprocess.check_output(["adb", *args], timeout=30).decode()

def tap(node):
    x, y, r, b = map(int, re.findall(r"\d+", node.get("bounds")))
    adb("shell", "input", "tap", str((x+r)//2), str((y+b)//2))

def window():
    adb("shell", "uiautomator", "dump", "/sdcard/window.xml")
    return ET.fromstring(adb("exec-out", "cat", "/sdcard/window.xml"))

def wait_for_launcher(root):
    # Slow cold boots can leave the system launcher's ANR over the Activity.
    # Only acknowledge that specific system dialog. Never dismiss app errors.
    alert = root.find(".//node[@resource-id='android:id/alertTitle']")
    if alert is not None and alert.get("package") == "android" and alert.get("text") == "Pixel Launcher isn't responding":
        wait = root.find(".//node[@resource-id='android:id/aerr_wait']")
        if wait is not None:
            print("Waiting for the system launcher during emulator boot", flush=True)
            tap(wait)
            time.sleep(2)
            return True
    return False

def lookup(prefix, click=False):
    for _ in range(8):
        root = window()
        if wait_for_launcher(root):
            continue
        for node in root.iter("node"):
            if node.get("package") == app and node.get("text", "").startswith(prefix):
                if click:
                    tap(node)
                return node
        time.sleep(1)
    raise AssertionError("Missing control " + prefix + " in " + ET.tostring(root, encoding="unicode")[:4000])

def compile_example():
    # A launcher dialog can consume the first tap. Only retry this initial
    # compile, and only while the same snapshot still shows an idle Activity.
    taps = 0
    started = False
    status = None
    for _ in range(16):
        root = window()
        if wait_for_launcher(root):
            continue
        nodes = [n for n in root.iter("node") if n.get("package") == app]
        # Main places its status label immediately after the source editor.
        label = next((b for a, b in zip(nodes, nodes[1:])
                      if a.get("class") == "android.widget.EditText" and
                      b.get("class") == "android.widget.TextView"), None)
        if label is not None:
            status = label.get("text", "")
            if status.startswith("ELF64"):
                assert taps and re.fullmatch(r"ELF64 · [1-9][0-9]* bytes", status), status
                return
            if status.startswith("Compiling"):
                started = True
            elif not status.startswith("Ready ·"):
                raise AssertionError(f"Unexpected compiler status after {taps} taps: {status!r}")
            elif not started and taps < 3:
                button = next((n for n in nodes if n.get("class") == "android.widget.Button"
                               and n.get("text") == "Compile" and n.get("enabled") == "true"
                               and n.get("clickable") == "true"), None)
                if button is not None:
                    taps += 1
                    print(f"Initial Compile tap {taps}/3", flush=True)
                    tap(button)
        time.sleep(1)
    raise AssertionError(f"Missing ELF64 after {taps} Compile taps, last status {status!r} in "
                         + ET.tostring(root, encoding="unicode")[:4000])

version = re.search(r'^#define TCPP_VERSION "([^"]+)"', Path("version.h").read_text(), re.M).group(1)
app = "org.ht9.tinycpp"
def start():
    adb("shell", "am", "start", "-W", "-n", app + "/.Main")
    assert lookup("TinyCPP   ").get("text") == "TinyCPP   " + version
start()
compile_example()
assert lookup("Save .o").get("enabled") == "true"
lookup("Theme", True)
lookup("dark", True)
lookup("Theme · dark")
adb("shell", "am", "force-stop", app)
start()
lookup("Theme · dark")
print("Activity, JNI ELF generation, theme persistence OK")
