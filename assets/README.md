# Assets

| File | License | Used for |
|---|---|---|
| `fonts/PlusJakartaSans-*.ttf` | SIL Open Font License 1.1 (`fonts/PlusJakartaSans-OFL.txt`) | UI text, matching the Figma mockups |
| `fonts/lucide.ttf` (lucide-static 1.52.0) | ISC (`fonts/lucide-LICENSE.txt`) | Toolbar and navigation icons |

Both licenses allow bundling the fonts with the app. Keep the license files next to the fonts.

`src/ui/Icons.hpp` maps Lucide icon names to their codepoints in `lucide.ttf`, generated from `font/info.json` in lucide-static 1.52.0. If the font is updated, regenerate the codepoints too, since they can change between versions.
