// GCC's catch (...) is outside a ycxx noexcept frame: the exception reaches that frame first
// and terminates ([except.spec]/5).
int peer_catch_guarded(int);
int main() { return peer_catch_guarded(1); }
