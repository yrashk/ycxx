// #1890: <cstring> through libycxx, whose std::memset_explicit (a template, parsed where the
// header is included) is an empty GNU asm statement with an input operand and a memory clobber.
// STDOUT: ycxx
#include <cstdio>
#include <cstring>

int main() {
  char buffer[16];
  std::strcpy(buffer, "ycxx!");
  char* bang = std::strchr(buffer, '!');
  if (!bang) return 1;
  *bang = '\0';
  std::puts(buffer);
  std::memset(buffer, 0, sizeof buffer);
  return buffer[0] == 0 && std::strlen(buffer) == 0 && std::memcmp(buffer, buffer + 8, 8) == 0 ? 0 : 2;
}
