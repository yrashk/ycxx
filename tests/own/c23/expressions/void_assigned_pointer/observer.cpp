extern "C" {
#include "api.h"
}

static Parcel parcels[] = {{14}, {37}};
static int fetches;
static int releases;
static int inspections;
static bool failed;

extern "C" Parcel *fetch(int index) {
    ++fetches;
    if (index == 0 || index == 1)
        return &parcels[index];
    if (index != -1)
        failed = true;
    return nullptr;
}

extern "C" void release(void *item) {
    ++releases;
    if (releases == 1) {
        if (fetches != 1 || item != &parcels[1]) {
            failed = true;
            return;
        }
        static_cast<Parcel *>(item)->code = 83;
    } else if (fetches != 3 || item != nullptr) {
        failed = true;
    }
}

extern "C" void inspect(const void *item) {
    ++inspections;
    if (fetches != 2 || item != &parcels[0])
        failed = true;
}

int main() {
    send(1);
    if (failed || releases != 1 || fetches != 1 || parcels[1].code != 83)
        return 1;
    preview(0);
    if (failed || inspections != 1 || fetches != 2 || parcels[0].code != 14)
        return 2;
    send(-1);
    return failed || fetches != 3 || inspections != 1 || releases != 2;
}
