# Network

Four ways out of the machine. The kind of your game says which.

| For | Take |
|---|---|
| a leaderboard, a login, a file | **HTTP** |
| a lobby, a chat, a game of turns | **TCP** |
| a race, a fight: who is where, many times a second | **UDP** |
| friends in one room | **Local network** |

```cpp
Net::Http::get("https://example.com/scores", [this](Net::Response &&answer) {
    if (answer.ok()) { show(answer.bodyText()); }
});
```

Nothing waits for the network: the answer comes later, between two frames, and may touch the world.

[The four of them, in code](../reference/net.md).
