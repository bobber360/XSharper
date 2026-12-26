# Changelog

## v1.0.2 - 2026-12-26

- **Fixed:** GTA IV's CORES often didn't work: the plugin recognised the two helper threads only if the game had started
  its threads in one exact order, and that changes from start to start.
- **Fixed:** the menu showed CORES as ON even when nothing had been moved. Now it shows `...` until the threads are
  really moved.
- **Fixed:** switching CORES off and on again starts a full new search.
- **README:** new GTA IV measurements and recommended settings.

## v1.0.1 - 2026-12-23

- **Fixed:** in games with some picture widths (e.g. Toy Story 3 at 1152x640), the right edge of the picture showed a
  copy of the left edge. It happened with every effect. 1280 and 1120 wide games were not affected.

## v1.0 - 2026-12-23

First release.

- **Anti-aliasing:** FXAA or XEdge
- **Sharpening:** RCAS or XSharp
- **Menu:** settings per game in the Xbox Guide
- **GTA IV:** 30 FPS cap and CORES (CPU thread fix)
