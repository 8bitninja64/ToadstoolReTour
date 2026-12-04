"""Merges Aurora pipeline caches (pipeline_cache.db from play-throughs) into assets/initial_pipeline_cache.db,
the shader list shipped next to the executable: Aurora seeds every player's cache from it, and the game
compiles all of it before it starts (and during the first-start compile), so play has no first-time shader
compiles.

The rows are render-state descriptions (TEV/blend/vertex-format configs), not game assets.

  python tools/dev/merge_pipeline_cache.py <pipeline_cache.db> [...]       # adds to the existing file
  python tools/dev/merge_pipeline_cache.py --fresh <pipeline_cache.db> ...  # starts over

Only rows of the newest config_version per type are kept (older ones would be pruned by Aurora anyway).

GX rows of the layout before Aurora patch 0014 (2772 bytes) are migrated: ShaderConfig gained a u32
alphaCoverage after numIndStages (blob offset 2728, zero = off). For every GX row whose alpha compare is a single
GREATER/GEQUAL test (AlphaCompare at offset 2640; not lines/points, lineMode = byte 10 bits 0-1) a foliage-AA
variant (alphaCoverage = 1) is added too, so foliage_aa on and off both start with warm shaders. The offsets were
found by matching rows of an old seed against rows written by the patched build (2026-12-04): re-derive them if
ShaderConfig changes again (a run's pipeline_cache.db shows the new size).
"""
import hashlib
import os
import sqlite3
import struct
import sys

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "initial_pipeline_cache.db")
GX_TYPE, GX_OLD_SIZE, GX_SIZE = 1, 2772, 2776
GX_COVERAGE_OFF, GX_ALPHA_COMPARE_OFF, GX_LINE_MODE_BYTE = 2728, 2640, 10
GX_GREATER, GX_GEQUAL, GX_ALWAYS, GX_NEVER = 4, 6, 7, 0


def coverage_qualifies(cfg):
    """Same test as Aurora's alpha_coverage_threshold (lib/gx/gx.cpp) plus the line/point exclusion."""
    if cfg[GX_LINE_MODE_BYTE] & 3:
        return False
    c0, r0, op, c1, r1 = struct.unpack_from("<5I", cfg, GX_ALPHA_COMPARE_OFF)
    identity = {0: GX_ALWAYS, 1: GX_NEVER}.get(op)
    if identity is None:
        return False

    def single(c, r):
        t = (r + 0.5) / 255 if c == GX_GREATER else (r - 0.5) / 255 if c == GX_GEQUAL else -1
        return 0 < t < 1

    if c1 == identity:
        return single(c0, r0)
    if c0 == identity:
        return single(c1, r1)
    return False


def gx_rows(t, h, ver, size, cfg, first):
    """The row (migrated to the current GX layout) and its foliage-AA variant if it has one."""
    if t != GX_TYPE:
        return [(t, h, ver, size, cfg, first)]
    if size == GX_OLD_SIZE:
        cfg = cfg[:GX_COVERAGE_OFF] + b"\0\0\0\0" + cfg[GX_COVERAGE_OFF:]
        size = GX_SIZE
    if size != GX_SIZE:
        return [(t, h, ver, size, cfg, first)]
    base = cfg[:GX_COVERAGE_OFF] + b"\0\0\0\0" + cfg[GX_COVERAGE_OFF + 4:]
    out = [(t, h, ver, size, base, first)]
    if coverage_qualifies(base):
        out.append((t, h, ver, size, base[:GX_COVERAGE_OFF] + b"\1\0\0\0" + base[GX_COVERAGE_OFF + 4:], first))
    return out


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
        for row in db.execute(
                "SELECT type, hash, config_version, config_size, config, first_frame_used FROM pipeline_cache"):
            for t, h, ver, size, cfg, first in gx_rows(*row):
                key = (t, bytes(cfg))  # by content: migrated rows and variants come from several sources
                old = rows.get(key)
                if old is None or ver > old[0] or (ver == old[0] and first < old[3]):
                    rows[key] = (ver, size, h, first)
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
    for (t, cfg), (ver, size, h, first) in sorted(rows.items(), key=lambda kv: kv[1][3]):
        if ver != newest[t]:
            continue
        if t == GX_TYPE:  # the key of a migrated row or variant: any unique value (Aurora rehashes the config)
            h = int.from_bytes(hashlib.blake2b(cfg, digest_size=8).digest(), "little") >> 1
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
