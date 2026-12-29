"""Exercise the actual Activity, JNI compiler and persisted palette on an emulator."""
import re
import subprocess
import time
import xml.etree.ElementTree as ET

def adb(*args):
    return subprocess.check_output(["adb", *args], timeout=30).decode()

def lookup(prefix, click=False):
    for _ in range(8):
        adb("shell", "uiautomator", "dump", "/sdcard/window.xml")
        root = ET.fromstring(adb("exec-out", "cat", "/sdcard/window.xml"))
        for node in root.iter("node"):
            if node.get("text", "").startswith(prefix):
                if click:
                    x, y, r, b = map(int, re.findall(r"\d+", node.get("bounds")))
                    adb("shell", "input", "tap", str((x+r)//2), str((y+b)//2))
                return node
        time.sleep(1)
    raise AssertionError("Missing control " + prefix + " in " + ET.tostring(root, encoding="unicode")[:4000])

app = "org.ht9.tinycpp"
def start():
    adb("shell", "am", "start", "-W", "-n", app + "/.Main")
    lookup("TinyCPP   0.")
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
