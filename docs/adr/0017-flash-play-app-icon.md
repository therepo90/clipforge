# 0017. "Flash play" application icon

- Status: Accepted, amended by 0018
- Date: 2026-12-16
- Amends: 0012 (App icon)

## Context

The owner found the icon from ADR 0012 (comic play button with neon laser ring and speed lines, gradients and glow)
too "AI-looking". The icon should point to speed and video. Two rounds of proposals were rejected (flat
orange/cream racing stripes, comic superhero primaries with halftone); the owner asked for black and green and
picked "Flash play" from a third round.

## Decision

- The app icon is a black rounded tile, a green disc, a black play triangle with rounded corners and a green
  lightning bolt inside the triangle. Flat colours only (`#0f1210`, `#4ade3a`): no gradients, glow or shadows.
- Below 24 px the bolt is left out: it would be a smudge, and the plain play button reads better.
- It is still drawn in code (`Icons::appIconImage`, ADR 0008) and exported with `clipforge-icon-export`.

## Consequences

- The icon reads on light and dark taskbars thanks to its own black tile.
- The app's UI colours are unchanged; if the owner wants the green carried into the theme, that is a separate
  decision.
