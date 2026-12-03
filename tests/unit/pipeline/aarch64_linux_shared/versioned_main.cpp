// The default version of `get` returns 42, the hidden one 1.
extern "C" int get();
extern "C" int data_v;
int main() { return get() + data_v - 49; }
