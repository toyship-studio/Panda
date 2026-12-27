# A plugin

A plugin gives the editor your colors and your icons. It is one folder of files, with no code in it.

```json
// data/themes/sunset.json
{
    "name": "Sunset",
    "base": "dark",
    "colors": {
        "accent": "#F9A445",
        "windowBackground": "#161311",
        "surface": "#201B18"
    }
}
```

1. Take the [template](https://github.com/toyship-studio/panda-plugin-template): **Use this template**, then
   `node tools/init.mjs`. It asks a few questions and writes the rest.
2. In the editor: **Window → Plugins → Install Dev Plugin**, and pick the folder.
3. Change a file, press **Reload** on the card. The whole editor changes at once.

What can be in it: [a theme](themes.md), [icons](icons.md), or both. Its passport: [`plugin.json`](manifest.md).
Ready? [Publish it](publish.md).

A plugin is yours, not of a project, and never gets into a game.
