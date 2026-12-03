// A library that defines versions: `get` at the hidden VERS_1 and the default VERS_2, and data at
// VERS_2 (versioned.map). Built by GCC with a version script.
extern "C" int puts(const char*);
extern "C" int old_get() { return 1; }
extern "C" int new_get() { puts("v2"); return 42; }
__asm__(".symver old_get, get@VERS_1");
__asm__(".symver new_get, get@@VERS_2");
extern "C" {
int data_v = 7;
}
