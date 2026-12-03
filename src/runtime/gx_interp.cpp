#include "gx_interp.h"

#include "log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace gxinterp {

namespace {

// 3x4 affine matrices, row-major: x' = m0 x + m1 y + m2 z + m3, ...
void mul(const float* a, const float* b, float* o) {
  for (int r = 0; r < 3; r++) {
    for (int c = 0; c < 4; c++) {
      float v = a[r * 4 + 0] * b[0 * 4 + c] + a[r * 4 + 1] * b[1 * 4 + c] + a[r * 4 + 2] * b[2 * 4 + c];
      if (c == 3) v += a[r * 4 + 3];
      o[r * 4 + c] = v;
    }
  }
}

bool inverse(const float* m, float* o) {
  const double a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
  const double A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
  const double det = a * A + b * B + c * C;
  if (!(std::fabs(det) > 1e-12)) return false;
  const double k = 1.0 / det;
  double r[9] = {A * k, -(b * i - c * h) * k, (b * f - c * e) * k,
                 B * k, (a * i - c * g) * k,  -(a * f - c * d) * k,
                 C * k, -(a * h - b * g) * k, (a * e - b * d) * k};
  for (int y = 0; y < 3; y++) {
    o[y * 4 + 0] = (float)r[y * 3 + 0];
    o[y * 4 + 1] = (float)r[y * 3 + 1];
    o[y * 4 + 2] = (float)r[y * 3 + 2];
    o[y * 4 + 3] = (float)-(r[y * 3 + 0] * m[3] + r[y * 3 + 1] * m[7] + r[y * 3 + 2] * m[11]);
  }
  return true;
}

float tlen(const float* m) { return std::sqrt(m[3] * m[3] + m[7] * m[7] + m[11] * m[11]); }

// Rotation angle (radians) of the 3x3 part, columns normalised.
float rotAngle(const float* m) {
  float s[3];
  for (int c = 0; c < 3; c++) s[c] = std::sqrt(m[c] * m[c] + m[4 + c] * m[4 + c] + m[8 + c] * m[8 + c]);
  if (s[0] <= 0 || s[1] <= 0 || s[2] <= 0) return 3.14159f;
  float tr = m[0] / s[0] + m[5] / s[1] + m[10] / s[2];
  float x = (tr - 1.0f) * 0.5f;
  x = x < -1 ? -1 : x > 1 ? 1 : x;
  return std::acos(x);
}

// Angle between the rotations of a and b (columns normalised).
float angleBetween(const float* a, const float* b) {
  float tr = 0;
  for (int c = 0; c < 3; c++) {
    float sa = std::sqrt(a[c] * a[c] + a[4 + c] * a[4 + c] + a[8 + c] * a[8 + c]);
    float sb = std::sqrt(b[c] * b[c] + b[4 + c] * b[4 + c] + b[8 + c] * b[8 + c]);
    if (sa <= 0 || sb <= 0) return 3.14159f;
    tr += (a[c] * b[c] + a[4 + c] * b[4 + c] + a[8 + c] * b[8 + c]) / (sa * sb);
  }
  float x = (tr - 1.0f) * 0.5f;
  x = x < -1 ? -1 : x > 1 ? 1 : x;
  return std::acos(x);
}

// E = the delta d scaled toward identity: t = 1 gives d, t = 0 identity (rotation by quaternion nlerp,
// column scales and translation linearly).
void partialDelta(const float* d, float t, float* e) {
  float s[3], R[9];
  bool ok = true;
  for (int c = 0; c < 3; c++) {
    s[c] = std::sqrt(d[c] * d[c] + d[4 + c] * d[4 + c] + d[8 + c] * d[8 + c]);
    if (!(s[c] > 1e-6f)) ok = false;
  }
  if (ok) {
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 3; c++) R[r * 3 + c] = d[r * 4 + c] / s[c];
    auto dot = [&](int a, int b) { return R[a] * R[b] + R[3 + a] * R[3 + b] + R[6 + a] * R[6 + b]; };
    float det = R[0] * (R[4] * R[8] - R[5] * R[7]) - R[1] * (R[3] * R[8] - R[5] * R[6]) + R[2] * (R[3] * R[7] - R[4] * R[6]);
    ok = det > 0 && std::fabs(dot(0, 1)) < 1e-3f && std::fabs(dot(0, 2)) < 1e-3f && std::fabs(dot(1, 2)) < 1e-3f;
  }
  if (!ok) {
    for (int k = 0; k < 12; k++) {
      const float id = (k == 0 || k == 5 || k == 10) ? 1.0f : 0.0f;
      e[k] = id + t * (d[k] - id);
    }
    return;
  }
  // Quaternion of R (w >= 0, so nlerp from identity takes the short way).
  float w, x, y, z;
  const float tr = R[0] + R[4] + R[8];
  if (tr > 0) {
    float S = std::sqrt(tr + 1.0f) * 2;
    w = 0.25f * S, x = (R[7] - R[5]) / S, y = (R[2] - R[6]) / S, z = (R[3] - R[1]) / S;
  } else if (R[0] > R[4] && R[0] > R[8]) {
    float S = std::sqrt(1.0f + R[0] - R[4] - R[8]) * 2;
    w = (R[7] - R[5]) / S, x = 0.25f * S, y = (R[1] + R[3]) / S, z = (R[2] + R[6]) / S;
  } else if (R[4] > R[8]) {
    float S = std::sqrt(1.0f + R[4] - R[0] - R[8]) * 2;
    w = (R[2] - R[6]) / S, x = (R[1] + R[3]) / S, y = 0.25f * S, z = (R[5] + R[7]) / S;
  } else {
    float S = std::sqrt(1.0f + R[8] - R[0] - R[4]) * 2;
    w = (R[3] - R[1]) / S, x = (R[2] + R[6]) / S, y = (R[5] + R[7]) / S, z = 0.25f * S;
  }
  if (w < 0) w = -w, x = -x, y = -y, z = -z;
  w = 1.0f + t * (w - 1.0f), x *= t, y *= t, z *= t;
  const float n = std::sqrt(w * w + x * x + y * y + z * z);
  w /= n, x /= n, y /= n, z /= n;
  const float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w),
                      2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                      2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y)};
  for (int rr = 0; rr < 3; rr++) {
    for (int c = 0; c < 3; c++) e[rr * 4 + c] = r[rr * 3 + c] * (1.0f + t * (s[c] - 1.0f));
    e[rr * 4 + 3] = t * d[rr * 4 + 3];
  }
}

void putBE(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
uint32_t fbits(float f) {
  uint32_t b;
  memcpy(&b, &f, 4);
  return b;
}
float bitsf(uint32_t b) {
  float f;
  memcpy(&f, &b, 4);
  return f;
}

bool persp(const MtxRec& r) { return (r.flags & (kPersp | kOrtho)) == kPersp; }

float envf(const char* name, float def) {
  const char* v = getenv(name);
  return v ? (float)atof(v) : def;
}

}  // namespace

void FrameMeta::clear() {
  mtx.clear();
  proj.clear();
  for (int16_t& r : lastRow) r = -1;
  lastProj = -1;
  serial = 0;
  unkeyedPersp = 0;
  eligible = ok = false;
  restoreTail.clear();
  buffers.clear();
}

void FrameMeta::swap(FrameMeta& o) {
  mtx.swap(o.mtx);
  proj.swap(o.proj);
  for (int k = 0; k < 32; k++) std::swap(lastRow[k], o.lastRow[k]);
  std::swap(lastProj, o.lastProj);
  std::swap(serial, o.serial);
  std::swap(unkeyedPersp, o.unkeyedPersp);
  std::swap(eligible, o.eligible);
  std::swap(ok, o.ok);
  restoreTail.swap(o.restoreTail);
  buffers.swap(o.buffers);
}

bool prepare(const FrameMeta& prev, FrameMeta& cur, bool objects, Stats* st) {
  const auto t0 = std::chrono::steady_clock::now();
  cur.ok = false;
  cur.restoreTail.clear();
  for (MtxRec& r : cur.mtx) r.how = 0;
  for (ProjRec& p : cur.proj) p.patch = false;
  static const bool logEvents = getenv("MGTT_INTERP_STATS") != nullptr;
  auto event = [&](const char* what, float a, float b) {
    if (logEvents) LOG_INFO("interp frame %u: %s (%.3f, %.3f)", cur.serial, what, a, b);
  };
  auto done = [&](bool ok) {
    if (st) {
      st->frames++;
      st->prepareMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      if (ok) {
        st->interpolated++;
        for (const MtxRec& r : cur.mtx) {
          if (r.how == 1) st->matched++;
          else if (r.how == 2) st->camera++;
          else st->untouched++;
        }
        st->unkeyed += cur.unkeyedPersp;
      }
    }
    return ok;
  };
  if (!prev.eligible || !cur.eligible || cur.serial != prev.serial + 1) {
    if (st) st->ineligible++;
    return done(false);
  }
  // Projection: the first perspective block of each frame (the main camera). A FOV jump is a cut.
  auto firstPersp = [](const FrameMeta& m) -> const ProjRec* {
    for (const ProjRec& p : m.proj)
      if (p.bits[6] == 0) return &p;
    return nullptr;
  };
  const ProjRec* pp = firstPersp(prev);
  const ProjRec* cp = firstPersp(cur);
  if (!pp || !cp) {
    if (st) st->ineligible++;
    return done(false);
  }
  for (int k : {0, 2}) {
    const float a = bitsf(pp->bits[k]), b = bitsf(cp->bits[k]);
    if (!(std::fabs(b) > 1e-6f) || std::fabs(a / b - 1.0f) > 0.15f) {
      event("cut: projection", a, b);
      if (st) st->cuts++;
      return done(false);
    }
  }
  // Camera delta: loads drawn once (by key) in both frames; static geometry agrees on one delta.
  std::unordered_map<uint64_t, int> prevKey, curKey;  // key -> index, or -1 if repeated
  prevKey.reserve(prev.mtx.size());
  curKey.reserve(cur.mtx.size());
  for (int i = 0; i < (int)prev.mtx.size(); i++)
    if (persp(prev.mtx[i])) {
      auto [it, fresh] = prevKey.emplace(prev.mtx[i].key1, i);
      if (!fresh) it->second = -1;
    }
  for (int i = 0; i < (int)cur.mtx.size(); i++)
    if (persp(cur.mtx[i])) {
      auto [it, fresh] = curKey.emplace(cur.mtx[i].key1, i);
      if (!fresh) it->second = -1;
    }
  struct Pair {
    int c, p;
    float d[12];
  };
  std::vector<Pair> pairs;
  std::vector<float> depths;
  for (auto& [k, ci] : curKey) {
    if (ci < 0) continue;
    auto it = prevKey.find(k);
    if (it == prevKey.end() || it->second < 0) continue;
    Pair pr{ci, it->second, {}};
    float inv[12];
    if (!inverse(cur.mtx[ci].m, inv)) continue;
    mul(prev.mtx[pr.p].m, inv, pr.d);
    pairs.push_back(pr);
  }
  for (const MtxRec& r : cur.mtx)
    if (persp(r)) depths.push_back(tlen(r.m));
  if (depths.empty()) {
    if (st) st->ineligible++;
    return done(false);
  }
  std::nth_element(depths.begin(), depths.begin() + depths.size() / 2, depths.end());
  const float medDepth = depths[depths.size() / 2];
  static const float rotTol = envf("MGTT_INTERP_ROTTOL", 2e-3f);
  static const float trTol = envf("MGTT_INTERP_TRTOL", 2e-3f);
  auto agree = [&](const float* a, const float* b) {
    for (int k = 0; k < 12; k++) {
      if (k % 4 == 3) continue;
      if (std::fabs(a[k] - b[k]) > rotTol) return false;
    }
    const float tol = trTol * (1.0f + tlen(a) + 0.05f * medDepth);
    const float dx = a[3] - b[3], dy = a[7] - b[7], dz = a[11] - b[11];
    return std::sqrt(dx * dx + dy * dy + dz * dz) <= tol;
  };
  int best = -1, bestIn = 0;
  const int n = (int)pairs.size();
  const int tries = std::min(n, 48);
  for (int t = 0; t < tries; t++) {
    const int c = (int)((int64_t)t * n / tries);
    int in = 0;
    for (int j = 0; j < n; j++) in += agree(pairs[c].d, pairs[j].d);
    if (in > bestIn) bestIn = in, best = c;
  }
  static const bool log = getenv("MGTT_INTERP_STATS") != nullptr && atoi(getenv("MGTT_INTERP_STATS")) >= 2;
  if (log)
    LOG_INFO("interp frame %u: %zu loads, %d unique pairs, best consensus %d, median depth %.1f", cur.serial,
             cur.mtx.size(), n, bestIn, medDepth);
  if (best < 0 || bestIn < std::max(6, n / 4)) {
    event("no camera consensus (agreeing, pairs)", (float)bestIn, (float)n);
    if (st) st->noConsensus++;
    return done(false);
  }
  float D[12];
  memcpy(D, pairs[best].d, sizeof D);
  if (rotAngle(D) > 25.0f * 3.14159265f / 180.0f || tlen(D) > 0.35f * medDepth) {
    event("cut: camera jump (degrees, distance / depth)", rotAngle(D) * 57.2958f, tlen(D) / medDepth);
    if (st) st->cuts++;
    return done(false);
  }
  // Per load: its own previous pose if a partner fits (moving objects), otherwise the camera delta.
  std::unordered_multimap<uint64_t, int> byKey1, byKey2;
  std::vector<uint8_t> used(prev.mtx.size(), 0);
  if (objects) {
    for (int i = 0; i < (int)prev.mtx.size(); i++)
      if (persp(prev.mtx[i])) byKey1.emplace(prev.mtx[i].key1, i), byKey2.emplace(prev.mtx[i].key2, i);
  }
  for (MtxRec& r : cur.mtx) {
    if (!persp(r)) continue;
    r.how = 2;
    memcpy(r.d, D, sizeof D);
    if (!objects) continue;
    float DB[12];
    mul(D, r.m, DB);
    const float scale = std::max(tlen(r.m), 1e-3f);
    int bestC = -1;
    float bestRes = 1e30f, bestAng = 0, bestRel = 0;
    for (auto* map : {&byKey1, &byKey2}) {
      auto range = map->equal_range(map == &byKey1 ? r.key1 : r.key2);
      int scanned = 0;
      for (auto it = range.first; it != range.second && scanned < 256; ++it, ++scanned) {
        if (used[it->second]) continue;
        const float* A = prev.mtx[it->second].m;
        const float ang = angleBetween(A, DB);
        const float dx = A[3] - DB[3], dy = A[7] - DB[7], dz = A[11] - DB[11];
        const float rel = std::sqrt(dx * dx + dy * dy + dz * dz) / scale;
        const float res = ang + rel;
        if (res < bestRes) bestRes = res, bestC = it->second, bestAng = ang, bestRel = rel;
      }
      if (bestC >= 0) break;  // key2 only when key1 found nothing
    }
    if (bestC < 0 || bestAng > 12.0f * 3.14159265f / 180.0f || bestRel > 0.15f) continue;
    float inv[12];
    if (!inverse(r.m, inv)) continue;
    used[bestC] = 1;
    mul(prev.mtx[bestC].m, inv, r.d);
    r.how = 1;
  }
  // Perspective projections equal to the main one follow its change (smooth zooms).
  bool projChanged = false;
  for (int k = 0; k < 6; k++) projChanged |= pp->bits[k] != cp->bits[k];
  if (projChanged) {
    for (ProjRec& p : cur.proj) {
      if (memcmp(p.bits, cp->bits, sizeof p.bits) != 0) continue;
      p.patch = true;
      for (int k = 0; k < 6; k++) p.from[k] = bitsf(pp->bits[k]);
    }
  }
  // The tail: the original values of every patched row / projection still in effect at the frame's end.
  auto put = [&](uint32_t v) {
    uint8_t b[4];
    putBE(b, v);
    cur.restoreTail.insert(cur.restoreTail.end(), b, b + 4);
  };
  for (int row = 0; row < 30; row++) {
    const int i = cur.lastRow[row];
    if (i < 0 || cur.mtx[i].how == 0) continue;
    const MtxRec& r = cur.mtx[i];
    cur.restoreTail.push_back(0x10);
    put(0x00030000u | (uint32_t)row * 4);
    for (int k = 0; k < 4; k++) put(r.bits[(row - r.row) * 4 + k]);
  }
  if (cur.lastProj >= 0 && cur.proj[cur.lastProj].patch) {
    cur.restoreTail.push_back(0x10);
    put(0x00061020u);
    for (int k = 0; k < 7; k++) put(cur.proj[cur.lastProj].bits[k]);
  }
  cur.ok = true;
  return done(true);
}

void apply(std::vector<uint8_t>& s, const FrameMeta& cur, float alpha) {
  if (!cur.ok) return;
  const bool exact = alpha >= 1.0f;
  const float t = 1.0f - alpha;
  for (const MtxRec& r : cur.mtx) {
    if (!r.how || r.off + 48 > s.size()) continue;
    uint8_t* p = s.data() + r.off;
    if (exact) {
      for (int k = 0; k < 12; k++) putBE(p + 4 * k, r.bits[k]);
      continue;
    }
    float E[12], M[12];
    partialDelta(r.d, t, E);
    mul(E, r.m, M);
    for (int k = 0; k < 12; k++) putBE(p + 4 * k, fbits(M[k]));
  }
  for (const ProjRec& pr : cur.proj) {
    if (!pr.patch || pr.off + 28 > s.size()) continue;
    uint8_t* p = s.data() + pr.off;
    for (int k = 0; k < 6; k++) {
      const float to = bitsf(pr.bits[k]);
      putBE(p + 4 * k, exact ? pr.bits[k] : fbits(pr.from[k] + alpha * (to - pr.from[k])));
    }
  }
}

void restore(std::vector<uint8_t>& s, const FrameMeta& cur) {
  if (!cur.ok) return;
  for (const MtxRec& r : cur.mtx) {
    if (!r.how || r.off + 48 > s.size()) continue;
    for (int k = 0; k < 12; k++) putBE(s.data() + r.off + 4 * k, r.bits[k]);
  }
  for (const ProjRec& pr : cur.proj) {
    if (!pr.patch || pr.off + 28 > s.size()) continue;
    for (int k = 0; k < 6; k++) putBE(s.data() + pr.off + 4 * k, pr.bits[k]);
  }
}

uint32_t checkOffsets(const std::vector<uint8_t>& s, const FrameMeta& cur) {
  uint32_t bad = 0;
  for (const MtxRec& r : cur.mtx) {
    bool ok = r.off >= 5 && r.off + 48 <= s.size() && s[r.off - 5] == 0x10 &&
              be32(&s[r.off - 4]) == (0x000B0000u | (uint32_t)r.row * 4);
    for (int k = 0; ok && k < 12; k++) ok = be32(&s[r.off + 4 * k]) == r.bits[k];
    bad += !ok;
  }
  for (const ProjRec& pr : cur.proj) {
    bool ok = pr.off >= 5 && pr.off + 28 <= s.size() && s[pr.off - 5] == 0x10 && be32(&s[pr.off - 4]) == 0x00061020u;
    for (int k = 0; ok && k < 7; k++) ok = be32(&s[pr.off + 4 * k]) == pr.bits[k];
    bad += !ok;
  }
  return bad;
}

}  // namespace gxinterp
