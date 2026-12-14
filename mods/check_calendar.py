"""Offline regression check. Run with Python 3.9+ and no extra packages."""
from datetime import date, timedelta
from pathlib import Path
import re
import unittest


SOURCE = Path(__file__).with_name("china-holidays-offline.wh.cpp").read_text("utf-8")
NAMES = ("元旦", "春节", "清明节", "劳动节", "端午节", "中秋节", "国庆节")

# The tuples below are (month, first day, number of days) in bulletin order.
# 国办发明电〔2025〕7号、国办发明电〔2026〕10号
BULLETINS = {
    2026: ([(1, 1, 3), (2, 15, 9), (4, 4, 3), (5, 1, 5),
            (6, 19, 3), (9, 25, 3), (10, 1, 7)],
           [(1, 4), (2, 14), (2, 28), (5, 9), (9, 20), (10, 10)]),
    2027: ([(1, 1, 3), (2, 5, 9), (4, 3, 3), (5, 1, 5),
            (6, 9, 1), (9, 15, 1), (10, 1, 7)],
           [(1, 31), (2, 14), (5, 8), (9, 26), (10, 9)]),
}


def expected_days():
    result = {}
    for year, (holidays, workdays) in BULLETINS.items():
        if len(holidays) != len(NAMES):
            raise ValueError(year)
        for name, (month, first, count) in zip(NAMES, holidays):
            for offset in range(count):
                result[date(year, month, first) + timedelta(days=offset)] = name
        for month, day in workdays:
            result[date(year, month, day)] = "补班"
    return result


class CalendarTests(unittest.TestCase):
    def test_bulletins(self):
        rows = SOURCE.split("kSchedule[] = {", 1)[1].split("};", 1)[0]
        actual = {}
        previous = date.min
        for line in rows.splitlines():
            line = line.partition("//")[0].strip()
            if not line:
                continue
            match = re.fullmatch(r'\{(\d{8}),\s*(\d{8}),\s*L"([^"]+)"\},', line)
            self.assertIsNotNone(match, line)
            start, last, name = match.groups()
            self.assertEqual(start[:6], last[:6])
            first, end = (date(int(s[:4]), int(s[4:6]), int(s[6:])) for s in (start, last))
            self.assertGreater(first, previous)
            self.assertGreaterEqual(end, first)
            previous = end
            for offset in range((end - first).days + 1):
                actual[first + timedelta(days=offset)] = name
        expected = expected_days()
        self.assertEqual(actual, expected)
        for year in BULLETINS:
            day = date(year, 1, 1)
            while day.year == year:
                self.assertEqual(actual.get(day), expected.get(day), day)
                day += timedelta(days=1)

    def test_badges_preserve_native_text(self):
        code = re.sub(r'/\*.*?\*/|//[^\n]*', '', SOURCE, flags=re.S)
        self.assertNotRegex(code, r'\.Text\(\s*[^\s)]')
        self.assertIn('Mark::Work : Mark::Rest', code)
        self.assertIn('Mark::None', code)
        self.assertIn('Preview::GetElementChildVisual(day) == overlay', code)
        self.assertIn('Preview::SetElementChildVisual(day, nullptr)', code)
        self.assertIn('cell.Clear()', code)

    def test_offline_contract(self):
        code = re.sub(r'/\*.*?\*/|//[^\n]*', '', SOURCE, flags=re.S)
        self.assertNotRegex(code, r'(?i)Wh_GetUrlContent|WinHttp|WinInet|URLDownload|'
                                  r'WSAStartup|GetAddrInfo|\bsocket\s*\(|\bconnect\s*\(|'
                                  r'CreateProcess|ShellExecute|CreateFile|RegSetValue|'
                                  r'Wh_Get\w+Setting|Wh_Set\w+Value|dataSourceUrl|ParseIcs')
        self.assertNotIn("WindhawkModSettings", SOURCE)
        self.assertEqual(re.findall(r'^// @include\s+(\S+)', SOURCE, re.M),
                         ["ShellExperienceHost.exe", "ShellHost.exe"])
        self.assertIn("HolidayLabel(key)", code)


if __name__ == "__main__":
    unittest.main()
