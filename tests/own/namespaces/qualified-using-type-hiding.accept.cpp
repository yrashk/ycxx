// [basic.lookup.general]/3,4 and [namespace.qual]/1,4: hiding applies within one search.
namespace Source { struct imported {}; }

namespace Local {
    struct object {};
    constexpr int object = 3;
    enum class number : int {};
    constexpr int number = 4;
    struct call {};
    constexpr int call() { return 5; }
    using Source::imported;
    constexpr int imported = 6;
}

namespace Imported {
    using namespace Local;
}

static_assert(Imported::object == 3);
static_assert(Imported::number == 4);
static_assert(Imported::call() == 5);
static_assert(Imported::imported == 6);
struct Imported::imported found_type;

namespace Types {
    struct marker {};
}

namespace Values {
    int marker;
}

namespace Combined {
    using namespace Types;
    using namespace Values;
}

struct Combined::marker witness;

namespace Direct {
    using namespace Combined;
    constexpr int marker = 7;
}

static_assert(Direct::marker == 7);
