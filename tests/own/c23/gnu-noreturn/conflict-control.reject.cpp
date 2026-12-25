// [over.load]. A GNU noreturn suffix cannot distinguish overloads by result type.
int stop_now(int) __attribute__((__noreturn__));
void stop_now(int); //! error:6
