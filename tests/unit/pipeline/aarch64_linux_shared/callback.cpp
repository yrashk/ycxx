// A library that calls back into the executable: host() is its import.
extern "C" int host();
extern "C" int callback_entry() { return host() + 1; }
