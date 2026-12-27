# Publish a plugin

Once by hand, then by a tag.

1. Sign in on [pandaengine.dev](https://pandaengine.dev) and link your GitHub in the profile. The ids
   `io.github.<your login>.*` are yours now.
2. Pack and check it: `node tools/validate-plugin.mjs . --zip plugin.zip`
3. **Account → Publish**: drop the archive. In a minute it is in every editor.

**By a tag.** Make a token in **Account → Tokens** and put it into the secrets of the repository as
`PANDA_PUBLISH_TOKEN`. From then on:

```sh
git tag v1.1.0 && git push --tags
```

**A new version**: raise `version`, add a line to `CHANGELOG.md`. The editors take it by themselves.

**A broken one**: **Account → My plugins → Yank**. Nobody gets it any more; who has it keeps it.

Without the tools it is one request:

```sh
curl -F archive=@plugin.zip -H "Authorization: Bearer pnd_…" https://pandaengine.dev/api/v1/packages
```
