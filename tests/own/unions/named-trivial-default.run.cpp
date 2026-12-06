// [class.default.ctor]/2–3: default initialization does not call a variant constructor.
// XFAIL: gcc GCC 16 still applies the older union constructor deletion rule.
// XFAIL: clang Clang 23 still applies the older union constructor deletion rule.
struct Deleted {
    Deleted() = delete;
};

int constructions = 0;

struct Observed {
    Observed() { ++constructions; }
};

union Storage {
    int fallback;
    Deleted inactive;
};

union WatchedStorage {
    int fallback;
    Observed inactive;
};

struct Holder {
    WatchedStorage storage;
};

int main() {
    Storage direct;
    Holder holder;
    direct.fallback = 31;
    holder.storage.fallback = 11;
    return direct.fallback == 31 && holder.storage.fallback == 11 && constructions == 0 ? 0 : 1;
}
