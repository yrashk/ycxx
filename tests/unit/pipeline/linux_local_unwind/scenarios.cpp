// Local unwind cleanups (#1929, [except.ctor]/2): each scenario appends the ids of the objects
// it destroys to *log, in order. peer.cpp runs them with and without an exception.
extern "C" void raise_at(int at);
extern "C" int raise_value(int at);
extern "C" void observe(const void* object, int at);  // raise_at(at)

struct Logged {
    int* log;
    int id;
    ~Logged() noexcept { *log = *log * 10 + id; }
    bool ok() const { return true; }
};

// Only frames with landing pads have unwind information so far (#1929): every ycxx frame an
// exception crosses here destroys something.
struct Thrower {
    int base;
    void poke(int* log, int at) {
        Logged inner{log, 3};
        raise_at(base + at);
    }
};

extern "C" void two_locals(int* log) {
    Logged first{log, 1};
    Logged second{log, 2};
    raise_at(1);
}

extern "C" void nested_scopes(int* log) {
    Logged outer{log, 1};
    {
        Logged inner{log, 2};
        raise_at(2);
    }
    Logged later{log, 3};
    raise_at(3);
}

extern "C" void conditional_call(int* log, int at) {
    Logged guard{log, 1};
    if (at != 0)
        raise_at(at);
}

extern "C" void temporaries(int* log) {
    observe(&static_cast<const Logged&>(Logged{log, 1}), 4);  // the argument's temporary
    const Logged& kept = Logged{log, 2};  // extended to the end of the block
    if (Logged{log, 3}.ok() && raise_value(5))
        raise_at(6);
    (void)kept;
}

extern "C" void indirect(int* log, void (*callback)(int)) {
    Logged guard{log, 1};
    callback(7);
}

extern "C" void member(int* log) {
    Logged guard{log, 1};
    Thrower thrower{8};
    thrower.poke(log, 0);
}

inline void inline_guarded(int* log) {
    Logged inner{log, 1};
    raise_at(9);
}

extern "C" void through_inline(int* log) {
    Logged outer{log, 2};
    inline_guarded(log);
}

extern "C" void loop(int* log) {
    Logged guard{log, 1};
    for (int at = 10; at < 13; ++at) {
        Logged each{log, 2};
        raise_at(at);
    }
}

struct Range {
    int* log;
    int items[2];
    ~Range() noexcept { *log = *log * 10 + 7; }
    const int* begin() const { return items; }
    const int* end() const { return items + 2; }
};

Range make_range(int* log) { return Range{log, {20, 21}}; }

extern "C" void range_for(int* log) {
    Logged outer{log, 1};
    for (int at : make_range(log))  // the range is extended to the end of the loop
        raise_at(at);
}

struct Two {
    Logged first;
    int second;
};

extern "C" void bindings(int* log) {
    auto [first, second] = Two{{log, 2}, 22};
    raise_at(second);
}

// With a local of its own, as Thrower::poke.
Logged named(int* log, int id, int at) {
    Logged inner{log, 5};
    raise_at(at);
    return Logged{log, id};
}

// The shape of num_put<char>::do_put(..., bool) (#1938): an earlier return, then a class
// initializer selection whose arms return by value, one through a temporary of its own.
extern "C" void selection(int* log, int pick) {
    Logged outer{log, 1};
    if (pick == 0)
        return;
    const Logged chosen = pick > 0 ? named(log, 2, Logged{log, 3}.id + 20) : named(log, 4, 24);
    raise_at(25);
}
