#include "extern-template.hpp"

struct Payload { static constexpr int answer = 42; };
template int read<Payload>(const Payload*);
