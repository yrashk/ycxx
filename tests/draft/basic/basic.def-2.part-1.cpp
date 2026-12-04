#include <string>

struct C {
  std::string s;                // std::string is the standard library class
};

int main() {
  C a;
  C b = a;
  b = a;
}
