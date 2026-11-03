# Assets

| File | License | Used for |
|---|---|---|
| `fonts/PlusJakartaSans-*.ttf` | SIL Open Font License 1.1 (`fonts/PlusJakartaSans-OFL.txt`) | UI text, matching the Figma mockups |
| `fonts/lucide.ttf` (lucide-static 1.52.0) | ISC (`fonts/lucide-LICENSE.txt`) | Toolbar and navigation icons |
| `tracknote-logo.svg` | TrackNote's own logo, traced from the team's PNG | Wordmark for the login screen |
| `oauth/google.svg`, `oauth/microsoft.svg`, `oauth/apple.svg` | Trademarks of Google, Microsoft and Apple, used under each one's sign-in branding rules | Login screen account buttons |

`src/ui/Icons.hpp` maps Lucide icon names to their codepoints in `lucide.ttf`, generated from `font/info.json` in lucide-static 1.52.0. If the font is updated, regenerate the codepoints too, since they can change between versions.
