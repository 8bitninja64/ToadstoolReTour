"""Merges Aurora pipeline caches (pipeline_cache.db from play-throughs) into assets/initial_pipeline_cache.db,
the shader list shipped next to the executable: Aurora seeds every player's cache from it, and the game
compiles all of it before it starts (and during the first-start compile), so play has no first-time shader
compiles.

The rows are render-state descriptions (TEV/blend/vertex-format configs), not game assets.

  python tools/dev/merge_pipeline_cache.py <pipeline_cache.db> [...]       # adds to the existing file
  python tools/dev/merge_pipeline_cache.py --fresh <pipeline_cache.db> ...  # starts over

Only rows of the newest config_version per type are kept (older ones would be pruned by Aurora anyway).
"""
import os
import sqlite3
import sys

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "initial_pipeline_cache.db")


def main(argv):
    fresh = "--fresh" in argv
    srcs = [a for a in argv if a != "--fresh"]
    if not srcs:
        print(__doc__)
        return 1
    out = os.path.normpath(OUT)
    rows = {}
    schema = None
    sources = ([] if fresh or not os.path.exists(out) else [out]) + srcs
    for path in sources:
        db = sqlite3.connect("file:" + path.replace("\\", "/") + "?mode=ro", uri=True)
        s = db.execute("SELECT value FROM aurora_schema").fetchone()[0]
        if schema is None:
            schema = s
        elif s != schema:
            raise SystemExit(f"{path}: schema {s}, expected {schema}")
        n = 0
        for t, h, ver, size, cfg, first in db.execute(
                "SELECT type, hash, config_version, config_size, config, first_frame_used FROM pipeline_cache"):
            key = (t, h)
            old = rows.get(key)
            if old is None or ver > old[0] or (ver == old[0] and first < old[3]):
                rows[key] = (ver, size, cfg, first)
                n += 1
        db.close()
        print(f"{path}: {n} new or changed")
    newest = {}
    for (t, _), (ver, *_r) in rows.items():
        newest[t] = max(newest.get(t, 0), ver)
    tmp = out + ".tmp"
    if os.path.exists(tmp):
        os.remove(tmp)
    db = sqlite3.connect(tmp)
    db.executescript(
        "CREATE TABLE aurora_schema (value INTEGER NOT NULL);"
        "CREATE TABLE pipeline_cache (type INTEGER NOT NULL, hash INTEGER NOT NULL, config_version INTEGER NOT NULL,"
        " config_size INTEGER NOT NULL, config BLOB NOT NULL, first_frame_used INTEGER NOT NULL,"
        " PRIMARY KEY (type, hash));")
    db.execute("INSERT INTO aurora_schema VALUES (?)", (schema,))
    kept = 0
    for (t, h), (ver, size, cfg, first) in sorted(rows.items(), key=lambda kv: kv[1][3]):
        if ver != newest[t]:
            continue
        db.execute("INSERT INTO pipeline_cache VALUES (?, ?, ?, ?, ?, ?)", (t, h, ver, size, cfg, first))
        kept += 1
    db.commit()
    db.execute("VACUUM")
    db.close()
    os.replace(tmp, out)
    print(f"{out}: {kept} pipelines")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
