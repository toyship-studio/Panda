# Networking

One layer in Fern for the editor and for games: HTTP, sockets, and services of the local network. Code:
`Fern/include/Fern/Net`, `Fern/src/Net`; for scripts `Bamboo/Net.hpp`. For users:
`PandaSDK/docs/reference/net.md`. The netcode of a game (reliable UDP, replication, lobbies) is not here:
it becomes a module on the sockets when a game needs it.

## Decisions

- **The network stack of the system, no TLS of our own.** The roots, the proxies and HTTP/2 are the
  system's and stay fresh with it. A list of roots inside a program grows old.

  | | HTTP | Sockets |
  |---|---|---|
  | macOS, iOS | NSURLSession | BSD |
  | Windows | WinHTTP | Winsock 2 |
  | Linux | the libcurl of the system | BSD |

- **A part of Fern, not a library of its own.** The dependency a separate one would save is small.
- **Nothing calls user code from a thread of the network.** A stack posts to a PandaAsync scheduler
  (`Scheduler::post`), and the answer runs on the main thread. A canceled request never calls back; a
  failed one does, with its error.
- **One client per owner, none global.** The editor has one, a script bundle its own, so an unloaded bundle
  takes only its requests with it. The engine core has none: a game uses the network when its scripts ask.
- **Secure by default.** Plain `http://` needs `allowInsecure`, except to the machine itself. Nothing
  switches the check of certificates off. A redirect from HTTPS to HTTP fails.
- No cache and no cookies: an update manifest is never stale.
- One smoke test, `FernNetSmoke`, with a server inside it and no internet.

## HTTP

- A download goes to `<path>.part` and gets its name when the size and the hash are right. A broken one
  goes on with `Range` and `If-Range`; a server that answers 200 starts it again.
- `send` only queues. A thread of the client opens files and keeps the total timeout, so every system
  behaves alike. The destructor waits until the stack has let go of every request.

## Sockets

- They never block and own no thread: the owner polls them once a frame.
- **The end of a stream is taken last**, when nothing is left to read or to send. So a peer that closes its
  half after a request still gets the answer.
- A queue over 4 MB closes the stream: its peer does not read.
- **No socket is inherited by a started program.** Otherwise a game started by the editor held the port of
  an editor that was gone.
- One dual-stack socket serves IPv4 and IPv6. There is no TLS on raw sockets.

## Services of the local network

`LocalServiceAdvertiser` and `LocalServiceBrowser` find a game next door: Bonjour on Apple systems, a
broadcast on port 47888 elsewhere, with one advertiser per machine. On iOS a broadcast of an application
needs an entitlement from Apple, so it is not done over UDP there; the game lists its types under
`NSBonjourServices`.

## In scripts

`Bamboo::Net` is a thin layer over the same types. It runs on the hooks of `Bamboo::Async` in
`OuterScriptHook`: the sockets are pumped before the `update` of the scripts, Stop closes everything
without a callback. An object lives while a handle to it exists.

## Open items

- WebSocket on the stacks of the systems. The libcurl of Ubuntu 22.04 is too old for it.
- The state of the network: offline, metered. The updater would wait instead of failing.
- Android.
