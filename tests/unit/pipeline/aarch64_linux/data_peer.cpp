// GCC's references to the C library's data, in a hosted link (data.cpp): COPY relocations for
// stdout, optind and environ, and their addresses in writable and read-only data.
#include <cstdio>
#include <unistd.h>
extern "C" {
FILE** writable_stdout = &stdout;
extern FILE** const readonly_stdout = &stdout;
int* writable_optind = &optind;
int (*writable_puts)(const char*) = &puts;
int peer_optind() { return optind; }
void set_peer_optind(int v) { optind = v; }
FILE* peer_stdout() { return stdout; }
char** peer_environ() { return environ; }
}
