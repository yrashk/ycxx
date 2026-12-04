// [dcl.attr.nodiscard]: exercise the recommended diagnostic for a discarded result.
// XFAIL: ycxx accepts the attribute but does not emit the warning (#305)
[[nodiscard]] int result();
void discard_result() { result(); } //! warning
