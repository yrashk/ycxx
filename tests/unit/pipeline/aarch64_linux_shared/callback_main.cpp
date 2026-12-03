extern "C" int callback_entry();
extern "C" int host() { return 41; }
int main() { return callback_entry(); }
