// Loads plugin.cpp's library, lazily as the program asks (the library binds now), and calls it.
extern "C" void* dlopen(const char*, int);
extern "C" void* dlsym(void*, const char*);
extern "C" int dlclose(void*);
int main(int argc, char** argv) {
  if (argc < 2) return 1;
  void* library = dlopen(argv[1], 1);  // RTLD_LAZY
  if (!library) return 2;
  auto entry = reinterpret_cast<int (*)(int)>(dlsym(library, "plugin_entry"));
  auto scale = static_cast<int*>(dlsym(library, "scale"));
  if (!entry || !scale || entry(7) != 42) return 3;
  *scale = 5;
  if (entry(7) != 70) return 4;
  return dlclose(library) == 0 ? 0 : 5;
}
