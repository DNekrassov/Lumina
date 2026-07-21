# Fonts

## Why this one is committed

`assets/models/` is git-ignored because sample models are *optional* — the demo
degrades to an empty picker without them. A font is different: a HUD with no
font is simply broken, and a fresh clone should render text with no fetch step
and no network. So one font is committed as a **functional dependency**.

- **`DejaVuSansMono.ttf`** (336 KB) — copied from the Debian `fonts-dejavu-core`
  package. Monospace suits a debug readout, and the licence
  (`LICENSE.txt`, a Bitstream Vera derivative) explicitly permits
  redistribution and modification.

## Using a different font

`Font::loadFromFile` takes any path, so drop another `.ttf` here and point at
it:

```cpp
auto font = overlay2d::Font::loadFromFile(
    device, LUMINA_ASSETS_DIR "/fonts/YourFont.ttf", 18.0f);
```

Glyphs are baked once into a 512x512 atlas covering printable ASCII (32-126) at
the requested pixel size, with 2x oversampling. A font too large to fit at that
size fails to load and says so — raise the atlas size or lower the pixel height.
