#pragma once
// Receive a game update from another console nearby, through the system's
// own "Match Version With Local Users" flow. This console hosts a room; the
// other console joins it from the game's Software Update menu, and NS on this
// console receives, verifies and installs the update.
//
// The room is Local Update Tool's (source/share/vendor). It runs on its own
// thread here; the UI reads snapshots.

#include <switch.h>

#include <string>

namespace hut::share {

enum class Phase
{
    Closed,
    Opening,
    Waiting,     // room open, no console joined yet
    Joining,
    Ready,       // donor joined: receive can start
    Preparing,
    Receiving,
    Installing,
    Finishing,
    Done,
    Failed,
};

struct Snapshot
{
    Phase phase = Phase::Closed;
    std::string message;
    std::string localName;
    std::string peerName;
    bool peerJoined = false;
    u64 received    = 0;
    u64 total       = 0;
    Result result   = 0;
};

/// Opens a room for `application_id`. Returns false if one is already open.
bool open(u64 application_id);
/// Starts receiving once a donor has joined (Phase::Ready).
void receive();
/// Closes the room (cancels a receive that has not been committed).
void close();
Snapshot snapshot();
const char* phaseName(Phase phase);

} // namespace hut::share
