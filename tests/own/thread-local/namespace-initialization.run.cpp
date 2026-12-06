// [basic.stc.thread], [basic.start.static]. Namespace-scope TLS has an
// initialized and a zero-initialized object, both writable in this thread.
thread_local int initialized = 42;
thread_local int zeroed;

int main() {
  if (initialized != 42 || zeroed != 0) return 1;
  initialized -= 2;
  zeroed += 2;
  return initialized != 40 || zeroed != 2;
}
