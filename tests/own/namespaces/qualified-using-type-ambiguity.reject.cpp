// [namespace.qual]/1,4: declarations from distinct searches can make a name ambiguous.
namespace Values {
    int object;
    int number;
    int call();
}

namespace Types {
    struct object {};
    enum class number : int {};
    struct call {};
}

namespace Combined {
    using namespace Values;
    using namespace Types;
}

namespace Indirect {
    using namespace Types;
}

namespace Reversed {
    using namespace Indirect;
    using namespace Values;
}

int initialized = Combined::object; //! error
int read_number() { return Reversed::number; } //! error
int call_function() { return Combined::call(); } //! error

namespace Origin { struct imported {}; }
namespace TypePath { using Origin::imported; }
namespace Origin { int imported; }

namespace Imported {
    using namespace Origin;
    using namespace TypePath;
}

// The declarations originate in Origin and are found by two distinct searches.
int read_imported = Imported::imported; //! error
