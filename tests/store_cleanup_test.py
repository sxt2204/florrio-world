from contextlib import closing
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "tools/store/cleanup.py"


class CleanupTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.path = Path(temporary.name) / "guests.sqlite"
        epoch = "a" * 32
        token = "b" * 64
        with closing(sqlite3.connect(self.path)) as db:
            db.executescript(f"""
                PRAGMA journal_mode=WAL;
                PRAGMA user_version=27;
                CREATE TABLE pickup_operations(id INTEGER PRIMARY KEY, drop_key TEXT);
                CREATE TRIGGER pickup_operations_immutable_delete BEFORE DELETE ON pickup_operations
                    BEGIN SELECT RAISE(ABORT,'immutable'); END;
                CREATE TABLE pickup_outbox(operation_id INTEGER PRIMARY KEY
                    REFERENCES pickup_operations(id) DEFERRABLE INITIALLY DEFERRED, delivered INTEGER);
                INSERT INTO pickup_operations VALUES
                    (1,'{epoch}:1:drop:1'), (2,'{epoch}:1:drop:2'), (3,'manual');
                INSERT INTO pickup_outbox VALUES(1,1),(2,0),(3,1);
                CREATE TABLE mob_defeat_events(key TEXT);
                INSERT INTO mob_defeat_events VALUES
                    ('{epoch}:2:defeat:1:4'), ('{epoch}:2:defeat:1:5:account:7'), ('custom');
                CREATE TABLE economy_operations(operation_key TEXT);
                INSERT INTO economy_operations VALUES
                    ('{token}:42'), ('{epoch}:sacrifice:3'), ('custom');
                CREATE TABLE npc_operation_results(operation_key TEXT);
                INSERT INTO npc_operation_results VALUES('{token}:42'), ('custom');
                CREATE TABLE guild_invites(expires_at INTEGER);
                INSERT INTO guild_invites VALUES(1),(9999999999);
                CREATE TABLE inventory(count INTEGER);
                INSERT INTO inventory VALUES(0),(1);
                CREATE TABLE profiles(experience INTEGER);
                INSERT INTO profiles VALUES(1234);
            """)

    def cleanup(self, *args, success=True):
        result = subprocess.run([sys.executable, str(SCRIPT), "--db", str(self.path), *args],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0 if success else 1, result.stderr)
        return result

    def check_original(self, path):
        with closing(sqlite3.connect(path)) as db:
            self.assertEqual(db.execute("SELECT count(*) FROM pickup_outbox").fetchone(), (3,))
            with self.assertRaisesRegex(sqlite3.IntegrityError, "immutable"):
                db.execute("DELETE FROM pickup_operations")

    def upgrade_to_v31(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.executescript("""
                DROP TABLE pickup_outbox;
                DROP TABLE pickup_operations;
                DROP TABLE mob_defeat_events;
                DROP TABLE npc_operation_results;
                DROP TABLE economy_operations;
                PRAGMA user_version=31;
            """)

    def test_v31_compacts_dropped_tables_even_without_expired_rows(self):
        self.upgrade_to_v31()
        with closing(sqlite3.connect(self.path)) as db:
            db.executescript("DELETE FROM inventory WHERE count=0; DELETE FROM guild_invites WHERE expires_at=1;")
            free = db.execute("PRAGMA freelist_count").fetchone()[0]
            self.assertGreater(free, 0)
        size = self.path.stat().st_size
        preview = self.cleanup()
        self.assertIn(f"Free pages: {free} ", preview.stdout)
        self.assertFalse((self.path.parent / "backups").exists())
        self.cleanup("--apply")
        self.assertLess(self.path.stat().st_size, size)
        self.cleanup("--apply")
        backup, = (self.path.parent / "backups").glob("*.sqlite")
        with closing(sqlite3.connect(backup)) as db:
            self.assertEqual(db.execute("PRAGMA freelist_count").fetchone(), (free,))
        with closing(sqlite3.connect(self.path)) as db:
            self.assertEqual(db.execute("PRAGMA freelist_count").fetchone(), (0,))
            self.assertEqual(db.execute("SELECT * FROM profiles").fetchall(), [(1234,)])

    def test_v31_cleans_inventory_and_expired_invites(self):
        self.upgrade_to_v31()
        self.cleanup("--apply")
        with closing(sqlite3.connect(self.path)) as db:
            self.assertEqual(db.execute("SELECT * FROM guild_invites").fetchall(), [(9999999999,)])
            self.assertEqual(db.execute("SELECT * FROM inventory").fetchall(), [(1,)])

    def test_retention_backup_and_rerun(self):
        self.cleanup()
        self.check_original(self.path)
        self.cleanup("--apply")
        self.cleanup("--apply")
        backup, = (self.path.parent / "backups").glob("*.sqlite")
        self.check_original(backup)
        with closing(sqlite3.connect(self.path)) as db:
            self.assertEqual(db.execute("SELECT * FROM pickup_outbox").fetchall(), [(2, 0)])
            self.assertEqual(db.execute("SELECT id FROM pickup_operations ORDER BY id").fetchall(),
                             [(2,), (3,)])
            with self.assertRaisesRegex(sqlite3.IntegrityError, "immutable"):
                db.execute("DELETE FROM pickup_operations")
            for table in ("mob_defeat_events", "economy_operations", "npc_operation_results"):
                self.assertEqual(db.execute(f"SELECT * FROM {table}").fetchall(), [("custom",)])
            self.assertEqual(db.execute("SELECT * FROM guild_invites").fetchall(), [(9999999999,)])
            self.assertEqual(db.execute("SELECT * FROM inventory").fetchall(), [(1,)])
            self.assertEqual(db.execute("SELECT * FROM profiles").fetchall(), [(1234,)])

    def test_live_connection_and_rollback(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.execute("SELECT * FROM profiles").fetchall()
            self.assertIn("locked", self.cleanup("--apply", success=False).stderr)
            db.execute("CREATE TRIGGER fail BEFORE DELETE ON inventory "
                       "BEGIN SELECT RAISE(ABORT,'fixture failure'); END")
        self.assertIn("fixture failure", self.cleanup("--apply", success=False).stderr)
        self.check_original(self.path)

    def test_existing_orphans_do_not_block_cleanup(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.executescript("""
                PRAGMA foreign_keys=OFF;
                ALTER TABLE profiles ADD COLUMN account TEXT;
                CREATE UNIQUE INDEX profile_accounts ON profiles(account);
                CREATE TABLE bug_rewards(bug_id INTEGER PRIMARY KEY,
                    administrator TEXT REFERENCES profiles(account));
                INSERT INTO bug_rewards VALUES(179,'missing'),(207,'missing');
                INSERT INTO pickup_outbox VALUES(99,1);
            """)
        preview = self.cleanup()
        self.assertIn("pickup_outbox -> pickup_operations (fk 0): 1", preview.stderr)
        result = self.cleanup("--apply")
        self.assertIn("Remaining foreign key violations: bug_rewards -> profiles (fk 0): 2",
                      result.stderr)
        with closing(sqlite3.connect(self.path)) as db:
            self.assertEqual(db.execute("SELECT * FROM pickup_outbox").fetchall(), [(2, 0)])
            self.assertEqual(db.execute("SELECT * FROM bug_rewards ORDER BY bug_id").fetchall(),
                             [(179, "missing"), (207, "missing")])
            self.assertEqual(db.execute("SELECT experience FROM profiles").fetchone(), (1234,))

    def test_new_violation_rolls_back_even_when_total_is_unchanged(self):
        with closing(sqlite3.connect(self.path)) as db:
            db.executescript("""
                PRAGMA foreign_keys=OFF;
                INSERT INTO pickup_outbox VALUES(98,1);
                CREATE TRIGGER replace_orphan AFTER DELETE ON inventory BEGIN
                    INSERT INTO pickup_outbox VALUES(99,0);
                END;
            """)
        # The deferred constraint lets the cleanup check see the replacement before commit.
        result = self.cleanup("--apply", success=False)
        self.assertIn("new foreign key violations", result.stderr)
        with closing(sqlite3.connect(self.path)) as db:
            self.assertEqual(db.execute("PRAGMA foreign_key_check").fetchall(),
                             [("pickup_outbox", 98, "pickup_operations", 0)])
            self.assertEqual(db.execute("SELECT count(*) FROM pickup_operations").fetchone(), (3,))


if __name__ == "__main__":
    unittest.main()
