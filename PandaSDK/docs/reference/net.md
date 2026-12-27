# Network

`#include <Bamboo/Net.hpp>`, everything in `Bamboo::Net`.

| | For |
|---|---|
| **HTTP** `Http` | a question and an answer: a login, a leaderboard, a file |
| **TCP** `TcpConnection`, `TcpServer` | a conversation where nothing is lost: a chat, a lobby, turns |
| **UDP** `UdpSocket` | many small messages where a lost one does not matter: positions |
| **Local network** `LocalAdvertisement`, `LocalBrowser` | finding a game next door |

- A call returns at once. Its answer comes on the main thread, before `update`: you may touch the world.
- A connection, a server or a socket lives while you hold its handle: keep it in the script.

## HTTP

```cpp
Bamboo::Net::Http::get("https://example.com/api/scores", [this](Bamboo::Net::Response &&r) {
    if (!r.ok()) { LOG_INFO("scores: %s, status %d", Bamboo::Net::errorName(r.error), r.status); return; }
    parseScores(r.bodyText());
});
```

| | |
|---|---|
| `Http::post(url, body, contentType, done)` | send |
| `Http::download(url, path, done, progress)` | a file; it takes its name when it is complete |
| `Http::send(request, …)` | everything else: `method`, `headers`, `uploadFile`, `timeouts` (15 s to connect, 30 s of silence), `maxBodyBytes` (16 MB), `resume`, `expectedSha256`, `allowInsecure` |
| `RequestHandle::cancel()` | the answer never comes |
| `Http::setUserAgent("MyGame/1.0")` | names the game, before the first request |

- `r.ok()` means no error and a status of 2xx. A 404 is not an error: `error == None`, `status == 404`.
- Only `https://`, and `http://` to localhost.
- Linux needs the system `libcurl4`.

## TCP

```cpp
m_connection = Bamboo::Net::TcpConnection::connect("game.example.com", 7777, {
    .connected = [this] { m_connection.send("hello\n"); },
    .received = [this](std::vector<uint8_t> &&bytes) { read(bytes); },
    .closed = [](Bamboo::Net::Error error) { LOG_INFO("closed: %s", Bamboo::Net::errorName(error)); },
});
```

```cpp
m_server = Bamboo::Net::TcpServer::listen(7777, {
    .connected = [](Bamboo::Net::TcpConnection client) { client.send("welcome\n"); },
    .received = [this](Bamboo::Net::TcpConnection client, std::vector<uint8_t> &&bytes) { read(client, bytes); },
    .disconnected = [](Bamboo::Net::TcpConnection client, Bamboo::Net::Error) { forget(client.id()); },
}, &error);
```

- **A stream has no messages.** One `send` may arrive in pieces, two may arrive as one: put a length or a
  line break into your protocol.
- `closed` comes once; `None` means the other side ended it. After your own `close()` nothing comes.
- More than 4 MB waiting to be sent closes the connection (`TooLarge`).
- `server.clients()` are the connections alive, `server.port()` the port (`listen(0, …)` takes a free one).

## UDP

```cpp
m_socket = Bamboo::Net::UdpSocket::open(7777, [this](Bamboo::Net::Datagram &&d) { read(d.from, d.bytes); });
m_socket.sendTo(*Bamboo::Net::Address::parse("192.168.1.20:7777"), bytes);
```

- Keep a message under 1200 bytes and repeat what matters: a lost one is normal.
- A host name is resolved first: `Bamboo::Net::resolve(host, port, done)`.
- `open(port, received, true)` and `broadcast(port, bytes)` reach the local network.

## Local network

```cpp
m_announcement = Bamboo::Net::LocalAdvertisement::start("_mygame._tcp", "Bunny's island", m_server.port(), myId);

m_browser = Bamboo::Net::LocalBrowser::start("_mygame._tcp",
    [this](const std::vector<Bamboo::Net::LocalService> &found) { show(found); }); // name, id, host, port
```

- The type is `_<game>._tcp`, at most 15 letters, digits and hyphens.
- You see your own announcement too: compare `id`.
- **macOS and iOS ask the player once.** Add `NSBonjourServices` (an array with the type) and
  `NSLocalNetworkUsageDescription` (the sentence of the question) to `Export/native/IOS/Info.plist` and
  `Export/native/OSX/Info.plist`. Until the player agrees nobody hears anything, without an error.

## Errors

`None` `HostNotFound` `ConnectionRefused` (nothing listens) `ConnectionFailed` (it broke) `Timeout`
`AddressInUse` (the port is taken) `InvalidAddress` `Unavailable` `TooLarge`; HTTP adds `InvalidUrl`
`InsecureUrl` `TlsFailed` `IntegrityFailed` `FileError` `Protocol` `Offline`.

Not there: WebSocket, TLS on sockets, replication and lobbies on the internet.
