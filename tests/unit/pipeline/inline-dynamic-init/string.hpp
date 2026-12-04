// An inline variable with a destructor, initialized by code in both units: once, and destroyed
// once ([basic.start.dynamic], [basic.start.term]).
#include <string>

int made();
std::string make();
inline std::string text = make();
const void* peer_text();
