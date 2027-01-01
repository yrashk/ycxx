// [namespace.udir]. Type-only lookup finds two distinct enums.
namespace encoder { typedef enum Mode { Fast } Mode; }
namespace decoder { typedef enum Mode { Slow } Mode; }
using namespace encoder;
using namespace decoder;
namespace panel {
int Mode;
enum Mode read_mode(); //! error
}
