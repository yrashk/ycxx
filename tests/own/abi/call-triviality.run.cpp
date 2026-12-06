// CHECKS: p-tc p-nc p-nd p-mv p-dc p-dm p-wm p-wd p-wa r-tc r-nc r-nd r-mv r-dc r-dm w-m-v
// CHECKS: peer-calls
#include "../coverage-checks.h"
// #116, #230 (DECISIONS §1.6): which classes pass in registers by default, as upstream Clang and
// GCC have it ([class.temporary]/3, Itanium C++ ABI §3.1.2.3). A trivially copyable class (TC)
// goes in registers. A non-trivial copy constructor (NC) or destructor (ND), a user-provided move
// constructor (MV, DM) or a member with one (WM), and every copy and move deleted (DC, and a
// member or an array of DC: WD, WA) send a class by address. Each passes from ycxx to the peer,
// back from the peer to ycxx, and returns from the peer.
// XFAIL: gcc GCC and Clang 23 disagree on WD and WA, whose members can be neither copied nor moved
// PEER: call-triviality-peer.cpp
// EXIT: 0
struct TC { int v; TC(int x) : v(x) {} };
struct NC { int v; NC(int x) : v(x) {} NC(const NC& o) : v(o.v) {} };
struct ND { int v; ND(int x) : v(x) {} ~ND() {} };
struct MV { int v; MV(int x) : v(x) {} MV(MV&& o) : v(o.v) {} };
struct DC { int v; DC(int x) : v(x) {} DC(const DC&) = delete; };
struct DM { int v; DM(int x) : v(x) {} DM(const DM&) = delete; DM(DM&& o) : v(o.v) {} };
struct WM { MV m; int k; };
struct WD { DC m; int k; };
struct WA { DC m[2]; int k; };
int p_tc(TC a, int k); int p_nc(NC a, int k); int p_nd(ND a, int k); int p_mv(MV a, int k);
int p_dc(DC a, int k); int p_dm(DM a, int k); int p_wm(WM a); int p_wd(WD a); int p_wa(WA a);
TC r_tc(); NC r_nc(); ND r_nd(); MV r_mv(); DC r_dc(); DM r_dm(); WM r_wm();
int peer_calls();
int m_tc(TC a, int k) { return a.v * 10 + k; }
int m_nc(NC a, int k) { return a.v * 10 + k; }
int m_nd(ND a, int k) { return a.v * 10 + k; }
int m_mv(MV a, int k) { return a.v * 10 + k; }
int m_dc(DC a, int k) { return a.v * 10 + k; }
int m_dm(DM a, int k) { return a.v * 10 + k; }
int m_wm(WM a) { return a.m.v * 10 + a.k; }
int m_wd(WD a) { return a.m.v * 10 + a.k; }
int m_wa(WA a) { return a.m[1].v * 10 + a.k; }
using Coverage = ycxx_test::Checks<17>;

static int exercise(Coverage& checks) {
  checks.fail_if("p-tc", (p_tc(TC(1), 2) != 12) ? true : false);
  checks.fail_if("p-nc", (p_nc(NC(1), 3) != 13) ? true : false);
  checks.fail_if("p-nd", (p_nd(ND(1), 4) != 14) ? true : false);
  checks.fail_if("p-mv", (p_mv(MV(1), 5) != 15) ? true : false);
  checks.fail_if("p-dc", (p_dc(DC(1), 6) != 16) ? true : false);
  checks.fail_if("p-dm", (p_dm(DM(1), 7) != 17) ? true : false);
  checks.fail_if("p-wm", (p_wm(WM{MV(1), 8}) != 18) ? true : false);
  checks.fail_if("p-wd", (p_wd(WD{DC(1), 9}) != 19) ? true : false);
  checks.fail_if("p-wa", (p_wa(WA{{DC(0), DC(2)}, 1}) != 21) ? true : false);
  // One per statement: a temporary with a destructor in an operand of `||` is #157's.
  checks.fail_if("r-tc", (r_tc().v != 21) ? true : false);
  checks.fail_if("r-nc", (r_nc().v != 22) ? true : false);
  checks.fail_if("r-nd", (r_nd().v != 23) ? true : false);
  checks.fail_if("r-mv", (r_mv().v != 24) ? true : false);
  checks.fail_if("r-dc", (r_dc().v != 25) ? true : false);
  checks.fail_if("r-dm", (r_dm().v != 26) ? true : false);
  WM w = r_wm();
  checks.fail_if("w-m-v", (w.m.v != 27 || w.k != 28) ? true : false);
  const int final_status = peer_calls();
  checks.check("peer-calls", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
