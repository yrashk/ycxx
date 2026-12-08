#include "shared-primary-peer.h"

Right::Right() : right(first() + 56) {}
int Right::second() { return right; }

Diamond* make_diamond() { return new Diamond; }
void destroy_diamond(Diamond* object) { delete object; }
int peer_calls(Root& root) { return 100 * root.first() + root.second(); }
