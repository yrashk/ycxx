// [class.mem.general]. Both declarations introduce the same member name.
enum State { Idle, Busy };
struct Queue {
    int status;
    enum State status; //! error
};
