// A program that defines `__cxa_atexit` keeps its own: the startup then supplies only
// `__dso_handle` and runs no registrations, so the destructor recorded here never runs.
extern "C" void* __dso_handle;  // as GCC declares it
struct Noted {
  ~Noted() { __builtin_trap(); }
};
Noted noted;
int calls = 0;
void* object = nullptr;
void* handle = nullptr;
extern "C" int __cxa_atexit(void (*)(void*), void* p, void* d) {
  ++calls;
  object = p;
  handle = d;
  return 0;
}
int main() { return calls == 1 && object == &noted && handle == &__dso_handle ? 7 : 1; }
