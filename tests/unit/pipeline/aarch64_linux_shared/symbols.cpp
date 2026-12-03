// Opens the library its first argument names, finds each name the others give, closes it, and
// does it all again.
extern "C" void* dlopen(const char*, int);
extern "C" void* dlsym(void*, const char*);
extern "C" int dlclose(void*);
int main(int argc, char** argv) {
  if (argc < 3) return 1;
  for (int round = 0; round < 2; ++round) {
    void* library = dlopen(argv[1], 2);  // RTLD_NOW
    if (!library) return 2;
    for (int i = 2; i < argc; ++i)
      if (!dlsym(library, argv[i])) return 10 + i;
    if (dlclose(library) != 0) return 3;
  }
  return 0;
}
