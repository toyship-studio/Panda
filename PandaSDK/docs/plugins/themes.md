# A theme

Take the dark or the light one and say what is different. The rest stays.

```json
{
    "name": "Sunset",
    "base": "dark",
    "colors": {
        "accent": "#F9A445",
        "accentSoft": "#F9A44529",
        "windowBackground": "#161311",
        "surface": "#201B18"
    }
}
```

A color is `#RRGGBB` or `#RRGGBBAA`. The name of the file is a part of the theme's id: rename it, and
everyone who uses the theme goes back to the dark one.

| Color | Where |
|---|---|
| `windowBackground`, `surface`, `surfaceVariant` | the window, its bars and menus, its tabs |
| `input`, `inputDeep` | the fields, the search |
| `textPrimary`, `textSecondary`, `textMuted`, `textDim`, `textDisabled` | text, from the loudest to the quietest |
| `accent`, `accentHover`, `accentPressed`, `onAccent` | the main button and the text on it |
| `accentText`, `accentSoft` | what is active: a tab, an icon |
| `accentMutedSurface`, `accentMutedBorder` | the quiet main button: **Add Component** |
| `accentSecondary` | the chosen part of a switch |
| `control`, `controlHover`, `controlPressed`, `knob` | the other buttons, the sliders |
| `border`, `borderMed`, `borderSoft`, `borderFaint`, `borderStrong` | lines, from the zones to the rows |
| `selection`, `selectionInactive`, `rowHover`, `textSelection`, `focusRing` | what is selected, under the cursor, in focus |
| `success`, `warning`, `danger` | good, careful, bad |

A name it does not know is a line in the Output panel. The built-in values: `PandaUI/Core/Theme.hpp`.
