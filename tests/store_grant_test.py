import json
import re
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "store" / "grant.py"
CATALOG = ROOT / "data" / "catalog" / "catalog.json"
LEVEL_STATS = ROOT / "server" / "core" / "level_stats.hpp"
ACCOUNT = "a" * 64
OTHER = "b" * 64
SCHEMA = [
    "CREATE TABLE guests(token TEXT PRIMARY KEY, created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)",
    "CREATE TABLE profiles(account TEXT PRIMARY KEY REFERENCES guests(token),"
    "version INTEGER NOT NULL DEFAULT 0 CHECK(typeof(version)='integer' AND version>=0),"
    " starter_granted INTEGER NOT NULL DEFAULT 0 CHECK(starter_granted IN(0,1)),"
    " experience INTEGER NOT NULL DEFAULT 0 CHECK(experience>=0), name TEXT)",
    "CREATE UNIQUE INDEX profiles_name_unique ON profiles(name COLLATE NOCASE) WHERE name IS NOT NULL",
    "CREATE TABLE inventory(account TEXT NOT NULL REFERENCES guests(token),"
    "type INTEGER NOT NULL CHECK(type BETWEEN 1 AND 65535),"
    "rarity INTEGER NOT NULL CHECK(rarity BETWEEN 0 AND 9),"
    "count INTEGER NOT NULL CHECK(typeof(count)='integer' AND count>=0),"
    "PRIMARY KEY(account,type,rarity))",
]


def level_thresholds():
    text = LEVEL_STATS.read_text()
    body = re.search(r"level_experience_thresholds\{\{(.*?)\}\};", text, re.S)
    return [int(value) for value in re.findall(r"(\d+)\s*LL", body.group(1))]


class StoreGrantTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.db = self.root / "guests.sqlite"
        conn = sqlite3.connect(self.db)
        for statement in SCHEMA:
            conn.execute(statement)
        conn.executemany("INSERT INTO guests(token) VALUES(?)", [(ACCOUNT,), (OTHER,)])
        conn.executemany(
            "INSERT INTO profiles(account,version,starter_granted,experience) VALUES(?,?,?,?)",
            [(ACCOUNT, 10, 1, 5), (OTHER, 10, 1, 5)],
        )
        conn.executemany(
            "INSERT INTO inventory(account,type,rarity,count) VALUES(?,?,?,?)",
            [(ACCOUNT, 1, 0, 5), (ACCOUNT, 5, 0, 1), (ACCOUNT, 12, 0, 3), (OTHER, 1, 0, 2)],
        )
        conn.commit()
        conn.close()
        self.types = sorted({int(petal["id"]) for petal in json.loads(CATALOG.read_text())["petals"]})
        self.thresholds = level_thresholds()

    def run_grant(self, *arguments, account=ACCOUNT):
        return subprocess.run(
            [sys.executable, str(SCRIPT), account, "--db", str(self.db), *arguments],
            cwd=ROOT, capture_output=True, text=True,
        )

    def query(self, sql, parameters=()):
        conn = sqlite3.connect(self.db)
        try:
            return conn.execute(sql, parameters).fetchall()
        finally:
            conn.close()

    def test_grants_every_petal_and_level_200(self):
        result = self.run_grant("--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertTrue(report["committed"])
        rows = len(self.types) * 8
        self.assertEqual(report["petals"]["rows"], rows)
        self.assertEqual(report["petals"]["written"], rows)
        self.assertEqual(report["level"]["targetExperience"], self.thresholds[199])
        self.assertEqual(report["profileVersion"], {"before": 10, "after": 11})
        self.assertEqual(
            self.query("SELECT count(*),min(count),max(count) FROM inventory "
                       "WHERE account=? AND rarity BETWEEN 1 AND 8", (ACCOUNT,)),
            [(rows, 999, 999)],
        )
        # Starter commons and the other account's store stay untouched.
        self.assertEqual(
            self.query("SELECT type,rarity,count FROM inventory WHERE account=? AND rarity=0 "
                       "ORDER BY type", (ACCOUNT,)),
            [(1, 0, 5), (5, 0, 1), (12, 0, 3)],
        )
        self.assertEqual(
            self.query("SELECT version,experience FROM profiles WHERE account=?", (OTHER,)),
            [(10, 5)],
        )
        self.assertEqual(
            self.query("SELECT type,rarity,count FROM inventory WHERE account=?", (OTHER,)),
            [(1, 0, 2)],
        )
        self.assertEqual(report["level"]["level"], 200)
        self.assertTrue(report["level"]["written"])
        self.assertEqual(report["level"]["levelBefore"], 1)
        self.assertEqual(
            self.query("SELECT experience FROM profiles WHERE account=?", (ACCOUNT,)),
            [(self.thresholds[199],)],
        )

    def test_dry_run_rolls_back(self):
        result = self.run_grant("--dry-run", "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertTrue(report["dryRun"])
        self.assertFalse(report["committed"])
        self.assertEqual(
            self.query("SELECT version,experience FROM profiles WHERE account=?", (ACCOUNT,)),
            [(10, 5)],
        )
        self.assertEqual(
            self.query("SELECT count(*) FROM inventory WHERE account=?", (ACCOUNT,)), [(3,)]
        )

    def test_second_run_is_idempotent(self):
        self.assertEqual(self.run_grant().returncode, 0)
        result = self.run_grant("--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertFalse(report["changed"])
        self.assertEqual(report["petals"]["written"], 0)
        self.assertEqual(report["profileVersion"], {"before": 11, "after": 11})
        self.assertEqual(
            self.query("SELECT version FROM profiles WHERE account=?", (ACCOUNT,)), [(11,)]
        )

    def test_restricted_selection_and_level(self):
        result = self.run_grant("--types", "1-2", "--rarity-min", "2", "--rarity-max", "3",
                                "--count", "10", "--level", "50", "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["petals"]["rows"], 4)
        self.assertEqual(report["level"]["targetExperience"], self.thresholds[49])
        self.assertEqual(
            self.query("SELECT type,rarity,count FROM inventory WHERE account=? AND rarity>0 "
                       "ORDER BY type,rarity", (ACCOUNT,)),
            [(1, 2, 10), (1, 3, 10), (2, 2, 10), (2, 3, 10)],
        )

    def test_skip_level_only_fills_inventory(self):
        result = self.run_grant("--skip-level", "--types", "1", "--rarity-min", "1",
                                "--rarity-max", "1", "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIsNone(json.loads(result.stdout)["level"])
        self.assertEqual(
            self.query("SELECT version,experience FROM profiles WHERE account=?", (ACCOUNT,)),
            [(11, 5)],
        )

    def test_never_lowers_an_experience_above_the_target(self):
        upper = self.thresholds[199] + 12_345
        conn = sqlite3.connect(self.db)
        conn.execute("UPDATE profiles SET experience=? WHERE account=?", (upper, ACCOUNT))
        conn.commit()
        conn.close()
        result = self.run_grant("--skip-petals", "--level", "200", "--json")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["level"]["levelBefore"], 200)
        self.assertFalse(report["level"]["written"])
        self.assertFalse(report["changed"])
        self.assertEqual(
            self.query("SELECT version,experience FROM profiles WHERE account=?", (ACCOUNT,)),
            [(10, upper)],
        )

    def test_missing_account_is_refused(self):
        result = self.run_grant(account="c" * 64)
        self.assertEqual(result.returncode, 2)
        self.assertIn("unknown account", result.stderr)

    def test_out_of_range_level_is_refused(self):
        result = self.run_grant("--level", str(len(self.thresholds) + 1))
        self.assertEqual(result.returncode, 2)
        self.assertIn("--level must be", result.stderr)

    def test_unknown_type_is_refused(self):
        result = self.run_grant("--types", "9999")
        self.assertEqual(result.returncode, 2)
        self.assertIn("outside the catalog", result.stderr)


if __name__ == "__main__":
    unittest.main()
