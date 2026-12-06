"""Unit tests for the Python Serial-Server (no board, no serial port).

The real csv_util / attendance_lists_util code runs against a temporary
Database folder; a fake serial port records the replies sent to the STM32.

Usage, from the project root:
    Serial-Server/.venv/Scripts/python.exe -m unittest discover -s tests/server -v
"""

import ast
import contextlib
import importlib
import io
import os
import sys
import tempfile
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

import pandas as pd

ROOT = Path(__file__).resolve().parents[2]
SERVER = ROOT / "Serial-Server"
sys.path.insert(0, str(SERVER))

from utils import attendance_lists_util as AL  # noqa: E402
from utils import csv_util as CSV  # noqa: E402

REAL_LOCALTIME = time.localtime
REAL_GMTIME = time.gmtime


def local_epoch(y, mo, d, h, mi):
    return time.mktime((y, mo, d, h, mi, 0, 0, 0, -1))


class FakeSerial:
    def __init__(self):
        self.out = b""

    def write(self, data):
        self.out += data

    def replies(self):
        return self.out.decode().splitlines()


def load_handle_line(csv_util):
    """Take handle_line() from main.py without running the server loop."""
    tree = ast.parse((SERVER / "main.py").read_text(encoding="utf-8"))
    func = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == "handle_line")
    ns = {"CSV_UTIL": csv_util, "serial": mock.MagicMock(), "serial_lock": None}
    exec(compile(ast.Module(body=[func], type_ignores=[]), "main.py", "exec"), ns)
    return ns["handle_line"]


class ServerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        (base / "Serial-Server").mkdir()
        (base / "Database").mkdir()
        self.db = base / "Database"
        self.old_cwd = os.getcwd()
        os.chdir(base / "Serial-Server")  # server paths are "../Database/..."
        self.addCleanup(self._restore)
        self.set_now(local_epoch(2026, 12, 6, 10, 21))
        self.write_uid([
            ("13 CE 84 31", "Nguyen Duy Nhat", "2312462"),
            ("E3 3A 19 31", "Vu Quoc Tuan", "2313772"),
        ])

    def _restore(self):
        os.chdir(self.old_cwd)
        self.tmp.cleanup()

    # ---- helpers -----------------------------------------------------------
    def set_now(self, epoch, reload=True):
        """Freeze the clock at epoch; reload=True means the server starts now."""
        self.now = epoch
        for name, fn in (("time", lambda: self.now),
                         ("localtime", lambda t=None: REAL_LOCALTIME(self.now if t is None else t)),
                         ("gmtime", lambda t=None: REAL_GMTIME(self.now if t is None else t))):
            patcher = mock.patch.object(time, name, fn)
            patcher.start()
            self.addCleanup(patcher.stop)
        if reload:
            with contextlib.redirect_stdout(io.StringIO()):
                importlib.reload(AL)

    def write_uid(self, rows):
        pd.DataFrame(rows, columns=["card_uid", "user_name", "user_id"]).to_csv(
            self.db / "uid.csv", index=False)

    def read_uid(self):
        return pd.read_csv(self.db / "uid.csv", dtype=str, keep_default_na=False)

    def attendance(self, date):
        path = self.db / "attendance_lists" / f"{date}.csv"
        return pd.read_csv(path, dtype=str) if path.exists() else None

    def call(self, fn, uid):
        ser = FakeSerial()
        with contextlib.redirect_stdout(io.StringIO()):
            fn(ser, uid, lock=threading.Lock())  # main.py always passes its lock
        return ser.replies()

    # ---- READ ("0 UID") ----------------------------------------------------
    def test_read_registered_card_replies_name_and_logs(self):
        self.assertEqual(self.call(CSV.read_db, "13 CE 84 31"), ["R|Nguyen Duy Nhat-2312462"])
        log = self.attendance("06-12-2026")
        self.assertEqual(log["card_uid"].tolist(), ["13 CE 84 31"])
        self.assertEqual(log["total_reads"].tolist(), ["1"])
        self.assertEqual(log["last_log_date"].tolist(), ["06.12.2026 10:21"])

    def test_second_read_increments_total_reads(self):
        self.call(CSV.read_db, "13 CE 84 31")
        self.set_now(local_epoch(2026, 12, 6, 10, 40), reload=False)
        self.call(CSV.read_db, "13 CE 84 31")
        log = self.attendance("06-12-2026")
        self.assertEqual(len(log), 1)
        self.assertEqual(log["total_reads"].tolist(), ["2"])
        self.assertEqual(log["last_log_date"].tolist(), ["06.12.2026 10:40"])

    def test_read_unknown_card_replies_err_and_logs_nothing(self):
        self.assertEqual(self.call(CSV.read_db, "87 F3 31 25"), ["R|ERR"])
        self.assertEqual(len(self.attendance("06-12-2026")), 0)

    def test_read_card_without_name_replies_err(self):
        self.write_uid([("87 F3 31 25", "", "")])
        self.assertEqual(self.call(CSV.read_db, "87 F3 31 25"), ["R|ERR"])

    # ---- SAVE ("1 UID") ----------------------------------------------------
    def test_save_new_card_replies_ok_and_appends_row(self):
        self.assertEqual(self.call(CSV.save_db, "87 F3 31 25"), ["S|OK"])
        uid = self.read_uid()
        self.assertEqual(uid["card_uid"].tolist(), ["13 CE 84 31", "E3 3A 19 31", "87 F3 31 25"])
        self.assertEqual(uid.iloc[-1]["user_name"], "")

    def test_save_existing_card_replies_dup_without_new_row(self):
        self.assertEqual(self.call(CSV.save_db, "13 CE 84 31"), ["S|DUP"])
        self.assertEqual(len(self.read_uid()), 2)

    def test_name_filled_after_save_is_used_without_restart(self):
        self.call(CSV.save_db, "87 F3 31 25")
        uid = self.read_uid()
        uid.loc[uid["card_uid"] == "87 F3 31 25", ["user_name", "user_id"]] = ["Ngo Ho Quan", "2312832"]
        uid.to_csv(self.db / "uid.csv", index=False)
        self.assertEqual(self.call(CSV.read_db, "87 F3 31 25"), ["R|Ngo Ho Quan-2312832"])

    # ---- damaged database --------------------------------------------------
    def test_missing_uid_csv_is_recreated(self):
        (self.db / "uid.csv").unlink()
        self.assertEqual(self.call(CSV.save_db, "87 F3 31 25"), ["S|OK"])
        self.assertEqual(self.read_uid()["card_uid"].tolist(), ["87 F3 31 25"])

    def test_broken_header_is_repaired(self):
        (self.db / "uid.csv").write_text("uid,name,id\n13 CE 84 31,Nguyen Duy Nhat,2312462\n")
        self.assertEqual(self.call(CSV.read_db, "13 CE 84 31"), ["R|Nguyen Duy Nhat-2312462"])
        self.assertEqual(list(self.read_uid().columns), ["card_uid", "user_name", "user_id"])

    # ---- line parsing (main.handle_line) ----------------------------------
    def test_noise_lines_are_ignored(self):
        fake = mock.MagicMock()
        handle_line = load_handle_line(fake)
        with contextlib.redirect_stdout(io.StringIO()):
            for line in ["HB", "garbage", "0", "0 ", "��"]:
                handle_line(None, line)
            self.assertEqual(fake.read_db.call_count + fake.save_db.call_count, 0)
            handle_line(None, "0 13 CE 84 31")
            handle_line(None, "1 87 F3 31 25")
        fake.read_db.assert_called_once_with(None, "13 CE 84 31", lock=None)
        fake.save_db.assert_called_once_with(None, "87 F3 31 25", lock=None)

    # ---- date and time of the attendance log ------------------------------
    def test_log_time_uses_24_hour_clock(self):
        self.set_now(local_epoch(2026, 12, 6, 14, 5))
        self.call(CSV.read_db, "13 CE 84 31")
        self.assertEqual(self.attendance("06-12-2026")["last_log_date"].tolist(), ["06.12.2026 14:05"])

    def test_attendance_file_uses_local_date(self):
        # 06:30 on 07-12 in Vietnam (UTC+7) is still 06-12 in UTC.
        self.set_now(local_epoch(2026, 12, 7, 6, 30))
        self.call(CSV.read_db, "13 CE 84 31")
        self.assertIsNotNone(self.attendance("07-12-2026"), "no 07-12-2026.csv")
        self.assertIsNone(self.attendance("06-12-2026"), "swipe written to 06-12-2026.csv")

    def test_new_file_after_midnight(self):
        self.set_now(local_epoch(2026, 12, 6, 23, 59))  # server started before midnight
        self.call(CSV.read_db, "13 CE 84 31")
        self.set_now(local_epoch(2026, 12, 7, 0, 1), reload=False)  # still running
        self.call(CSV.read_db, "E3 3A 19 31")
        self.assertEqual(self.attendance("06-12-2026")["card_uid"].tolist(), ["13 CE 84 31"])
        after = self.attendance("07-12-2026")
        self.assertIsNotNone(after, "no 07-12-2026.csv after midnight")
        self.assertEqual(after["card_uid"].tolist(), ["E3 3A 19 31"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
