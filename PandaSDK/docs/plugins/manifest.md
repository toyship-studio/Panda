# plugin.json

The passport of a plugin. It lies at the top of its folder.

```json
{
    "manifestVersion": 1,
    "id": "io.github.yourname.sunset",
    "name": "Sunset",
    "version": "1.0.0",
    "description": "A warm dark theme with matching icons.",
    "license": "MIT",
    "engine": "^0.1.0",
    "parts": ["data"],
    "category": "themes",
    "tags": ["dark", "warm"],
    "links": { "repository": "https://github.com/yourname/panda-sunset" }
}
```

| | |
|---|---|
| `id` | `io.github.<your login>.<name>`; it never changes |
| `version` | `major.minor.patch`; a published one is never replaced, only followed |
| `engine` | for which engines: `^0.1.0`, `>=0.1.0 <0.3.0`, `*` |
| `parts` | always `["data"]` |
| `description` | one line for the card, up to 500 characters |
| `license` | an SPDX name |

May be left out: `authors`, `category`, `tags` (up to ten), `links` (`repository`, `homepage`, `issues`),
`unlisted` (`true` keeps it out of the catalog; it still installs by its id).

```
my-theme/
  plugin.json
  data/themes/*.json   data/icons/*.png
  README.md            its page on the site
  CHANGELOG.md  LICENSE
  icon.png             for the card: 256×256, up to 1 MB
  screenshots/         up to eight, 5 MB each
```

Nothing else goes in: no scripts, no libraries, no links to other folders. Up to 50 MB.
