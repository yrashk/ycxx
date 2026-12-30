// [stmt.return] and [dcl.init]. The result cannot be initialized from an unrelated class.
struct First { int lane[2]; };
struct Second { int lane[2]; };
First wrong(Second value) {
    return value; //! error
}
