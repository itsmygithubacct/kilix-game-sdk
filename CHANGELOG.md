# SDK changelog

## Unreleased

- Game-kit can pace render callbacks independently of input and fixed steps.
  A redraw request or a resume makes the next frame due immediately.
- The assets make fragment builds each consumer's library in its own build
  directory by default. Projects can still override `KILIX_ASSETS_BUILD_DIR`.
- Soft-raster adds clipped sprite regions and additive blending, and speeds
  up fills and rounded strokes. The terminal session finishes pending output
  during an orderly shutdown.

## v0.7.0 — 2026-12-02

- Game-kit adds swept circle collision against segments, circles and arcs, plus
  contact response for moving surfaces. Arcade games can keep sorted high scores,
  save and load them with kilix-state, and collect initials without allocating.
- The top-down engine adds `ki_td_motion` for interpolating visual positions
  between fixed updates and `ki_td_soft_rgba_nearest` for drawing RGBA sprites
  at fractional scales while keeping opaque pixels opaque.

See the [game-kit changelog](kilix-game-kit/CHANGELOG.md) for collision shapes
and score format details.
