// 8 KiB of thread-local data before tls_range_peer_after.cpp's variable.
thread_local char big[8192] = {1};
extern "C" char* bigp() { return big; }
