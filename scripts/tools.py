"""Общо откриване на инструментите (PlatformIO, Java 17+, Android SDK, Node) за build скриптовете."""
import os
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
HOME = Path(os.environ.get("USERPROFILE", str(Path.home())))
LOCALAPPDATA = Path(os.environ.get("LOCALAPPDATA", str(HOME / "AppData" / "Local")))


def find_pio():
    for cand in [shutil.which("pio"), HOME / ".local" / "bin" / "pio.exe", HOME / ".platformio" / "penv" / "Scripts" / "pio.exe"]:
        if cand and Path(cand).exists():
            return str(cand)
    return None


def java_major(java_exe):
    try:
        out = subprocess.run([java_exe, "-version"], capture_output=True, text=True, timeout=30).stderr
        ver = out.split('"')[1] if '"' in out else ""
        major = ver.split(".")[0]
        if major == "1":
            major = ver.split(".")[1]
        return int(major)
    except Exception:
        return 0


def find_java_home():
    cands = []
    if os.environ.get("JAVA_HOME"):
        cands.append(Path(os.environ["JAVA_HOME"]))
    cands += [Path(r"C:\Program Files\Android\Android Studio\jbr"), Path(r"C:\Program Files\Android\Android Studio\jre")]
    for base in [Path(r"C:\Program Files\Eclipse Adoptium"), Path(r"C:\Program Files\Java"), Path(r"C:\Program Files\Microsoft")]:
        if base.exists():
            cands += sorted(base.iterdir(), reverse=True)
    for c in cands:
        exe = c / "bin" / "java.exe"
        if exe.exists() and java_major(str(exe)) >= 17:
            return str(c)
    return None


def find_android_sdk():
    for c in [os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"), LOCALAPPDATA / "Android" / "Sdk"]:
        if c and (Path(c) / "platform-tools").exists():
            return str(c)
    return None


def find_node():
    return shutil.which("node")


def find_adb():
    sdk = find_android_sdk()
    if sdk and (Path(sdk) / "platform-tools" / "adb.exe").exists():
        return str(Path(sdk) / "platform-tools" / "adb.exe")
    return shutil.which("adb")
