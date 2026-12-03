// An inline variable with a destructor, initialized by code in both units: once, and destroyed
// once ([basic.start.dynamic], [basic.start.term]). Linux waits on #400 for the destruction.
#include <string>

int made();
std::string make();
inline std::string text = make();
const void* peer_text();
