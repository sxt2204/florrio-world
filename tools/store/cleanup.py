"""Preview or archive expired World host records with the server stopped."""

import argparse
from collections import Counter
from contextlib import closing
from datetime import datetime, timezone
from pathlib import Path
import re
import sqlite3
import sys
import tempfile


DEFAULT_DB = Path(__file__).resolve().parents[2] / "data/local/guests.sqlite"

# Host::configure_instance generates a new epoch for every world. Connection
# tokens live only in Sessions. Keep arbitrary application/replay keys intact.
EPOCH = r"[0-9a-f]{32}"
DROP = re.compile(rf"{EPOCH}:[0-9]+:drop:[0-9]+")
DEFEAT = re.compile(rf"{EPOCH}:[0-9]+:defeat:[0-9]+:[0-9]+(:account:[0-9]+)?")
OPERATION = re.compile(rf"([0-9a-f]{{64}}:[0-9]+|{EPOCH}:sacrifice:[0-9]+)")


def candidates(db):
    version = db.execute("PRAGMA user_version").fetchone()[0]
    if not 6 <= version <= 32:
        raise ValueError(f"unsupported World schema {version}")
    rules = {"inventory": "count=0"}
    if version >= 12:
        rules["guild_invites"] = "expires_at<=CAST(strftime('%s','now') AS INTEGER)"
    if version >= 31:
        return rules

    # Older hosts still consume pending pickup notifications.
    for name, pattern in (("host_drop", DROP), ("host_defeat", DEFEAT),
                          ("host_operation", OPERATION)):
        db.create_function(
            name, 1, lambda key, p=pattern: isinstance(key, str) and p.fullmatch(key) is not None
        )

    rules.update({
        "pickup_outbox": "delivered=1",
        "pickup_operations": (
            "host_drop(drop_key) AND NOT EXISTS (SELECT 1 FROM pickup_outbox "
            "WHERE operation_id=pickup_operations.id AND delivered=0)"
        ),
        "mob_defeat_events": "host_defeat(key)",
        "economy_operations": "host_operation(operation_key)",
    })
    if version >= 27:
        rules["npc_operation_results"] = "host_operation(operation_key)"
    return rules


def backup(db, path):
    directory = path.parent / "backups"
    directory.mkdir(exist_ok=True)
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    with tempfile.NamedTemporaryFile(dir=directory, prefix=f"{path.stem}-{stamp}-",
                                     suffix=".sqlite", delete=False) as file:
        destination = Path(file.name)
    try:
        with closing(sqlite3.connect(destination)) as copy:
            db.backup(copy)
    except BaseException:
        destination.unlink()
        raise
    print(f"Backup  {destination}")


def foreign_key_violations(db):
    # Compare (child, rowid, parent, constraint), including multiplicity:
    # SQLite reports a null rowid for every violation in a WITHOUT ROWID table.
    return Counter(db.execute("PRAGMA foreign_key_check"))


def describe_violations(violations):
    counts = Counter()
    for (child, _, parent, constraint), count in violations.items():
        counts[child, parent, constraint] += count
    return ", ".join(f"{child} -> {parent} (fk {constraint}): {count}"
                     for (child, parent, constraint), count in sorted(counts.items()))


def clean(db, path, apply):
    db.execute("PRAGMA foreign_keys=ON")
    if apply:
        # Set this before the first database access. In WAL mode an ordinary
        # BEGIN EXCLUSIVE alone would allow a live host to retain its sessions.
        db.execute("PRAGMA locking_mode=EXCLUSIVE")
        db.execute("BEGIN EXCLUSIVE")
        db.commit()  # Keep the file lock across backup, deletion and VACUUM.
    else:
        db.execute("BEGIN")

    rules = candidates(db)
    print(f"{'Apply' if apply else 'Preview'}  {path}")
    before = foreign_key_violations(db)
    if before:
        print(f"Existing foreign key violations: {describe_violations(before)}", file=sys.stderr)
    total = 0
    for table, where in rules.items():
        count = db.execute(f"SELECT count(*) FROM {table} WHERE {where}").fetchone()[0]
        print(f"{table:24} {count:9d}")
        total += count
    free_pages = db.execute("PRAGMA freelist_count").fetchone()[0]
    page_size = db.execute("PRAGMA page_size").fetchone()[0]
    print(f"Free pages: {free_pages} ({free_pages * page_size:,} bytes)")
    if not apply or not (total or free_pages):
        return

    backup(db, path)
    with db:
        db.execute("BEGIN EXCLUSIVE")
        # Only offline archival may retire host-scoped claims. Restore the
        # exact schema guard in the same transaction, including on rollback.
        guard = None
        if "pickup_operations" in rules:
            guard = db.execute(
                "SELECT sql FROM sqlite_master WHERE type='trigger' AND tbl_name='pickup_operations' "
                "AND name='pickup_operations_immutable_delete'"
            ).fetchone()
            if not guard:
                raise ValueError("missing pickup ledger protection")
            db.execute("DROP TRIGGER pickup_operations_immutable_delete")
        for table, where in rules.items():
            db.execute(f"DELETE FROM {table} WHERE {where}")
        if guard:
            db.execute(guard[0])
        after = foreign_key_violations(db)
        added = after - before
        if added:
            raise ValueError(f"new foreign key violations: {describe_violations(added)}")
    print("Cleanup committed")
    if after:
        print(f"Remaining foreign key violations: {describe_violations(after)}", file=sys.stderr)
    db.execute("VACUUM")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--db", type=Path, default=DEFAULT_DB)
    parser.add_argument("--apply", action="store_true",
                        help="take an exclusive lock, back up, delete and compact the database")
    args = parser.parse_args()
    try:
        path = args.db.resolve(strict=True)
        mode = "rw" if args.apply else "ro"
        with closing(sqlite3.connect(f"{path.as_uri()}?mode={mode}", uri=True, timeout=0)) as db:
            clean(db, path, args.apply)
    except (OSError, ValueError, sqlite3.Error) as error:
        print(f"cleanup: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
