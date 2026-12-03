// A library a program loads with dlopen: its call to twice() goes through its PLT.
int scale = 3;
int twice(int v) { return 2 * v; }
extern "C" int plugin_entry(int v) { return twice(v) * scale; }
