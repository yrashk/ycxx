// [dcl.pre]. Failure requires size() to be a converted constant expression.
// XFAIL: ycxx rejects the message operand before validating constant evaluation (#323).
struct Message {
  unsigned size() const { return 4; }
  constexpr const char* data() const { return "size"; }
};

static_assert(false,  //! error
              Message{});  //! error
