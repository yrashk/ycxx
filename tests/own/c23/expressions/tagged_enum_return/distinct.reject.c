// N3096 6.2.7 and 6.7.6.3. The declaration and definition use different enum tags.
#include "api.h"
enum Mode { Paused = -31, Active = 13 };
enum Result select_mode(int);
enum Mode select_mode(int n) { //! error:11
    return Active;
}
