#include "string.hpp"

static int count = 0;
std::string make() {
  ++count;
  return std::string(40, 'x');  // longer than a short string
}
int made() { return count; }

int main() { return made() == 1 && text.size() == 40 && text[39] == 'x' && peer_text() == &text ? 0 : 1; }
