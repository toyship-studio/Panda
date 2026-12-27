# A build that checks itself

A built game can play some frames and leave: for a script, for CI, for an agent.

```sh
PANDA_CHECK_FRAMES=120 MyGame.app/Contents/MacOS/MyGame; echo $?
```

| Exit code | |
|---|---|
| 0 | it ran |
| 2 | its data did not load |
| 3 | it did not leave in time |

| Variable | |
|---|---|
| `PANDA_CHECK_FRAMES` | how many frames to play |
| `PANDA_CHECK_SHOT` | a file for the picture of the last one (raw RGBA after a small header) |
| `PANDA_CHECK_TIMEOUT` | seconds, 60 by default |

It takes no keyboard from you and does not touch your saves: it plays with an empty folder of its own.
