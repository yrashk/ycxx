// A noexcept frame stops an exception that a handler further out would take: std::terminate is
// called ([except.spec]/5). The frame's LSDA has no call sites, which says so (#1931).
extern "C" void may_throw(int at);

extern "C" int guarded(int at) noexcept {
  may_throw(at);
  return at;
}
