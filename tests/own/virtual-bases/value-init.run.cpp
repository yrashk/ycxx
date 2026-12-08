// [dcl.init.general]/6.2, [class.base.init]/7: value-initializing a complete object with
// virtual bases zeroes its virtual base subobjects as well as its non-virtual part, while a
// base-object constructor's zero-init does not clobber already-constructed virtual bases.
// EXIT: 0
inline void* operator new(decltype(sizeof(0)), void* p) noexcept { return p; }

struct VBase {
  int x;
  long long y;
};
struct Mid : virtual VBase {
  int m;
};
struct Trans : Mid {
  long long z;
};

struct Left : virtual VBase {
  int l;
};
struct Right : virtual VBase {
  int r;
};
struct Diamond : Left, Right {
  int d;
};

struct EmptyV {};
struct WithEmptyV : virtual EmptyV, virtual VBase {
  int k;
};

struct BigVBase {
  long long words[16];
  int tail;
};
struct BigMid : virtual BigVBase {
  int m;
};
struct BigTrans : BigMid {
  int z;
};

struct PolyVBase {
  int x;
  virtual int get() const { return x; }
};
struct PolyMid : virtual PolyVBase {
  int m;
  int get() const override { return x + m + 7; }
};
struct PolyTrans : PolyMid {
  int z;
};

struct Wrapper {
  Trans t;
  Wrapper() : t() {}
};
struct WrapperConst {
  const Trans t;
  WrapperConst() : t() {}
};
struct HolderDMI {
  Trans t{};
};
struct HolderArrDMI {
  Diamond arr[3] = {};
};
struct HolderArrDMIUserCtor {
  Diamond arr[3] = {};
  HolderArrDMIUserCtor() {}
};
union UTrans {
  Trans t;
  int u;
  UTrans() : t() {}
};
struct WrapperBig {
  BigTrans t;
  WrapperBig() : t() {}
};
struct WrapperPoly {
  PolyTrans t;
  WrapperPoly() : t() {}
};
struct WrapperEmpty {
  WithEmptyV w;
  WrapperEmpty() : w() {}
};

struct VBaseInit {
  int x;
  VBaseInit() : x(77) {}
};
struct MidInit : virtual VBaseInit {
  int m;
};
struct DerPreserve : MidInit {
  int z;
  DerPreserve() : VBaseInit(), MidInit(), z(99) {}
};

__attribute__((noinline)) static void poison_stack() {
  volatile unsigned char buf[4096];
  for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
}

static int check_vbase(const VBase& v) {
  if (v.x != 0) return 1;
  if (v.y != 0) return 2;
  return 0;
}

__attribute__((noinline)) static int stack_wrapper() {
  Wrapper w;
  if (int e = check_vbase(w.t)) return 10 + e;
  if (w.t.m != 0 || w.t.z != 0) return 19;
  return 0;
}

__attribute__((noinline)) static int stack_wrapper_const() {
  WrapperConst w;
  if (int e = check_vbase(w.t)) return 20 + e;
  if (w.t.m != 0 || w.t.z != 0) return 29;
  return 0;
}

__attribute__((noinline)) static int stack_holder_dmi() {
  HolderDMI h;
  if (int e = check_vbase(h.t)) return 30 + e;
  if (h.t.m != 0 || h.t.z != 0) return 39;
  return 0;
}

__attribute__((noinline)) static int stack_arr_dmi() {
  HolderArrDMI h;
  for (int i = 0; i < 3; ++i) {
    if (int e = check_vbase(h.arr[i])) return 40 + e;
    if (h.arr[i].l != 0 || h.arr[i].r != 0 || h.arr[i].d != 0) return 49;
  }
  return 0;
}

__attribute__((noinline)) static int stack_arr_dmi_user() {
  HolderArrDMIUserCtor h;
  for (int i = 0; i < 3; ++i) {
    if (int e = check_vbase(h.arr[i])) return 50 + e;
    if (h.arr[i].l != 0 || h.arr[i].r != 0 || h.arr[i].d != 0) return 59;
  }
  return 0;
}

__attribute__((noinline)) static int stack_utrans() {
  UTrans u;
  if (int e = check_vbase(u.t)) return 60 + e;
  if (u.t.m != 0 || u.t.z != 0) return 69;
  return 0;
}

__attribute__((noinline)) static int stack_big_and_poly() {
  WrapperBig wb;
  for (int i = 0; i < 16; ++i)
    if (wb.t.words[i] != 0) return 71;
  if (wb.t.tail != 0 || wb.t.m != 0 || wb.t.z != 0) return 72;
  WrapperPoly wp;
  if (wp.t.x != 0 || wp.t.m != 0 || wp.t.z != 0) return 73;
  const PolyVBase& vb = wp.t;
  if (vb.get() != 7) return 74;
  return 0;
}

int main() {
  {
    alignas(HolderDMI) unsigned char buf[sizeof(HolderDMI)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* h = new (buf) HolderDMI;
    if (int e = check_vbase(h->t)) return 100 + e;
    if (h->t.m != 0 || h->t.z != 0) return 109;
  }
  {
    alignas(Wrapper) unsigned char buf[sizeof(Wrapper)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* w = new (buf) Wrapper();
    if (int e = check_vbase(w->t)) return 110 + e;
    if (w->t.m != 0 || w->t.z != 0) return 119;
  }
  {
    alignas(HolderArrDMI) unsigned char buf[sizeof(HolderArrDMI)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* h = new (buf) HolderArrDMI;
    for (int i = 0; i < 3; ++i)
      if (int e = check_vbase(h->arr[i])) return 120 + e;
  }
  {
    alignas(WrapperEmpty) unsigned char buf[sizeof(WrapperEmpty)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* e = new (buf) WrapperEmpty();
    if (int r = check_vbase(e->w)) return 130 + r;
    if (e->w.k != 0) return 139;
  }
  {
    alignas(DerPreserve) unsigned char buf[sizeof(DerPreserve)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* d = new (buf) DerPreserve();
    if (d->x != 77 || d->m != 0 || d->z != 99) return 141;
  }
  poison_stack(); if (int e = stack_wrapper()) return e;
  poison_stack(); if (int e = stack_wrapper_const()) return e;
  poison_stack(); if (int e = stack_holder_dmi()) return e;
  poison_stack(); if (int e = stack_arr_dmi()) return e;
  poison_stack(); if (int e = stack_arr_dmi_user()) return e;
  poison_stack(); if (int e = stack_utrans()) return e;
  poison_stack(); if (int e = stack_big_and_poly()) return e;
  return 0;
}
