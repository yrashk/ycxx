// [namespace.udir]. Two paths lead to the same enum.
namespace source { typedef enum Mode { Fast, Slow } Mode; }
namespace relay { using source::Mode; }
using namespace source;
using namespace relay;
source::Mode choose(enum Mode value) { return value; }
