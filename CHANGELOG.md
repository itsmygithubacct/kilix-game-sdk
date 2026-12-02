# SDK changelog

## v0.7.0 — 2026-12-02

- Game-kit adds swept circle collision against segments, circles and arcs, plus
  contact response for moving surfaces. Arcade games can keep sorted high scores,
  save and load them with kilix-state, and collect initials without allocating.
- The top-down engine adds `ki_td_motion` for interpolating visual positions
  between fixed updates and `ki_td_soft_rgba_nearest` for drawing RGBA sprites
  at fractional scales while keeping opaque pixels opaque.

See the [game-kit changelog](kilix-game-kit/CHANGELOG.md) for collision shapes
and score format details.
