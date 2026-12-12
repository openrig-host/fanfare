# Hero artwork (AI-generated backdrops)

This folder is the drop-in contract for generated (Gemini or otherwise) hero
images used by Sound Library surfaces. It ships EMPTY on purpose: the app falls
back to the vector badge artwork until real images land here.

## Contract

- PNG files, named `hero_<id>.png` (id without the prefix becomes the lookup
  key). Current consumers:
  - `hero_sf2.png` - the SoundFont editor panel's artwork tile.
- Aim for ~1024x680 (3:2) or larger; PNG-24. The build embeds them, so keep
  each file under ~1 MB.

## Build steps

1. Generate the images (example Gemini prompt that matches Fanfare's look:
   "Dark charcoal studio hardware faceplate texture, subtle brushed metal, soft
   orange rim light from the top edge, Teenage Engineering style minimalism,
   no text, no logos, 3:2 aspect").
2. Drop them here as `hero_<id>.png`.
3. `python tools/generate_soundlibrary_heroes.py` - emits
   `Source/SoundLibrary/SoundLibraryHeroes.inc` (base64-encoded).
4. Rebuild. `SoundFontComponent` picks heroes up via `__has_include` and falls
   back to the vector badge when the include is absent.
