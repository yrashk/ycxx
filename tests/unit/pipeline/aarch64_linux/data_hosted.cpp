// The ycxx side of data_peer.cpp.
#include <cstdio>
#include <unistd.h>
extern "C" {
extern FILE** writable_stdout;
extern FILE** const readonly_stdout;
extern int* writable_optind;
extern int (*writable_puts)(const char*);
int peer_optind();
void set_peer_optind(int v);
FILE* peer_stdout();
char** peer_environ();
extern char** environ;
}
int main() {
  int bad = 0;
  if (writable_stdout != &stdout || *writable_stdout != stdout) bad |= 1;
  if (readonly_stdout != &stdout) bad |= 2;
  set_peer_optind(7);
  if (optind != 7 || *writable_optind != 7 || peer_optind() != 7) bad |= 4;
  optind = 9;
  if (peer_optind() != 9) bad |= 8;
  if (peer_stdout() != stdout) bad |= 16;
  if (writable_puts != &puts) bad |= 32;
  if (!environ || peer_environ() != environ) bad |= 64;
  writable_puts("data ok");
  return bad;
}
