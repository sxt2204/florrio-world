#pragma once

// Fixtures built from a current save need the pre-v22 tables for the outbox backfill.
inline constexpr char legacy_pickups[] =
    "CREATE TABLE pickup_operations(id INTEGER PRIMARY KEY,account TEXT,profile_version INTEGER);"
    "CREATE TRIGGER pickup_operations_immutable_delete BEFORE DELETE ON pickup_operations "
    "BEGIN SELECT RAISE(ABORT,'Immutable pickup operation'); END;"
    "CREATE TABLE pickup_outbox(operation_id INTEGER PRIMARY KEY REFERENCES pickup_operations(id),"
    "delivered INTEGER NOT NULL DEFAULT 0);";
