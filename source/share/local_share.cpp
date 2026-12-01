#include "share/local_share.hpp"

#include "core/hen.hpp"
#include "core/log.hpp"
#include "core/util.hpp"

#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>

extern "C" {
#include "game_room.h"
}

namespace hut::share {

namespace {

std::mutex s_mutex;
Snapshot s_snapshot;
std::thread s_thread;
std::atomic<bool> s_stop {false};
std::atomic<bool> s_receive {false};

Phase toPhase(LabGameRoomPhase phase)
{
    switch (phase) {
        case LabGameRoom_Waiting: return Phase::Waiting;
        case LabGameRoom_Joining: return Phase::Joining;
        case LabGameRoom_Ready: return Phase::Ready;
        case LabGameRoom_Preparing:
        case LabGameRoom_WaitingSender: return Phase::Preparing;
        case LabGameRoom_Receiving: return Phase::Receiving;
        case LabGameRoom_Committing: return Phase::Installing;
        case LabGameRoom_Finishing: return Phase::Finishing;
        case LabGameRoom_Done: return Phase::Done;
        case LabGameRoom_Failed: return Phase::Failed;
    }
    return Phase::Failed;
}

std::string consoleNickname()
{
    std::string name = "Switch 2";
    if (R_SUCCEEDED(setsysInitialize())) {
        SetSysDeviceNickName nickname {};
        if (R_SUCCEEDED(setsysGetDeviceNickname(&nickname))) {
            std::string text(nickname.nickname, strnlen(nickname.nickname, sizeof(nickname.nickname)));
            if (text.find_first_not_of(' ') != std::string::npos)
                name = text;
        }
        setsysExit();
    }
    return name;
}

void publish(const LabGameRoomStatus& status)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_snapshot.phase      = status.open ? toPhase(status.phase) : Phase::Closed;
    s_snapshot.message    = status.message;
    s_snapshot.localName  = status.local_name;
    s_snapshot.peerName   = status.peer_name;
    s_snapshot.peerJoined = status.peer_joined;
    s_snapshot.received   = status.received;
    s_snapshot.total      = status.total;
}

void run(u64 application_id)
{
    Service* sm = hen::serviceManagerProxy();
    if (!sm) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase   = Phase::Failed;
        s_snapshot.message = "kaiHEN's service proxy is unavailable. Update kaiHEN.";
        return;
    }
    const std::string nickname = consoleNickname();
    Result rc = labGameRoomOpen(sm, application_id, nickname.c_str());
    log::result("Open local update room", rc);
    if (R_FAILED(rc)) {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot.phase   = Phase::Failed;
        s_snapshot.result  = rc;
        s_snapshot.message = "Couldn't open the room (" + formatResult(rc) + "). See the log.";
        return;
    }
    while (!s_stop.load()) {
        if (s_receive.exchange(false))
            labGameRoomStart();
        labGameRoomPoll();
        publish(*labGameRoomGetStatus());
        svcSleepThread(16'000'000);
    }
    labGameRoomClose();
    LabGameRoomStatus closed = *labGameRoomGetStatus();
    publish(closed);
}

} // namespace

bool open(u64 application_id)
{
    if (s_thread.joinable()) {
        Phase phase = snapshot().phase;
        if (phase != Phase::Failed && phase != Phase::Closed)
            return false;
        close();
    }
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_snapshot         = Snapshot {};
        s_snapshot.phase   = Phase::Opening;
        s_snapshot.message = "Opening room...";
    }
    s_stop    = false;
    s_receive = false;
    s_thread  = std::thread(run, application_id);
    return true;
}

void receive() { s_receive = true; }

void close()
{
    s_stop = true;
    if (s_thread.joinable())
        s_thread.join();
    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_snapshot.phase != Phase::Done && s_snapshot.phase != Phase::Failed)
        s_snapshot.phase = Phase::Closed;
}

Snapshot snapshot()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_snapshot;
}

const char* phaseName(Phase phase)
{
    switch (phase) {
        case Phase::Closed: return "Closed";
        case Phase::Opening: return "Opening room";
        case Phase::Waiting: return "Waiting for a console";
        case Phase::Joining: return "Console joining";
        case Phase::Ready: return "Ready to receive";
        case Phase::Preparing: return "Preparing";
        case Phase::Receiving: return "Receiving";
        case Phase::Installing: return "Installing";
        case Phase::Finishing: return "Finishing";
        case Phase::Done: return "Done";
        case Phase::Failed: return "Failed";
    }
    return "";
}

} // namespace hut::share
