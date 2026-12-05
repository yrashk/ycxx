// [dcl.pre]. The diagnostic text starts at data() and contains size() characters.
// XFAIL: ycxx rejects the message operand before producing the assertion diagnostic (#323).
struct Message {
  constexpr unsigned size() const { return 5; }
  constexpr const char* data() const { return &"skip:range-tail"[5]; }
};

static_assert(false,  //! error
              Message{});
