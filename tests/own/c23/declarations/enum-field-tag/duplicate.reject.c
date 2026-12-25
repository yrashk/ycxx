// N3220 6.2.3 and 6.7.3.2. The second member uses an existing name.
enum State { Idle, Busy };
struct Queue {
    int status;
    enum State status; //! error:16
};
