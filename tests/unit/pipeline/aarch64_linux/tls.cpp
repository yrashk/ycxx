// The thread pointer offsets of tls_peer.cpp's variables, which GCC's link of the same objects
// prints too. Without libycxx's headers, so that GCC links the object without libycxx.
extern "C" int printf(const char*, ...);
extern "C" int peer_tls_check();
extern "C" void* peer_tls_address(int which);
extern "C" unsigned long thread_pointer();
int main() {
  const int bad = peer_tls_check();
  const unsigned long tp = thread_pointer();
  printf("%d %ld %ld %ld\n", bad, static_cast<long>(reinterpret_cast<unsigned long>(peer_tls_address(0)) - tp),
              static_cast<long>(reinterpret_cast<unsigned long>(peer_tls_address(1)) - tp),
              static_cast<long>(reinterpret_cast<unsigned long>(peer_tls_address(2)) - tp));
  return bad;
}
