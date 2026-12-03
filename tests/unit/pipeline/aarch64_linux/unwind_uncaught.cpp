// An exception no handler takes calls std::terminate ([except.terminate]), which aborts.
int thrower(int);
int main() { return thrower(1); }
