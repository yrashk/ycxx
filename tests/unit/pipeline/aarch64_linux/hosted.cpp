// A hosted program: glibc starts it and runs its atexit handlers, and it calls the C library,
// which calls back into it.
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" char** environ;

// The C library's callbacks have C language linkage ([dcl.link]).
extern "C" int compare(const void* a, const void* b) { return *static_cast<const int*>(a) - *static_cast<const int*>(b); }
extern "C" void goodbye() { std::puts("goodbye"); }

int main(int argc, char** argv) {
  if (argc < 1 || std::strlen(argv[0]) == 0 || !environ) return 1;
  int values[] = {5, 3, 9, 1, 7};
  std::qsort(values, 5, sizeof(int), compare);
  if (values[0] != 1 || values[4] != 9) return 2;
  char* copy = static_cast<char*>(std::malloc(16));
  std::snprintf(copy, 16, "%d-%s", 42, "ok");
  if (std::strcmp(copy, "42-ok") != 0) return 3;
  std::free(copy);
  std::atexit(goodbye);
  std::printf("hello %d\n", values[2]);
  return 0;
}
