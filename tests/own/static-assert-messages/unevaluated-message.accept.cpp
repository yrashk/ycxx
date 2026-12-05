// [dcl.pre]. A successful assertion does not evaluate the message operand.
// XFAIL: clang Clang 23 rejects non-constant messages even on successful assertions.
// XFAIL: ycxx requires a string literal for the message (#323).
struct Message {
  unsigned size() const;
  const char* data() const;
};
Message make_message();

static_assert(true, make_message());
