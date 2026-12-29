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

def lookup(prefix, click=False):
    for _ in range(8):
        adb("shell", "uiautomator", "dump", "/sdcard/window.xml")
        root = ET.fromstring(adb("exec-out", "cat", "/sdcard/window.xml"))
        # Slow cold boots can leave the system launcher's ANR over the Activity.
        # Only acknowledge that specific system dialog. Never dismiss app errors.
        alert = root.find(".//node[@resource-id='android:id/alertTitle']")
        if alert is not None and alert.get("package") == "android" and alert.get("text") == "Pixel Launcher isn't responding":
            wait = root.find(".//node[@resource-id='android:id/aerr_wait']")
            if wait is not None:
                print("Waiting for the system launcher during emulator boot")
                tap(wait)
                time.sleep(2)
                continue
        for node in root.iter("node"):
            if node.get("package") == app and node.get("text", "").startswith(prefix):
                if click:
                    tap(node)
                return node
        time.sleep(1)
    raise AssertionError("Missing control " + prefix + " in " + ET.tostring(root, encoding="unicode")[:4000])

version = re.search(r'^#define TCPP_VERSION "([^"]+)"', Path("version.h").read_text(), re.M).group(1)
app = "org.ht9.tinycpp"
def start():
    adb("shell", "am", "start", "-W", "-n", app + "/.Main")
    assert lookup("TinyCPP   ").get("text") == "TinyCPP   " + version
start()
lookup("Compile", True)
assert "bytes" in lookup("ELF64").get("text")
assert lookup("Save .o").get("enabled") == "true"
lookup("Theme", True)
lookup("dark", True)
lookup("Theme · dark")
adb("shell", "am", "force-stop", app)
start()
lookup("Theme · dark")
print("Activity, JNI ELF generation, theme persistence OK")
