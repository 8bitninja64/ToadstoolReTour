// Experimental frame interpolation (frame_interpolation = 2..4 / auto): a finished game frame is
// presented K times; the sub-frames before the real one move its 3D from the previous frame's pose
// toward its own.
//
// The GX bridge records, per game frame, every direct position-matrix load (GXLoadPosMtxImm: XF rows
// 0x000-0x077, 12 words) and every projection block it emits, with their byte offsets in the frame
// stream, and marks which loads perspective draws use. prepare() pairs the loads with the previous
// frame's (draw keys), finds the camera delta that the static scene agrees on, rejects cuts, and gives
// each perspective load a delta D (eye space of frame N -> eye space of frame N-1). apply() writes
// interp(D, alpha) * M into the stream in place; restore() writes the original words back. 2D (ortho)
// draws are never touched, so the HUD is frame N's in every sub-frame.
#pragma once

#include <cstdint>
#include <vector>

namespace gxinterp {

enum : uint8_t { kPersp = 1, kOrtho = 2, kKeyed = 4 };

struct MtxRec {
  uint32_t off = 0;           // byte offset of the first value word in the frame stream
  uint8_t row = 0;            // first matrix row (XF address / 4); a load covers row..row+2
  uint8_t flags = 0;          // kPersp / kOrtho: the kinds of draws that used it
  uint8_t how = 0;            // set by prepare: 0 untouched, 1 matched object, 2 rides with the camera
  uint64_t key1 = 0, key2 = 0;  // key of the first draw using it, with / without the position array address
  uint32_t bits[12] = {};     // the words as emitted
  float m[12] = {};           // the same as floats, row-major 3x4 (eye from model)
  float d[12] = {};           // set by prepare: the delta to the previous pose (from = d * m)
};

struct ProjRec {
  uint32_t off = 0;     // byte offset of the first value word (7 words: p0..p5, type)
  uint32_t bits[7] = {};
  float from[6] = {};   // set by prepare when patched
  bool patch = false;
};

struct FrameMeta {
  std::vector<MtxRec> mtx;
  std::vector<ProjRec> proj;
  int16_t lastRow[32];   // record that last wrote each position row (-1: another write or none)
  int32_t lastProj = -1; // record of the last projection block (-1: none or not recorded)
  uint32_t serial = 0;
  uint32_t unkeyedPersp = 0;  // perspective draws whose matrix was not loaded by a recorded load
  bool eligible = false;      // recorded completely in a match (the bridge's verdict)
  bool ok = false;            // prepare() found a usable pairing with the previous frame
  std::vector<uint8_t> restoreTail;  // XF loads that put back the original state at the frame's end
  // MGTT_INTERP_VERIFY: host buffers (pointer, size) the frame stream references.
  std::vector<std::pair<const uint8_t*, uint32_t>> buffers;
  FrameMeta() { clear(); }
  void clear();
  void swap(FrameMeta& o);
};

struct Stats {
  uint32_t frames = 0, interpolated = 0, cuts = 0, noConsensus = 0, ineligible = 0;
  uint64_t matched = 0, camera = 0, untouched = 0, unkeyed = 0;
  double prepareMs = 0;
};

// App thread, once per game frame. prev = frame N-1, cur = frame N. objects: pair moving objects
// with their previous pose (off: everything rides with the camera delta).
bool prepare(const FrameMeta& prev, FrameMeta& cur, bool objects, Stats* stats);
// Writes the blended matrices of cur (prepare() returned true) into the stream; alpha 0 = previous pose.
void apply(std::vector<uint8_t>& stream, const FrameMeta& cur, float alpha);
// Writes the original words back.
void restore(std::vector<uint8_t>& stream, const FrameMeta& cur);
// Checks that every recorded record's bytes equal the recorded words (offset check, no writes).
uint32_t checkOffsets(const std::vector<uint8_t>& stream, const FrameMeta& cur);

}  // namespace gxinterp
