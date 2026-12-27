#pragma once

namespace PandaUI {
class Context;
}

namespace Panda {

class FileDocuments;

// When the unsaved edits are copied aside (FileDocuments::backUp), and the question about the
// copies a crashed session left behind.
//
// A copy is a serialization of each changed world on this thread (a world cannot be read elsewhere
// while it is edited), and its cost grows with the world: 20 000 entities take 1.8 s in a debug
// build. So it waits for a pause of the input — never falling into a gesture — and what the last
// copy cost decides how long: at least ten seconds apart and at most a hundredth of the time, the
// pause three times as long as the copy. A cheap one (under 50 ms, a frame or three) comes within
// a minute even to a user who never pauses; an expensive one waits for the pause however long.
// Nothing is written when nothing changed. Play and a script build loaded make a copy at once,
// whatever it costs: the game code runs in this process, and a crash of it takes the editor along.
class BackupSchedule final {
public:
    explicit BackupSchedule(FileDocuments &documents);

    void projectOpened(); // what its last session left behind is offered once the project shows
    void inputHappened(); // the pause begins again

    // Once a frame while a project is open; the question is asked in the window of `ui`.
    void update(double deltaTime, PandaUI::Context &ui);

private:
    void offerLeftBackups(PandaUI::Context &ui);
    bool isTime() const;

    FileDocuments &m_documents;
    double m_pause = 0.0;   // seconds since the last input of the user
    double m_wait = 0.0;    // seconds since the last copy
    double m_cost = 0.0;    // seconds the last copy that wrote something took
    bool m_offered = false; // the question about the open project was asked
};

} // namespace Panda
