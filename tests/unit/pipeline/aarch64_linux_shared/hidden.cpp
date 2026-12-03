// `get` with only a hidden version: nothing links to it by name (hidden.map).
extern "C" int old_get() { return 1; }
__asm__(".symver old_get, get@VERS_1");
