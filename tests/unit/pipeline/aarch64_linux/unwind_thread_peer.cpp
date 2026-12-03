// GCC's side of unwind_thread.cpp: a thread runs one of its functions, which ends the thread.
#include <pthread.h>
#include <cstdio>
#include <cstring>
void quit(int x) {
  if (x) pthread_exit(nullptr);
}
int via_ctor(int);
int via_aggregate(int);
int via_cleanup(int);
extern int destroyed;
static int (*function)(int);
static void* run(void*) {
  function(1);
  return reinterpret_cast<void*>(1);
}
int main(int argc, char** argv) {
  const char* which = argc > 1 ? argv[1] : "";
  function = !std::strcmp(which, "ctor") ? via_ctor : !std::strcmp(which, "aggregate") ? via_aggregate : via_cleanup;
  pthread_t thread;
  void* result = nullptr;
  if (pthread_create(&thread, nullptr, run, nullptr) || pthread_join(thread, &result)) return 1;
  std::printf("%s %d %d\n", which, result == nullptr, destroyed);  // 1: pthread_exit ended the thread
  return 0;
}
