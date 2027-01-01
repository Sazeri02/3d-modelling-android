import unittest
from xml.etree import ElementTree

from device_health import PACKAGE, check_exits, editor_visible


HEADER = "ACTIVITY MANAGER PROCESS EXIT INFO (dumpsys activity exit-info)\n"


def record(number, reason, process=PACKAGE):
    return (f"        ApplicationExitInfo #{number}:\n"
            "          timestamp=2027-01-01 19:22:16.765 pid=3477 realUid=10207\n"
            f"          process={process} reason={reason} subreason=0 (UNKNOWN) status=11\n"
            "          importance=100 pss=0.00 rss=0.00 description=crash state=empty trace=null\n")


class DeviceHealthTests(unittest.TestCase):
    def test_successful_start_and_expected_stops(self):
        self.assertEqual(check_exits(HEADER), 0)
        data = HEADER + record(0, "10 (USER REQUESTED)") + record(1, "16 (PACKAGE UPDATED)")
        self.assertEqual(check_exits(data.replace("\n", "\r\n")), 2)

    def test_crash_preceding_normal_exit(self):
        for reason, expected in [("4 (APP CRASH)", "Java crash"), ("5 (APP CRASH(NATIVE))", "native crash"),
                                 ("6 (ANR)", "ANR"), ("7 (INITIALIZATION FAILURE)", "initialization")]:
            with self.subTest(reason=reason), self.assertRaisesRegex(ValueError, expected):
                check_exits(HEADER + record(0, 10) + record(1, reason))

    def test_only_own_processes(self):
        data = HEADER + record(0, 5, "com.android.systemui") + record(1, 6, PACKAGE + "other")
        self.assertEqual(check_exits(data), 0)
        with self.assertRaisesRegex(ValueError, "ANR"):
            check_exits(data + record(2, 6, PACKAGE + ":worker"))

    def test_missing_or_corrupt_history(self):
        for log in ["", "Permission Denial", HEADER + " ApplicationExitInfo #1:",
                    HEADER + record(0, "unknown"), HEADER + "process=example reason=4",
                    HEADER + record(0, 5).replace("#0:", "changed:")]:
            with self.subTest(log=log), self.assertRaises(ValueError):
                check_exits(log)

    def test_editor_belongs_to_app(self):
        own = f'<node package="{PACKAGE}" text="Select"/>'
        other = own.replace(PACKAGE, "com.example")
        self.assertTrue(editor_visible("<hierarchy>" + own + "</hierarchy>"))
        self.assertFalse(editor_visible("<hierarchy>" + own.replace("Select", "") + other + "</hierarchy>"))
        with self.assertRaises(ElementTree.ParseError):
            editor_visible("<hierarchy>" + own)


if __name__ == "__main__":
    unittest.main()
