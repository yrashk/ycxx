#include "template_move.hpp"

HoldsForwarding make_holds_forwarding(long v) noexcept { return HoldsForwarding{Forwarding(v)}; }
long take_holds_forwarding(HoldsForwarding h, long z) noexcept { return h.f.v * 10 + z; }
NestedForwarding make_nested_forwarding(long v) noexcept { return NestedForwarding{HoldsForwarding{Forwarding(v)}, 3}; }
long take_nested_forwarding(NestedForwarding n) noexcept { return n.h.f.v * 100 + n.k; }
long take_derived_forwarding(DerivedForwarding d, long z) noexcept { return d.v * 10 + z; }
ForwardingPair make_forwarding_pair(long v) noexcept { return ForwardingPair{{Forwarding(v), Forwarding(v + 1)}}; }
long take_forwarding_pair(ForwardingPair p) noexcept { return p.f[0].v * 10 + p.f[1].v; }
