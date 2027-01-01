import tempfile
import unittest
from pathlib import Path

from device_results import read_results, verify


def event(name, status):
    return (f"INSTRUMENTATION_STATUS: class=com.example.Test\n"
            f"INSTRUMENTATION_STATUS: test={name}\n"
            f"INSTRUMENTATION_STATUS_CODE: {status}\n")


PASS = event("one", 1) + event("one", 0)
END = "OK (1 test)\nINSTRUMENTATION_CODE: -1\n"


class RunnerTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.log = Path(directory.name) / "tests.txt"

    def test_passed(self):
        self.log.write_text(PASS + END)
        self.assertEqual({"com.example.Test.one"}, read_results(self.log))

    def test_incomplete_suite(self):
        self.log.write_text(PASS + END)
        with self.assertRaisesRegex(ValueError, "missing"):
            verify([self.log])

    def test_bad_output(self):
        cases = {
            "skip": event("one", 1) + event("one", -3) + END,
            "failure": event("one", 1) + event("one", -2) + END,
            "renamed": event("one", 1) + event("other", 0) + END,
            "repeated": PASS * 2 + END,
            "truncated": PASS + "OK (1 test)\n",
            "pending": PASS + event("two", 1) + END,
            "incorrect count": PASS + END.replace("1 test", "2 tests"),
            "no tests": END.replace("1 test", "0 tests"),
        }
        for name, data in cases.items():
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.log.write_text(data)
                read_results(self.log)


if __name__ == "__main__":
    unittest.main()
