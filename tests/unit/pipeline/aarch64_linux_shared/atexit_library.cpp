// Built by GCC without exceptions: a namespace-scope object whose destructor the runtime registers
// with __cxa_atexit under the library's __dso_handle, so it runs when the library is unloaded.
extern "C" long write(int, const void*, unsigned long);
struct Noisy {
  Noisy() { write(1, "ctor\n", 5); }
  ~Noisy() { write(1, "dtor\n", 5); }
};
Noisy noisy;
extern "C" int touch() { return 1; }
