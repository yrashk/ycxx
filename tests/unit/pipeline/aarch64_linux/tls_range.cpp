// A thread-local's offset beyond what a 12-bit TLS relocation reaches (tls_range_peer*.cpp).
extern "C" int get_after();
int main() { return get_after() == 7 ? 0 : 1; }
