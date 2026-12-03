// Classes whose implicit move constructor selects a member's or base's constructor template
// (#2079). By the draft the move is not trivial ([class.copy.ctor]/11), so they pass by address;
// GCC 16 classifies them as trivial for calls and passes them in registers, which -fcompat=gcc
// follows. The template is never called here: the arguments are prvalues and lvalue copies.
struct Forwarding {
  long v;
  Forwarding(long x) noexcept : v(x) {}
  Forwarding(const Forwarding&) = default;
  template <class T> Forwarding(T&& o) noexcept : v(o.v + 1000) {}
};
struct HoldsForwarding { Forwarding f; };
struct NestedForwarding { HoldsForwarding h; long k; };
struct DerivedForwarding : Forwarding { DerivedForwarding(long x) noexcept : Forwarding(x) {} };
struct ForwardingPair { Forwarding f[2]; };

HoldsForwarding make_holds_forwarding(long v) noexcept;
long take_holds_forwarding(HoldsForwarding h, long z) noexcept;
NestedForwarding make_nested_forwarding(long v) noexcept;
long take_nested_forwarding(NestedForwarding n) noexcept;
long take_derived_forwarding(DerivedForwarding d, long z) noexcept;
ForwardingPair make_forwarding_pair(long v) noexcept;
long take_forwarding_pair(ForwardingPair p) noexcept;
