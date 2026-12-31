extern "C" {
#include "api.h"
}

struct Record { int count; };
static Record first{13};
static Record second{17};
static int token;
static int calls;
static bool failed;

extern "C" void note(void *ctx, void *object) {
    ++calls;
    if (ctx != &token || object != &first) {
        failed = true;
        return;
    }
    static_cast<Record *>(object)->count += 3;
}

extern "C" void finish(void *ctx, void *object) {
    ++calls;
    if (ctx != &token || object != &second) {
        failed = true;
        return;
    }
    static_cast<Record *>(object)->count -= 5;
}

int main() {
    release(note, &token, &first);
    if (failed || calls != 1 || first.count != 16) return 1;
    Subscription s{29, finish, &token, &second};
    release_member(&s);
    if (failed || calls != 2 || second.count != 12 || s.tag != 29) return 2;
    s.cb = note;
    s.record = &first;
    release_member(&s);
    return failed || calls != 3 || first.count != 19 || second.count != 12;
}
