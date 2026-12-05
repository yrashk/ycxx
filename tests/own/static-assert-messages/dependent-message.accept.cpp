// [dcl.pre]. A message type dependent on a template parameter is checked at instantiation.
// XFAIL: ycxx requires a string literal for the message (#323).
struct Text {
  constexpr unsigned size() const { return 4; }
  constexpr const char* data() const { return "pass"; }
};

template<class Message, int Count>
struct Check {
  static_assert(Count == 4, Message{});
};
Check<Text, 4> check;
