// [class.mem]. The second declaration repeats the member name.
typedef void *Context;
struct State {
    Context user;
    Context user; //! error:13
};
