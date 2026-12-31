#pragma once
#include "fixtures.h"
#include <deque>
namespace toolbox::lighting {
enum class Op { Sync, Adjust, Switch, Mode, Pair, Retry };
enum class Delivery { Saved, Queued, Connecting, Sent, Read, Mismatch, Failed, Offline, Http, Udp };
struct Status {
    Delivery delivery = Delivery::Saved;
    State last_sent{};
    Report actual{};
    uint32_t sent_at = 0, retry_at = 0;
    uint8_t attempts = 0;
    std::string reason;
};
const char *label(Delivery);
struct Session {
    Status device[slots];
    void queue(const Library &, int slot, Op, uint8_t fields = 0);
    bool update(Library &, uint32_t now);
    void cancel(int slot = -1);
    void stop_connecting(const Library &);
    bool idle() const { return jobs.empty(); }
    bool changed = false;

  private:
    struct Command {
        int slot;
        uint32_t id;
        State snapshot;
        Op op;
        uint8_t fields;
    };
    enum class Step { Start, Connect, Write, Network };
    Step step = Step::Start;
    std::deque<Command> jobs;
    uint32_t since = 0, token = 0;
    bool ever_started = false;
};
} // namespace toolbox::lighting
