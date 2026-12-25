// [dcl.link] and [class.mem.general]. Member names must be distinct.
extern "C" {
typedef int Check(int);
typedef int Close(void);
struct Hooks {
    Check *start;
    Close *start; //! error:12
};
}
