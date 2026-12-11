// #2670, WebAssembly C++11 POD-for-layout edge cases under -fcompat=clang (matching Clang 23).
// FLAGS: --target=wasm32-unknown-unknown -fcompat=clang
// XFAIL: gcc GCC selects its target without --target

// 1. First non-static data member has the same type as a direct base class -> non-standard-layout -> non-POD
//    (tail padding of the base may be reused by a derived class).
struct EmptyBase {};
struct FirstMemSameAsBase : EmptyBase {
  EmptyBase e;
  int x;
  char c;
};
struct DerivedFromFirstMemSameAsBase : FirstMemSameAsBase {
  char d;
};
static_assert(sizeof(FirstMemSameAsBase) == 12);
static_assert(sizeof(DerivedFromFirstMemSameAsBase) == 12);

// Same rule when the first member is an array whose innermost element matches a direct base class.
struct FirstArraySameAsBase : EmptyBase {
  EmptyBase e[1];
  int x;
  char c;
};
struct DerivedFromFirstArraySameAsBase : FirstArraySameAsBase {
  char d;
};
static_assert(sizeof(FirstArraySameAsBase) == 12);
static_assert(sizeof(DerivedFromFirstArraySameAsBase) == 12);

// 2. Non-static data members in both a grandparent and a derived class -> non-standard-layout -> non-POD
//    (GrandAndBaseFields itself has tail padding at offset 9..12 that a further derived class reuses).
struct Grand {
  int g;
  char gc;
};
struct Mid : Grand {};
struct GrandAndBaseFields : Mid {
  char d;
};
struct DerivedFromGrandAndBase : GrandAndBaseFields {
  char e;
};
static_assert(sizeof(Grand) == 8);
static_assert(sizeof(Mid) == 8);
static_assert(sizeof(GrandAndBaseFields) == 12);
static_assert(sizeof(DerivedFromGrandAndBase) == 12);

// 3. Two direct bases both having non-static data members -> non-standard-layout -> non-POD
//    (TwoBasesWithFields has dsize=5, size=8, so DerivedFromTwoBases reuses offset 5..8 -> sizeof 8).
struct BaseA {
  int a;
};
struct BaseB {
  char bc;
};
struct TwoBasesWithFields : BaseA, BaseB {};
struct DerivedFromTwoBases : TwoBasesWithFields {
  char d;
};
static_assert(sizeof(TwoBasesWithFields) == 8);
static_assert(sizeof(DerivedFromTwoBases) == 8);

// 4. User-provided non-default constructor plus defaulted default constructor -> still trivial & POD
//    (tail padding is NOT reused by a derived class).
struct NonDefaultPlusDefaultedCtor {
  int x;
  char c;
  NonDefaultPlusDefaultedCtor() = default;
  NonDefaultPlusDefaultedCtor(int v) : x(v), c(0) {}
};
struct DerivedFromNonDefault : NonDefaultPlusDefaultedCtor {
  char d;
};
static_assert(sizeof(NonDefaultPlusDefaultedCtor) == 8);
static_assert(sizeof(DerivedFromNonDefault) == 12);

// Control: user-provided default constructor IS non-trivial -> non-POD -> tail padding reused.
struct UserDefaultCtor {
  int x;
  char c;
  UserDefaultCtor() : x(0), c(0) {}
};
struct DerivedFromUserDefault : UserDefaultCtor {
  char d;
};
static_assert(sizeof(UserDefaultCtor) == 8);
static_assert(sizeof(DerivedFromUserDefault) == 8);
