# Audio

`Modules/Audio` on the vendored miniaudio, with `stb_vorbis` for Vorbis. The core knows nothing of sound.
For users: `PandaSDK/docs/guide/sound.md`.

## Decisions

- **miniaudio is the device, the decoders and the mixing; the rules are ours**: the voices and who gives
  way, the buses, the cache of clips, the listener. Its header is included by the mixer and the reader of
  clips only, so it can be replaced without a change of a contract. Set aside: a layer of devices of our
  own (thousands of lines before the first sound), SoLoud, OpenAL Soft (LGPL), FMOD and Wwise.
- **The mixer belongs to the application, voices to a world.** `AudioEngine` is an application system
  (`Extensions::appSystems`): the editor has two worlds and a game changes them.
- **The data of a clip is a shared buffer that never changes.** A clip read again gives a new one, and a
  playing voice keeps the old.
- **Buses have names**: `master`, `music`, `sfx`, `ui`. An unknown name plays on `sfx`.
- **A clip shorter than 10 seconds is decoded once** and shared by its voices; a longer one is decoded
  while it plays. This is a rule and no setting of a clip.
- Everything is for the main thread. No code of ours runs on the thread of the device: the end of a sound is
  asked for once a frame.

## Voices

- 64 voices. A new one takes the place of the oldest that does not loop; when all loop, it does not play.
- `VoiceHandle` is weak: a call on a voice that is over does nothing.
- A stop fades for 20 ms, against clicks.
- Without a device (a CI runner) the null backend keeps the clock, so voices still end.

## In a world

- `AudioSourceComponent` is the truth and its voice follows: at the end of a frame what differs is applied.
  So an edit in the inspector, an undo and a script reach the voice the same way.
- The system runs after the scripts: it hears from where they moved the camera. `AudioListenerComponent` is
  the ear, or the main camera without one.
- **The world holds the short clips its scripts played.** An asset nobody refers to is freed, and every
  shot of a gun would read its file again.

A script has two ways, and takes the one that fits:

- a clip in a field (`AudioClipHandle`), played by `AudioAPI::play`: steps, hits, music. The voice is the
  script's to drive and ends with the world;
- a source on an entity (`AudioSourceComponentAPI`): a sound that stands somewhere and moves.

A crossfade of music is two voices and a script.

## Ahead

- Music that survives a change of worlds.
- Settings per clip: a kind of file of a module has no typed settings yet.
- A waveform in the tab of a clip.
- The audio session of iOS, pause and return.
- Buses and the number of voices as settings of a project.
- Effects: a low-pass behind walls, reverb of rooms.
- Android.
