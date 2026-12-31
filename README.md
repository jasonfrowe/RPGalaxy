# RP6502 Galaxy Simulator 🌌

A strange attractor drawn as a galaxy, with music: a graphical demo for the [RP6502 Picocomputer](https://github.com/picocomputer/rp6502).

<!-- rp6502
preset: llvm-mos/Release
publish: RPGalaxy.zip
frames: 600
-->
[![RPGalaxy](images/RPGalaxy.gif)](https://jasonfrowe.github.io/RPGalaxy/RPGalaxy/)

▶ **[Run it in your browser](https://jasonfrowe.github.io/RPGalaxy/RPGalaxy/)**

## Controls 🎛️
| Key | Gamepad | |
|---|---|---|
| Space | A | A new galaxy |
| Left, Right | D-pad | Other colors: Hubble, Aurora, Ember, Ice |
| Up, Down | D-pad | Faster, slower, or standing still |
| M | | Music on, off |
| C | X | The next colors |
| Esc | Start | The menu: music, and quit |
| Q | | Quit at once |

## The Simulation 🌀
The core visual is a **strange attractor** mathematical system, inspired by a generative art algorithm.
*   **Math**: The system iterates $x$ and $y$ coordinates through a feedback loop involving sine and cosine waves:
    ```python
    u = sin(i+y) + sin(r*i+x)
    v = cos(i+y) + cos(r*i+x)
    x = u + t
    y = v
    ```
*   **Visuals**: 
    *   **Two streams**: The first half of the particles is one color, the second half another. Where they meet, their light adds up.
    *   **Rendering**: Uses a 3x3 blur accumulation buffer to create soft, glowing trails that decay over time.

### How it runs on an 8 MHz 6502 ⚙️
Every point is made from the one before it, 80 x 80 = 6400 of them a frame, so none can be skipped or done ahead. A frame took 4 seconds; now it's about 0.29.
*   **Sums of sines**: `u` and `v` are each the sum of two table entries. What depends on them (the next angle, the column, the row) is looked up by that sum, so there's nothing to multiply. The table for `x = u + t` is made anew for each frame.
*   **The bitmap** is 256 pixels wide, enough for the disc. The address of a pixel is then its row and its column, one byte each.
*   **Blur and decay**: one of the RIA's portals reads while the other writes. The new brightness of a pixel is looked up too.

`src/points.S` is the inner loop, about 320 cycles a point; `src/galaxy.c` makes the tables.

## Technical Details 🛠️
*   **Platform**: RP6502 (6502 CPU + Raspberry Pi Pico VGA).
*   **Language**: C (LLVM-MOS SDK).
*   **Math**: Fixed point and tables, no floating point.
