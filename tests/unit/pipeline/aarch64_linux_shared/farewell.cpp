// Built by GCC: a library with a .fini_array function and no imports, for an explicit dynamic
// link. It writes with the system call itself (Linux AArch64: write is 64).
static void say(const char* text, long size) {
  register long number asm("x8") = 64;
  register long fd asm("x0") = 1;
  register const char* data asm("x1") = text;
  register long length asm("x2") = size;
  asm volatile("svc 0" : "+r"(fd) : "r"(number), "r"(data), "r"(length) : "memory");
}
[[gnu::destructor]] static void farewell() { say("farewell\n", 9); }
extern "C" int farewell_value() { return 7; }
