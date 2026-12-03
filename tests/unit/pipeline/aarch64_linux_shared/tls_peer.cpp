// Built by GCC: a thread-local, which ycxx's shared output refuses.
thread_local int per_thread = 1;
int read_per_thread() { return per_thread; }
