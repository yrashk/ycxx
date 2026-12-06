// CHECKS: s-flags-b s-setf s-flags s-is-hex unsigned-s-5 s-flags-b-2 s-flags-b-3 unsigned-s-5-2
// CHECKS: s-rdstate f-value unsigned-f b-destroyed
#include "../coverage-checks.h"
// #1178, [class.friend]/6-7, [bitmask.types], [over.unary], [over.assign], [basic.lookup.argdep]/3:
// the ios_base shape. The class is an associated entity of its member enumerations.
// EXIT: 0
namespace io {
class ios_base {
public:
    virtual ~ios_base() { ++destroyed; }

    enum fmtflags : unsigned { boolalpha = 1, dec = 2, hex = 4, oct = 8, basefield = 14, all = ~0u };
    friend constexpr fmtflags operator~(fmtflags f) noexcept { return fmtflags(~unsigned(f)); }
    friend constexpr fmtflags operator&(fmtflags a, fmtflags b) noexcept { return fmtflags(unsigned(a) & unsigned(b)); }
    friend constexpr fmtflags operator|(fmtflags a, fmtflags b) noexcept { return fmtflags(unsigned(a) | unsigned(b)); }
    friend constexpr fmtflags operator^(fmtflags a, fmtflags b) noexcept { return fmtflags(unsigned(a) ^ unsigned(b)); }
    friend constexpr fmtflags& operator&=(fmtflags& a, fmtflags b) noexcept { return a = a & b; }
    friend constexpr fmtflags& operator|=(fmtflags& a, fmtflags b) noexcept { return a = a | b; }
    friend constexpr fmtflags& operator^=(fmtflags& a, fmtflags b) noexcept { return a = a ^ b; }

    enum iostate : unsigned { goodbit = 0, badbit = 1, eofbit = 2, failbit = 4 };
    friend constexpr iostate operator~(iostate f) noexcept { return iostate(~unsigned(f)); }
    friend constexpr iostate operator&(iostate a, iostate b) noexcept { return iostate(unsigned(a) & unsigned(b)); }
    friend constexpr iostate operator|(iostate a, iostate b) noexcept { return iostate(unsigned(a) | unsigned(b)); }
    friend constexpr iostate& operator&=(iostate& a, iostate b) noexcept { return a = a & b; }
    friend constexpr iostate& operator|=(iostate& a, iostate b) noexcept { return a = a | b; }

    fmtflags flags() const { return flags_; }
    fmtflags setf(fmtflags f) { fmtflags old = flags_; flags_ |= f; return old; }
    fmtflags setf(fmtflags f, fmtflags mask) {
        fmtflags old = flags_;
        flags_ &= ~mask;
        flags_ |= f & mask;
        return old;
    }
    void unsetf(fmtflags mask) { flags_ &= ~mask; }
    void toggle(fmtflags f) { flags_ ^= f; }
    iostate rdstate() const { return state_; }
    void setstate(iostate s) { state_ |= s; }
    void unset(iostate s) { state_ &= ~s; }

    static int destroyed;
    ios_base() {}

private:
    fmtflags flags_ = dec;
    iostate state_ = goodbit;
};
int ios_base::destroyed = 0;

class stream : public ios_base {
public:
    ~stream() override { destroyed += 10; }
    bool is_hex() const { return (flags() & basefield) == hex; }
};
}

using B = io::ios_base;
static_assert(__is_same(decltype(~B::dec), B::fmtflags));
static_assert(__is_same(decltype(B::badbit | B::eofbit), B::iostate));
static_assert((B::dec | B::hex | B::oct) == B::basefield);
static_assert(~~B::hex == B::hex && ~B::all == 0);
static_assert((B::basefield ^ B::dec) == (B::hex | B::oct));
static_assert(noexcept(~B::dec));
constexpr unsigned folded() {
    B::fmtflags f = B::boolalpha;
    static_assert(noexcept(f &= f) && noexcept(f |= f) && noexcept(f ^= f));
    f |= B::basefield;   // 15
    f &= ~B::dec;        // 13
    f ^= B::boolalpha;   // 12
    return f;
}
static_assert(folded() == 12);
static_assert((~B::badbit & (B::badbit | B::failbit)) == B::failbit);

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
    {
        io::stream s;
        checks.fail_if("s-flags-b", (s.flags() != B::dec) ? true : false);
        checks.fail_if("s-setf", (s.setf(B::boolalpha) != B::dec) ? true : false);
        checks.fail_if("s-flags", (s.flags() != (B::boolalpha | B::dec)) ? true : false);
        s.setf(B::hex, B::basefield);
        checks.fail_if("s-is-hex", (!s.is_hex()) ? true : false);
        checks.fail_if("unsigned-s-5", (unsigned(s.flags()) != 5) ? true : false);
        s.unsetf(B::hex);
        checks.fail_if("s-flags-b-2", (s.flags() != B::boolalpha) ? true : false);
        s.toggle(io::stream::oct | io::stream::boolalpha);
        checks.fail_if("s-flags-b-3", (s.flags() != B::oct) ? true : false);
        s.setstate(B::badbit);
        s.setstate(B::failbit);
        checks.fail_if("unsigned-s-5-2", (unsigned(s.rdstate()) != 5) ? true : false);
        s.unset(B::badbit);
        checks.fail_if("s-rdstate", (s.rdstate() != B::failbit) ? true : false);
        B::fmtflags f = B::dec;
        checks.fail_if("f-value", (&(f |= B::hex) != &f) ? true : false);
        ((f |= B::oct) &= ~B::dec) ^= B::boolalpha;
        checks.fail_if("unsigned-f", (unsigned(f) != 13) ? true : false);
    }
    const int final_status = B::destroyed == 11 ? 0 : 12;
    checks.check("b-destroyed", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
