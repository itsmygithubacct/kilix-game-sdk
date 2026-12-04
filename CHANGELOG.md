# SDK changelog

## Unreleased

- The top-down engine adds `ki_td_steer`, which approaches a digital
  eight-way target velocity by a limited step. Existing motion calls are
  unchanged.
- Game-kit compiles kitty-input's device-name joystick layout and pins the
  terminal session that provides it. See the game-kit changelog.

## v0.7.1 — 2026-12-04

- Game-kit 0.7.1 can deliver host gamepad events, off unless a game asks, and
  can run a live generator through a bus gain. pcm-mixer 0.4.1 reports its
  sample rate. See the game-kit changelog.

## v0.7.0 — 2026-12-02

- Game-kit adds swept circle collision against segments, circles and arcs, plus
  contact response for moving surfaces. Arcade games can keep sorted high scores,
  save and load them with kilix-state, and collect initials without allocating.
- The top-down engine adds `ki_td_motion` for interpolating visual positions
  between fixed updates and `ki_td_soft_rgba_nearest` for drawing RGBA sprites
  at fractional scales while keeping opaque pixels opaque.

See the [game-kit changelog](kilix-game-kit/CHANGELOG.md) for collision shapes
and score format details.
