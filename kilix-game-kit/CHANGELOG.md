# Changelog

## 0.6.0 - unreleased

- Advance soft-raster to 66449a9. `sr_fill_convex()` now fills each row as
  runs between its edge crossings instead of testing every pixel of the
  bounding box against every edge: about five times faster on a large
  polygon, with the same pixels. The update also brings soft-raster's
  opaque fill, line and ring fast paths, guarded aliased blits, letterbox
  scaling that clears only the bars, and the graph primitives
  (`sr_polyline()`, `sr_fill_polygon_aa()`, rounded rectangles, cubic
  flattening).
- Add `kilix_game_policy`: a bounded, allocation-free-after-load runtime for
  tiny dense ReLU policy networks. Versioned `KXPOLICY` blobs carry a
  calibration temperature and an FNV-1a-64 digest. Damaged, truncated,
  oversized or non-finite blobs are refused. Also adds argmax and softmax
  helpers. Layers may be up to 1024 units wide, which covers board-game
  policies that read a whole table (e.g. 690 inputs, 681 actions); a blob
  wider than a reader's bound is refused as a shape error, never truncated.
- Add `tools/kilix_policy.py` to pack, verify and embed policy blobs, with a
  drift check for generated headers. C and Python tests share one reference
  blob digest.

## 0.5.0 - 2026-08-09

- Saturate extreme caller-supplied clock deltas before fixed-step clamping.
- Preserve pre-existing crash-signal dispositions and make the sanitizer
  build compatible with the runtime signal contract.
- Validate aggregate audio-table bounds and replace repeated cue-slot scans
  with bounded direct tracking.
- Reject overflowing image spans and write PPM rows in bounded chunks.
- Make dependency roots and build flags composable, isolate diagnostic builds,
  and add Clang, analyzer, install, benchmark, and release-gate coverage.
- Advance the minor version for the reviewed aggregate dependency layouts;
  all static consumers must rebuild with one consistent header/object set.
