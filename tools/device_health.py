"""Validate UIAutomator captures and Android process exits on the CI emulator."""
from pathlib import Path
import re
import sys
from xml.etree import ElementTree

PACKAGE = "com.sazeri.thumbmesh"
# android.app.ApplicationExitInfo. Normal instrumentation exit, force-stop and
# package replacement also appear in the history on a healthy run.
FAILURES = {4: "Java crash", 5: "native crash", 6: "ANR", 7: "initialization failure"}


def editor_visible(xml):
    root = ElementTree.fromstring(xml)
    return any(node.get("package") == PACKAGE and node.get("text") == "Select"
               for node in root.iter("node"))


def check_exits(log):
    if not log.startswith("ACTIVITY MANAGER PROCESS EXIT INFO"):
        raise ValueError("Android process exit history unavailable")
    parts = re.split(r"(?m)^\s*ApplicationExitInfo #\d+:\s*$", log)
    records = parts[1:]
    if log.count("ApplicationExitInfo") != len(records) or log.count("process=") != len(records):
        raise ValueError("Unrecognized process exit history format")
    failures = []
    checked = 0
    for record in records:
        identity = re.search(r"\bprocess=(\S+)\s+reason=(\d+)\b", record)
        if not identity:
            raise ValueError("Incomplete process exit record")
        process, reason = identity[1], int(identity[2])
        if process != PACKAGE and not process.startswith(PACKAGE + ":"):
            continue
        checked += 1
        if reason in FAILURES:
            failures.append(f"{process} {FAILURES[reason]} (reason {reason})")
    if failures:
        raise ValueError("Android exit history: " + ", ".join(failures))
    return checked


if __name__ == "__main__":
    mode, path = sys.argv[1:]
    data = Path(path).read_text()
    if mode == "editor":
        sys.exit(0 if editor_visible(data) else 1)
    if mode != "exits":
        raise SystemExit("Expected editor or exits")
    print(f"Checked {check_exits(data)} ThumbMesh exit records")
