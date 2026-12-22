// N3096 4p6 and 6.7.6.3. These GNU suffixes are separate from standard noreturn (6.7.12.6).
void stop_now(int) __attribute__((noreturn));
void stop_later(int) __attribute__((noreturn()));
int quit_now(int) __attribute__((__noreturn__));
int quit_later(int) __attribute__((__noreturn__()));
