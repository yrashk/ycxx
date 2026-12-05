// Exceptional obligations (#1932): what an exception must undo besides complete locals and
// temporaries. Each scenario appends the ids of the objects it destroys to *log, in order, and
// obligations_peer.cpp appends 8 when its operator delete releases storage.
extern "C" void raise_at(int at);
extern "C" int raise_value(int at);
// Lets the address escape, so that the peer compiler keeps the allocation ([expr.new]/14).
extern "C" void keep(const void* object);

struct Logged {
    int* log;
    int id;
    ~Logged() noexcept { *log = *log * 10 + id; }
};

// An aggregate's completed elements ([dcl.init.aggr], [except.ctor]/3).
struct Trio {
    Logged a;
    Logged b;
    int c;
};

extern "C" void aggregate(int* log) {
    Logged outer{log, 1};
    Trio trio{{log, 2}, {log, 3}, raise_value(1)};
    raise_at(2);
}

// A base element, and an array's elements.
struct Base {
    Logged n;
};
struct Derived : Base {
    Logged m;
    int v;
};

extern "C" void aggregate_base(int* log) {
    Logged outer{log, 1};
    Derived derived{{{log, 2}}, {log, 3}, raise_value(3)};
    Logged row[3] = {{log, 4}, {log, 5}, {log, raise_value(4) + 5}};
}

// A constructor's initialized base and members, when a later member's initializer or the body
// throws ([except.ctor]/3).
struct Built : Base {
    Logged m;
    Logged k;
    Built(int* log, int at) : Base{{log, 2}}, m{log, 3}, k{log, raise_value(at) + 3} { raise_at(at + 1); }
};

extern "C" void constructed(int* log) {
    Logged outer{log, 1};
    Built built(log, 5);
}

// A delegating constructor's object, once the target constructor returns ([except.ctor]/4).
struct Delegate {
    Logged m;
    Delegate(int* log, int id) : m{log, id} { raise_at(7); }
    Delegate(int* log) : Delegate(log, 2) {
        Logged local{log, 3};
        raise_at(8);
    }
    ~Delegate() noexcept { *m.log = *m.log * 10 + 9; }
};

extern "C" void delegated(int* log) {
    Logged outer{log, 1};
    Delegate delegate(log);
}

// A new-expression's storage, when the constructor throws ([expr.new]/28).
struct Heap {
    Logged m;
    Heap(int* log) : m{log, 2} { raise_at(9); }
};

extern "C" void allocated(int* log) {
    Logged outer{log, 1};
    Heap* heap = new Heap(log);
    keep(heap);
    raise_at(10);
    delete heap;
}

// A placement new-expression's storage, when a constructor or a scalar initializer throws: the
// matching placement function receives the storage and the same placement arguments
// ([expr.new]/28, #1135). It appends 6 plus the slot, or 9 if an argument differs.
struct Pool {
    alignas(16) unsigned char storage[32];
};
void* operator new(decltype(sizeof 0), Pool& pool, int* log, int slot) {
    (void)log;
    return pool.storage + 16 * slot;
}
void operator delete(void* storage, Pool& pool, int* log, int slot) noexcept {
    *log = *log * 10 + (storage == pool.storage + 16 * slot ? 6 + slot : 9);
}
struct Placed {
    Logged m;
    Placed(int* log) : m{log, 2} { raise_at(13); }
};

extern "C" void placed(int* log) {
    Logged outer{log, 1};
    Pool pool;
    Placed* object = new (pool, log, 1) Placed(log);
    keep(object);
    int* value = new (pool, log, 0) int(raise_value(14) + 2);
    *log = *log * 10 + *value;
    object->~Placed();
}

// A static local whose initializer throws is not initialized; the next pass tries again
// ([stmt.dcl]/3).
extern "C" int guarded(int* log, int at) {
    Logged outer{log, 1};
    static int value = raise_value(at) + 4;
    *log = *log * 10 + value;
    return value;
}

// A closure's completed captures ([expr.prim.lambda.capture]/15, [except.ctor]/3).
struct Copied {
    int* log;
    int id;
    Copied(int* l, int i) : log(l), id(i) {}
    Copied(const Copied& other) : log(other.log), id(other.id + 1) {
        Logged copying{log, 8};
        raise_at(id);
    }
    ~Copied() noexcept { *log = *log * 10 + id; }
};

extern "C" void captured(int* log) {
    Copied a{log, 2}, b{log, 4};
    auto both = [a, b] { return a.id + b.id; };
    raise_value(both());
}

// A destructor that may throw: its members are destroyed after its body either way
// ([class.dtor]/13), and the delete-expression releases the storage either way ([expr.delete]/7).
struct Owner {
    Logged m;
    Logged n;
    int* log;
    ~Owner() noexcept(false) {
        Logged inner{log, 4};
        raise_at(11);
    }
};

extern "C" void owned(int* log) {
    Logged outer{log, 1};
    Owner* owner = new Owner{{log, 2}, {log, 3}, log};
    keep(owner);
    delete owner;
}
