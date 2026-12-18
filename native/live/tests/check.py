"""Windows process tests using only the test build, fake ADB and fake DHU."""
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

EXE = Path(sys.argv[1]).resolve()
if EXE.name != "live_fixture.exe" or os.name != "nt" or not __debug__:
    raise SystemExit("Use the Windows live_fixture.exe test build and enable assertions")
OVERRIDES = ("ADB_SERVER_SOCKET", "ANDROID_ADB_SERVER_ADDRESS",
             "ANDROID_ADB_SERVER_PORT", "ANDROID_SERIAL")
CLEAN = {k: v for k, v in os.environ.items()
         if k.upper() not in (*OVERRIDES, "EV_FAKE_ADB", "EV_FAKE_DHU")}
PROGRAMS = (EXE.name, "fake_adb.exe", "fake_dhu.exe")


def check(run, *, answers="LIVE\ny\ny\n\n", view="UNKNOWN", rotary="UNKNOWN",
          cleanup="OK", events="open dhu close", missing=None, invalid=False,
          basic=False, end="NA", clue="NA", status=1, detached=False, **env):
    with tempfile.TemporaryDirectory(prefix="Evo Live ") as work:
        folder = Path(work)
        files = set(PROGRAMS) - {missing}
        for name in files:
            shutil.copyfile(EXE.with_name(name), folder / name)
        if basic:
            answers = "BASIC\n" + answers
            if events == "open dhu close":
                events = "open basic close"
            if not detached:
                # A valid BASIC run must never need a writable profile directory.
                env["TMP"] = env["TEMP"] = str(folder / "absent")
        if invalid:
            (folder / "fake_dhu.exe").write_bytes(b"invalid test executable")
        p = subprocess.run(
            [str(folder / EXE.name)], cwd=folder, input=answers, text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=14,
            creationflags=(subprocess.DETACHED_PROCESS if detached else
                           subprocess.CREATE_NEW_CONSOLE if basic else 0),
            env={**CLEAN, "TEMP": work, "TMP": work, **env})
        out = p.stdout
        assert "FAKE_ADB" not in out and "TEST_SECRET" not in out, out
        assert "PRIVATE_FAKE_DHU" not in out, out
        if run is None:
            assert p.returncode == 0 and "Cancelled" in out and "EV2 " not in out and "EV3 " not in out, out
        elif basic:
            elapsed = r"(UNDER5S|5TO29S|30SPLUS)" if "basic" in events else "NA"
            pattern = (rf"^EV3 MODE=BASIC RUN={run} TIME={elapsed} "
                       rf"VIEW={view} END={end} HINT={clue} CLEANUP={cleanup}$")
            assert re.search(pattern, out, re.MULTILINE) and out.count("EV3 MODE=") == 1, out
            assert "EV2 " not in out and "1 and 2 move" not in out, out
            assert p.returncode == status, (p.returncode, out)
        else:
            line = f"EV2 RUN={run} VIEW={view} ROTARY={rotary} CLEANUP={cleanup}"
            assert line in out and out.count("EV2 RUN=") == 1, (line, out)
            assert p.returncode == int(run != "OK" or cleanup != "OK"), (p.returncode, out)
        if events:
            files.add("bridge-events.txt")
            actual = (folder / "bridge-events.txt").read_text().splitlines()
            assert actual == events.split(), (actual, events, out)
        # All paths, including failure and timeout, must remove the profile.
        assert set(os.listdir(folder)) == files, (os.listdir(folder), out)


for line in ("", "Y", "CHECK", "LIVE extra", "LIVE" * 40):
    check(None, answers=line + "\n\n", events="")
for key in OVERRIDES:
    check("FORWARD", events="", cleanup="NA", **{key: "TEST_SECRET"})
for program in ("fake_adb.exe", "fake_dhu.exe"):
    check("MISSING", events="", cleanup="NA", missing=program)
check("FORWARD", events="open", cleanup="NA", EV_FAKE_ADB="refuse")
check("START", events="open close", invalid=True)
check("FAILED", EV_FAKE_DHU="fail")
check("TIMEOUT", EV_FAKE_DHU="hang")
check("OK", view="YES", rotary="YES")
check("OK", answers="LIVE\nY\nn\n\n", view="YES", rotary="NO")
check("OK", answers="LIVE\ny\n\n\n", view="YES")
check("OK", answers="LIVE\nN\ny\n\n", view="NO")
check("OK", answers="LIVE\n\ny\n\n")
check("OK", answers="LIVE\n")
check("OK", view="YES", rotary="YES", cleanup="CHECK", EV_FAKE_ADB="close-failure")

# Self-close can return zero. Preserve the owner's observation regardless of
# exit code while disclosing neither the SDK diagnostics nor arbitrary input.
for key, clue in enumerate(("NONE", "PHONE", "LINK", "TLS", "OPTIONS", "DISPLAY", "AUDIO", "OTHER")):
    check("ZERO", basic=True, answers=f"n\nn\n{key}\n\n", view="NO",
          end="AUTO", clue=clue, status=2)
check("ZERO", basic=True, answers="y\ny\n\n", view="YES", end="USER", status=0)
check("ZERO", basic=True, answers="y\nn\n2\n\n", view="YES", end="AUTO",
      clue="LINK", status=2)
check("ZERO", basic=True, answers="n\ny\n\n\n", view="NO", end="USER",
      clue="UNKNOWN", status=2)
check("ZERO", basic=True, answers="TEST_SECRET\n\nTEST_SECRET\n\n", end="UNKNOWN",
      clue="UNKNOWN", status=2)
check("ZERO", basic=True, answers="", end="UNKNOWN", clue="UNKNOWN", status=2)
check("NONZERO", basic=True, answers="n\nn\n3\n\n", view="NO", end="AUTO",
      clue="TLS", EV_FAKE_DHU="fail")
check("TIMEOUT", basic=True, answers="n\n5\n\n", view="NO", end="STOPPED",
      clue="DISPLAY", EV_FAKE_DHU="hang")
check("ZERO", basic=True, answers="y\ny\n\n", view="YES", end="USER",
      cleanup="CHECK", EV_FAKE_ADB="close-failure")
check("CONSOLE", basic=True, detached=True, answers="", events="", cleanup="NA")
check("FORWARD", basic=True, answers="", events="open", cleanup="NA", EV_FAKE_ADB="refuse")
check("START", basic=True, answers="", events="open close", invalid=True)
check("MISSING", basic=True, answers="", events="", cleanup="NA", missing="fake_adb.exe")
check("MISSING", basic=True, answers="", events="", cleanup="NA", missing="fake_dhu.exe")
for line in ("basic", "BASIC extra", "BASIC" * 20):
    check(None, answers=line + "\n", events="")
print("EvoLive passed wide and default launches, self-close, privacy and cleanup tests.")
