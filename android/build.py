"""Build the Android remote app with the plain SDK tools (no Gradle).

  python build.py [output.apk]

Needs ANDROID_HOME (or the default SDK location) and a JDK (JAVA_HOME).
"""
import os
import pathlib
import shutil
import subprocess
import sys
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent  # Folder holding the repository
SDK = pathlib.Path(os.environ.get("ANDROID_HOME") or pathlib.Path(os.environ["LOCALAPPDATA"]) / "Android" / "Sdk")
JAVA = pathlib.Path(os.environ["JAVA_HOME"]) / "bin"


def newest(folder):
    return sorted(folder.iterdir())[-1]


def run(*command):
    subprocess.run([str(c) for c in command], check=True, creationflags=getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0))


def main():
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "published" / "ATSMiniRemote.apk")
    tools = newest(SDK / "build-tools")
    android = newest(SDK / "platforms") / "android.jar"
    work = ROOT / "BuildCache" / "android"
    shutil.rmtree(work, ignore_errors=True)
    for name in ("assets", "classes", "dex"):
        (work / name).mkdir(parents=True)

    # The app is the same page the radio serves
    header = (HERE.parent / "ats-mini" / "PageApp.h").read_text(encoding="utf-8")
    (work / "assets" / "app.html").write_text(header.split('R"HTML(', 1)[1].split(')HTML"', 1)[0], encoding="utf-8")

    run(tools / "aapt2.exe", "compile", "--dir", HERE / "res", "-o", work / "res.zip")
    run(tools / "aapt2.exe", "link", "-I", android, "--manifest", HERE / "AndroidManifest.xml",
        "-A", work / "assets", "-o", work / "unsigned.apk", work / "res.zip")
    run(JAVA / "javac.exe", "-nowarn", "-encoding", "utf-8", "--release", "11", "-cp", android,
        "-d", work / "classes", *HERE.rglob("*.java"))
    run(tools / "d8.bat", "--release", "--min-api", "26", "--lib", android, "--output", work / "dex",
        *(work / "classes").rglob("*.class"))
    with zipfile.ZipFile(work / "unsigned.apk", "a", zipfile.ZIP_DEFLATED) as apk:
        apk.write(work / "dex" / "classes.dex", "classes.dex")
    run(tools / "zipalign.exe", "-f", "4", work / "unsigned.apk", work / "aligned.apk")

    # A local self-signed key; keep it so updates install over the old app
    key = ROOT / "tools" / "atsmini-debug.keystore"
    if not key.exists():
        run(JAVA / "keytool.exe", "-genkeypair", "-keystore", key, "-storepass", "android", "-keypass", "android",
            "-alias", "atsmini", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=ATS-Mini Remote")
    out.parent.mkdir(parents=True, exist_ok=True)
    run(tools / "apksigner.bat", "sign", "--ks", key, "--ks-pass", "pass:android", "--key-pass", "pass:android",
        "--out", out, work / "aligned.apk")
    run(tools / "apksigner.bat", "verify", out)
    print("BUILD OK", out)


if __name__ == "__main__":
    main()
