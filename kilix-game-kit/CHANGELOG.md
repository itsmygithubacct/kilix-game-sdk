# Changelog

## Unreleased

- Pin kitty-terminal-session that maps raw joystick numbers onto named
  controls by device name, and compile that unit into the game-kit archive.

## 0.7.1 - 2026-12-04

- The runtime host can deliver gamepad events. Set `gamepads` on the host
  options and a `gamepad` callback; the host polls the kernel joystick
  interface and forwards each event. The option defaults to off, and it is
  ignored when the host is headless, so existing games are unchanged.
- `kilix_game_audio_set_generator()` places a live generator on a bus. The
  mixer thread scales each block by the master gain times that bus, so a
  synthesizer follows the sliders. Voices and scene music are unchanged.

## 0.7.0 - 2026-12-02

- Add `kilix_game_collide2d`: continuous 2D collision for fast round bodies.
  Exact swept tests of a moving circle against capsules (thick or
  zero-thickness segments), circles and stroked circular arcs report the
  earliest approaching time of impact, contact centre and surface normal, so a
  ball cannot tunnel through a wall at any speed. Static penetration queries
  cover the same shapes plus tapered capsules (the convex hull of two circles,
  e.g. a pinball flipper), and `kilix_collide2d_respond()` applies restitution
  and Coulomb friction against moving surfaces.
- Add `kilix_game_scores`: sorted arcade high-score tables with sanitized
  names, a versioned bounded codec that rejects unsorted or malformed
  payloads, kilix-state save/load wrappers, and an allocation-free
  initials-entry state machine.
- Existing APIs and layouts are unchanged from 0.6.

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
