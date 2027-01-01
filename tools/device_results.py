"""Check the complete raw AndroidJUnitRunner output, including per-test outcomes."""
from pathlib import Path
import re
import sys


def read_results(path):
    raw = Path(path).read_text()
    if not raw.rstrip().endswith("INSTRUMENTATION_CODE: -1"):
        raise ValueError(f"{path}: instrumentation did not finish normally")
    names = set()
    fields = {}
    running = None
    for line in raw.splitlines():
        if line.startswith("INSTRUMENTATION_STATUS: "):
            key, _, value = line.split(": ", 1)[1].partition("=")
            fields[key] = value
        elif line.startswith("INSTRUMENTATION_STATUS_CODE: "):
            name = fields.get("class", "") + "." + fields.get("test", "")
            status = line.split(": ", 1)[1]
            if not fields.get("class") or not fields.get("test"):
                raise ValueError(f"{path}: missing test identity")
            if status == "1" and running is None and name not in names:
                running = name
            elif status == "0" and running == name:
                running = None
                names.add(name)
            else:
                raise ValueError(f"{path}: failed, skipped or unexpected event {name} ({status})")
            fields.clear()
    totals = re.findall(r"^OK \((\d+) tests?\)$", raw, re.MULTILINE)
    if not names or running or totals != [str(len(names))]:
        raise ValueError(f"{path}: incomplete test results")
    return names


def verify(paths):
    # Tests here use one Kotlin class per file with plain @Test functions.
    expected = set()
    for source in Path("app/src/androidTest/java").rglob("*.kt"):
        text = source.read_text()
        package = re.search(r"^package (\S+)", text, re.MULTILINE)
        for method in re.findall(r"^\s*@Test\s+fun\s+(\w+)\(", text, re.MULTILINE):
            expected.add(f"{package[1]}.{source.stem}.{method}")
    if not expected or not paths:
        raise ValueError("Expected test sources and one or more result logs")
    for path in paths:
        observed = read_results(path)
        if observed != expected:
            raise ValueError(f"{path}: missing {sorted(expected-observed)}, extra {sorted(observed-expected)}")
        print(f"{path}: all {len(expected)} named tests passed")


if __name__ == "__main__":
    verify(sys.argv[1:])
