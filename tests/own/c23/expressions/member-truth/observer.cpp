extern "C" {
#define stream_reset cxx_stream_reset
#define pending_state cxx_pending_state
#include "guards.h"
#undef stream_reset
#undef pending_state

int stream_reset(const StreamState *);
int pending_state(const StreamState *);
}

struct PendingState {
    int value;
};

static int calls;

extern "C" int observed_hook(int input)
{
    ++calls;
    return input;
}

int main()
{
    int value = 61;
    const PendingState pending{83};
    const StreamState neither{1, nullptr, nullptr, nullptr};
    const StreamState state_only{2, &value, nullptr, nullptr};
    const StreamState hook_only{3, nullptr, &pending, observed_hook};
    const StreamState ready{4, &value, &pending, observed_hook};
    int (*const reset_guards[])(const StreamState *) = {stream_reset, cxx_stream_reset};
    for (const auto guard : reset_guards) {
        if (guard(nullptr) != -17 || guard(&neither) != -17 || guard(&state_only) != -17 ||
            guard(&hook_only) != -17 || guard(&ready) != 29)
            return 1;
    }
    int (*const pending_guards[])(const StreamState *) = {pending_state, cxx_pending_state};
    for (const auto guard : pending_guards) {
        if (guard(&neither) != 43 || guard(&state_only) != 43 || guard(&hook_only) != -5 || guard(&ready) != -5)
            return 2;
    }
    return calls != 0;
}
