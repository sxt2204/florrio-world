#!/usr/bin/env python3
"""Grant one local account every petal at a fixed stack and a chosen level.

The script edits the guest store directly, so it also works while the world host
is running: the inventory rows, the experience value and one ``profiles.version``
increment commit inside a single IMMEDIATE transaction. ``Session::
append_profile_update`` compares that version against the one it last sent,
reloads the profile from the store and pushes a fresh profile command, so an
already connected client resyncs petals and level without reconnecting.
Equipment beyond the resulting ordinary and forged ownership is removed in
the same transaction.

Nothing here is guessed from the client build: the petal type list comes from
data/catalog/catalog.json (rarity ids 0 common .. 9 unique) and the level curve
comes from server/core/level_stats.hpp, which tools/client/extract-level-stats.mjs
generates from the frozen client. A level is therefore written as the exact
experience threshold the native Level Bar reads, never as an invented level
column.

Usage:
  python3 tools/store/grant.py ACCOUNT
  python3 tools/store/grant.py ACCOUNT --count 999 --rarity-min 1 --rarity-max 8
  python3 tools/store/grant.py ACCOUNT --level 200 --dry-run
  python3 tools/store/grant.py ACCOUNT --types 1-118 --db data/local/guests.sqlite
  python3 tools/store/grant.py ACCOUNT --json

ACCOUNT is the guest token, the 64-character hex identity the host stores in
guests.token. Exit codes: 0 done (or already at target), 2 refused input.
"""
from __future__ import annotations

import argparse
import bisect
import json
import re
import sqlite3
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_DB = ROOT / "data" / "local" / "guests.sqlite"
CATALOG = ROOT / "data" / "catalog" / "catalog.json"
LEVEL_STATS = ROOT / "server" / "core" / "level_stats.hpp"

# wire::GuestProfile encodes one stack as u32 and stored_profile refuses larger
# counts, so the wire is the real upper bound for a stack the client can render.
MAX_COUNT = 0xFFFF_FFFF
# inventory.rarity is CHECK(rarity BETWEEN 0 AND 9).
MAX_RARITY = 9
BUSY_TIMEOUT_MS = 10_000
BEGIN_ATTEMPTS = 5
VERSION_CEILING = 9_223_372_036_854_775_807


def refuse(message: str) -> "NoReturn":
    print(f"grant: {message}", file=sys.stderr)
    raise SystemExit(2)


def petal_types(path: Path = CATALOG) -> list[int]:
    try:
        catalog = json.loads(path.read_text())
        values = sorted({int(petal["id"]) for petal in catalog["petals"]})
    except (OSError, KeyError, TypeError, ValueError) as error:
        refuse(f"cannot read the petal catalog at {path}: {error}")
    if not values or values[0] < 1 or values[-1] > 65535:
        refuse(f"petal catalog at {path} has no usable type ids")
    return values


def level_thresholds(path: Path = LEVEL_STATS) -> list[int]:
    """Experience thresholds for levels 1..N, straight from the generated header."""
    try:
        text = path.read_text()
    except OSError as error:
        refuse(f"cannot read the level table at {path}: {error}")
    body = re.search(r"level_experience_thresholds\{\{(.*?)\}\};", text, re.S)
    if not body:
        refuse(f"no level_experience_thresholds array in {path}")
    values = [int(value) for value in re.findall(r"(\d+)\s*LL", body.group(1))]
    if not values or values[0] != 0 or any(a >= b for a, b in zip(values, values[1:])):
        refuse(f"level thresholds in {path} are not a usable ascending table")
    return values


def level_from_experience(thresholds: list[int], experience: int) -> int:
    """Same lookup as core::level_from_experience: count thresholds <= experience."""
    return bisect.bisect_right(thresholds, max(0, experience))


def parse_types(spec: str | None, every_type: list[int]) -> list[int]:
    if spec is None:
        return every_type
    selected: set[int] = set()
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            low, _, high = part.partition("-")
            try:
                first, last = int(low), int(high)
            except ValueError:
                refuse(f"--types range {part!r} is not two integers")
            if first > last:
                first, last = last, first
            selected.update(range(first, last + 1))
        else:
            try:
                selected.add(int(part))
            except ValueError:
                refuse(f"--types entry {part!r} is not an integer")
    unknown = sorted(selected - set(every_type))
    if unknown:
        refuse(f"--types names ids outside the catalog: {unknown}")
    if not selected:
        refuse("--types selected no petal types")
    return sorted(selected)


def backup_database(conn: sqlite3.Connection, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    target = sqlite3.connect(destination)
    try:
        conn.backup(target)
    finally:
        target.close()


def begin_immediate(conn: sqlite3.Connection) -> None:
    """BEGIN IMMEDIATE, retrying while the live host holds the write lock."""
    for attempt in range(BEGIN_ATTEMPTS):
        try:
            conn.execute("BEGIN IMMEDIATE")
            return
        except sqlite3.OperationalError as error:
            text = str(error).lower()
            if "locked" not in text and "busy" not in text:
                raise
            if attempt + 1 == BEGIN_ATTEMPTS:
                raise
            time.sleep(0.2 * (2**attempt))


def inventory_counts(conn: sqlite3.Connection, account: str, types: list[int],
                     low_rarity: int, high_rarity: int) -> dict[tuple[int, int], int]:
    marks = ",".join("?" * len(types))
    rows = conn.execute(
        "SELECT type,rarity,count FROM inventory WHERE account=?1 "
        f"AND type IN ({marks}) AND rarity BETWEEN ?{len(types) + 2} AND ?{len(types) + 3}",
        (account, *types, low_rarity, high_rarity),
    )
    return {(row[0], row[1]): row[2] for row in rows}


def reconcile_equipment(conn: sqlite3.Connection, account: str,
                        balances: dict[tuple[int, int], int],
                        forged_types: set[int]) -> int:
    if not conn.execute(
        "SELECT 1 FROM sqlite_master WHERE type='table' AND name='equipment'"
    ).fetchone():
        return 0
    used: dict[tuple[int, int], int] = {}
    excess: list[tuple[str, int]] = []
    for slot, petal, rarity in conn.execute(
        "SELECT slot,type,rarity FROM equipment WHERE account=?1 ORDER BY slot", (account,)
    ):
        key = (petal, rarity)
        if key not in balances:
            continue
        used[key] = used.get(key, 0) + 1
        available = balances[key] + int(rarity == 9 and petal in forged_types)
        if used[key] > available:
            excess.append((account, slot))
    conn.executemany("DELETE FROM equipment WHERE account=?1 AND slot=?2", excess)
    return len(excess)


def grant(args: argparse.Namespace) -> dict[str, object]:
    types = petal_types()
    thresholds = level_thresholds()
    if not 1 <= args.count <= MAX_COUNT:
        refuse(f"--count must be 1..{MAX_COUNT}, got {args.count}")
    if not 0 <= args.rarity_min <= args.rarity_max <= MAX_RARITY:
        refuse(f"--rarity-min/--rarity-max must satisfy 0 <= min <= max <= {MAX_RARITY}")
    if not 1 <= args.level <= len(thresholds):
        refuse(f"--level must be 1..{len(thresholds)} for this client build, got {args.level}")
    if args.skip_petals and args.skip_level:
        refuse("--skip-petals and --skip-level skip everything")
    if not args.db.exists():
        refuse(f"{args.db} does not exist; start the world host once so it creates the store")

    selected = parse_types(args.types, types)
    rarities = list(range(args.rarity_min, args.rarity_max + 1))
    experience = thresholds[args.level - 1]
    account = args.account

    conn = sqlite3.connect(args.db, timeout=BUSY_TIMEOUT_MS / 1000)
    conn.isolation_level = None
    conn.execute(f"PRAGMA busy_timeout={BUSY_TIMEOUT_MS}")
    try:
        known = conn.execute("SELECT 1 FROM guests WHERE token=?1", (account,)).fetchone()
        profile = conn.execute("SELECT 1 FROM profiles WHERE account=?1", (account,)).fetchone()
        if not known:
            refuse(f"unknown account {account}: no guests row")
        if not profile:
            refuse(f"account {account} has no profile row; log the guest in once first")

        if args.backup and not args.dry_run:
            backup_database(conn, args.backup)

        report: dict[str, object] = {
            "account": account,
            "database": str(args.db),
            "dryRun": args.dry_run,
            "profileVersion": {},
        }

        begin_immediate(conn)
        try:
            # The IMMEDIATE lock is held, so this row cannot move under us: the
            # version bump below is exactly one past the value reported here.
            row = conn.execute(
                "SELECT version,experience FROM profiles WHERE account=?1", (account,)
            ).fetchone()
            if not row:
                refuse(f"account {account} lost its profile row; refusing to commit")
            version_before, experience_before = int(row[0]), int(row[1])
            report["profileVersion"] = {"before": version_before}

            existing = inventory_counts(conn, account, selected, args.rarity_min, args.rarity_max)
            has_forged = conn.execute(
                "SELECT 1 FROM sqlite_master WHERE type='table' AND name='forged_uniques'"
            ).fetchone()
            forged_types: set[int] = set()
            if not args.skip_petals and has_forged and 9 in rarities:
                forged_types = {
                    row[0] for row in conn.execute(
                        "SELECT type FROM forged_uniques WHERE owner=?1", (account,)
                    )
                }
                if args.count == MAX_COUNT and forged_types.intersection(selected):
                    refuse("granted count plus the separately forged Unique exceeds the client limit")
            pending = [
                (account, petal, rarity, args.count)
                for petal in selected
                for rarity in rarities
                if existing.get((petal, rarity)) != args.count
            ]
            stored_level_before = level_from_experience(thresholds, experience_before)
            # Experience only ever moves up: lowering it could drop a guest that
            # already sits past the target threshold back onto the exact one.
            raise_level = experience_before < experience

            if pending and not args.skip_petals:
                conn.executemany(
                    "INSERT INTO inventory(account,type,rarity,count) VALUES(?1,?2,?3,?4) "
                    "ON CONFLICT(account,type,rarity) DO UPDATE SET count=excluded.count",
                    pending,
                )
            unequipped = 0
            if not args.skip_petals:
                balances = {(petal, rarity): args.count for petal in selected for rarity in rarities}
                unequipped = reconcile_equipment(conn, account, balances, forged_types)
            if raise_level and not args.skip_level:
                conn.execute(
                    "UPDATE profiles SET experience=?1 WHERE account=?2", (experience, account)
                )

            changed = bool((pending and not args.skip_petals) or unequipped or
                           (raise_level and not args.skip_level))
            bump = changed and not args.no_version_bump
            if bump:
                cursor = conn.execute(
                    "UPDATE profiles SET version=version+1 WHERE account=?1 AND version<?2",
                    (account, VERSION_CEILING),
                )
                if cursor.rowcount != 1:
                    refuse("profile version exhausted; refusing to commit")

            # Read everything back inside the transaction: a wrong grid or a
            # level that does not round-trip aborts the whole grant.
            after = inventory_counts(conn, account, selected, args.rarity_min, args.rarity_max)
            missing = [
                (petal, rarity)
                for petal in selected
                for rarity in rarities
                if after.get((petal, rarity)) != args.count
            ]
            if missing and not args.skip_petals:
                refuse(f"verification failed for {len(missing)} slot(s), e.g. {missing[0]}")
            version_after = int(
                conn.execute("SELECT version FROM profiles WHERE account=?1", (account,)).fetchone()[0]
            )
            stored_experience = int(
                conn.execute(
                    "SELECT experience FROM profiles WHERE account=?1", (account,)
                ).fetchone()[0]
            )
            stored_level = level_from_experience(thresholds, stored_experience)
            if not args.skip_level and stored_level < args.level:
                refuse(
                    "verification failed: experience "
                    f"{stored_experience} is level {stored_level}, not {args.level}"
                )

            report["petals"] = None if args.skip_petals else {
                "types": len(selected),
                "rarities": [args.rarity_min, args.rarity_max],
                "rows": len(selected) * len(rarities),
                "count": args.count,
                "written": len(pending),
                "unequipped": unequipped,
                "verified": not missing,
            }
            report["level"] = None if args.skip_level else {
                "level": args.level,
                "targetExperience": experience,
                "previousExperience": experience_before,
                "levelBefore": stored_level_before,
                "written": raise_level,
                "verified": stored_level >= args.level,
            }
            report["profileVersion"]["after"] = version_after
            report["changed"] = changed
            report["committed"] = not args.dry_run and changed

            if args.dry_run:
                conn.execute("ROLLBACK")
            else:
                conn.execute("COMMIT")
            return report
        except BaseException:
            if conn.in_transaction:
                conn.execute("ROLLBACK")
            raise
    finally:
        conn.close()


def human_report(report: dict[str, object]) -> str:
    lines = [f"account   {report['account']}", f"database  {report['database']}"]
    petals = report.get("petals")
    if petals:
        low, high = petals["rarities"]
        lines.append(
            f"petals    {petals['rows']} rows = {petals['types']} types x rarity "
            f"{low}-{high} @ {petals['count']} each"
            + (f" ({petals['written']} updated)" if petals["written"] else " (already set)")
        )
        if petals["unequipped"]:
            lines.append(f"equipment {petals['unequipped']} excess equipped copies removed")
    level = report.get("level")
    if level:
        if level["written"]:
            detail = (
                f"experience {level['targetExperience']}, was {level['previousExperience']}"
            )
        else:
            detail = (
                f"already level {level['levelBefore']}, "
                f"experience {level['previousExperience']} kept"
            )
        lines.append(f"level     {level['level']} ({detail})")
    versions = report["profileVersion"]
    lines.append(f"version   {versions['before']} -> {versions['after']}")
    if report["dryRun"]:
        state = "rolled back (dry run)"
    elif not report["changed"]:
        state = "already at target, nothing written"
    else:
        state = "committed"
    lines.append(f"state     {state}")
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Grant one local account every petal at a fixed stack and a chosen level.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__.split("Usage:", 1)[0].strip(),
    )
    parser.add_argument("account", help="guest token (guests.token)")
    parser.add_argument("--db", type=Path, default=DEFAULT_DB, help=f"guest store (default {DEFAULT_DB})")
    parser.add_argument("--count", type=int, default=999, help="stack size per petal and rarity")
    parser.add_argument("--rarity-min", type=int, default=1, help="lowest rarity id to fill (0 common)")
    parser.add_argument("--rarity-max", type=int, default=8, help="highest rarity id to fill (9 unique)")
    parser.add_argument("--level", type=int, default=200, help="target level, written as its experience threshold")
    parser.add_argument("--types", default=None, help="limit to catalog ids, e.g. 1-20,50")
    parser.add_argument("--skip-petals", action="store_true", help="only set the level")
    parser.add_argument("--skip-level", action="store_true", help="only fill the inventory")
    parser.add_argument("--no-version-bump", action="store_true", help="do not signal live clients to resync")
    parser.add_argument("--dry-run", action="store_true", help="run the whole grant, then roll back")
    parser.add_argument("--backup", type=Path, default=None, help="write an online .backup copy before mutating")
    parser.add_argument("--json", action="store_true", help="print the report as JSON only")
    args = parser.parse_args(argv)
    if not args.account.strip():
        refuse("account must not be empty")
    args.account = args.account.strip()

    report = grant(args)
    if args.json:
        print(json.dumps(report, sort_keys=True))
    else:
        print(human_report(report))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except sqlite3.OperationalError as error:
        print(f"grant: sqlite error: {error}", file=sys.stderr)
        raise SystemExit(3)
