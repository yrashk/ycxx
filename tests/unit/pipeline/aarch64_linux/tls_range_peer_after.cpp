// Compiled with -mtls-size=12: its offset must fit in 12 bits, which here it does not.
thread_local int after = 7;
extern "C" int get_after() { return after; }
