// Loads and unloads atexit_library.cpp's library twice: each time its object is constructed,
// then destroyed before dlclose returns.
extern "C" void* dlopen(const char*, int);
extern "C" void* dlsym(void*, const char*);
extern "C" int dlclose(void*);
extern "C" long write(int, const void*, unsigned long);
int main(int argc, char** argv) {
  if (argc < 2) return 1;
  for (int i = 0; i < 2; ++i) {
    void* library = dlopen(argv[1], 2);  // RTLD_NOW
    if (!library) return 2;
    auto touch = reinterpret_cast<int (*)()>(dlsym(library, "touch"));
    if (!touch || touch() != 1) return 3;
    if (dlclose(library) != 0) return 4;
    write(1, "closed\n", 7);
  }
  return 0;
}
