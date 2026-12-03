// Classes with class-type subobjects by value (#1934). Their special members' facts come from
// their subobjects' ([class.prop], [class.copy.ctor], [class.copy.assign], [class.dtor]), which
// decides whether they are trivial for calls (Itanium C++ ABI §3.1.2.3): those that are pass in
// registers or MEMORY stack words (AMD64 psABI §3.2.3), the others by the address of a temporary
// the caller owns, and return through the hidden pointer.
struct View { const char* p; unsigned long n; };

// Not trivial for calls.
struct Copied {  // a user-provided copy constructor
  View v;
  int copies = 0;
  Copied(View x) noexcept : v(x) {}
  Copied(const Copied& o) noexcept : v(o.v), copies(o.copies + 1) {}
};
struct Unmovable {  // the move constructor deleted, so is the copy constructor
  View v;
  Unmovable(View x) noexcept : v(x) {}
  Unmovable(Unmovable&&) = delete;
};
struct HoldsCopied { Copied c; int k; };          // the implicit copy constructor calls Copied's
struct CopiedArray { Copied c[2]; };               // through an array
struct FromCopied : Copied {                       // through a base class
  long k;
  FromCopied(View x, long z) noexcept : Copied(x), k(z) {}
};
struct Counted {                                   // a user-provided destructor
  View v;
  int* destroyed;
  ~Counted() noexcept { ++*destroyed; }
};
struct HoldsCounted { Counted c; long k; };       // the implicit destructor calls Counted's
struct MoveOnly {                                 // user-provided move, deleted copy
  View v;
  int moves = 0;
  MoveOnly(View x) noexcept : v(x) {}
  MoveOnly(MoveOnly&& o) noexcept : v(o.v), moves(o.moves + 1) {}
};
struct HoldsMoveOnly { MoveOnly m; };             // the implicit move constructor calls MoveOnly's
struct DefaultedCopied {                          // defaulted, nontrivial through its member
  Copied c;
  DefaultedCopied(View x) noexcept : c(x) {}
  DefaultedCopied(const DefaultedCopied&) = default;
};
class Sealed {                                    // a private copy constructor, never defined
 public:
  View v;
  Sealed(View x) noexcept : v(x) {}
 private:
  Sealed(const Sealed&);
};
struct HoldsSealed { Sealed s; };                 // its copy and move constructors are deleted
template <class T> struct Box {                   // a class template specialization
  T t;
  Box(T x) noexcept : t(x) {}
  Box(const Box& o) noexcept : t(o.t) { t.n += 100; }
};

// Trivial for calls, although their members are classes.
struct Wrapped { View v; };                        // two INTEGER eightbytes
struct WrappedLong { View v; long k; };            // MEMORY
struct Defaulted {                                 // defaulted on their first declarations
  View v;
  Defaulted(View x) noexcept : v(x) {}
  Defaulted(const Defaulted&) = default;
  Defaulted(Defaulted&&) = default;
  ~Defaulted() = default;
};
struct HoldsDefaulted { Defaulted d; };
template <class T> struct Pair { T a; T b; };      // a specialization: MEMORY
struct Tagged { int kind; union { View v; long x; } u; };  // a class in a union member: MEMORY

Copied make_copied(const char* p, unsigned long n) noexcept;
unsigned long take_copied(Copied c, long z) noexcept;
Unmovable make_unmovable(const char* p, unsigned long n) noexcept;
unsigned long take_unmovable(Unmovable u, long z) noexcept;
HoldsCopied make_holds_copied(const char* p, int k) noexcept;
long take_holds_copied(HoldsCopied h, long z) noexcept;
CopiedArray make_copied_array(const char* p) noexcept;
long take_copied_array(CopiedArray a) noexcept;
FromCopied make_from_copied(const char* p, long k) noexcept;
long take_from_copied(FromCopied f) noexcept;
HoldsCounted make_holds_counted(int* destroyed, long k) noexcept;
long take_holds_counted(HoldsCounted h) noexcept;
HoldsMoveOnly make_holds_move_only(const char* p) noexcept;
long take_holds_move_only(HoldsMoveOnly h) noexcept;
DefaultedCopied make_defaulted_copied(const char* p) noexcept;
long take_defaulted_copied(DefaultedCopied d) noexcept;
HoldsSealed make_holds_sealed(const char* p) noexcept;
unsigned long take_holds_sealed(HoldsSealed h, long z) noexcept;
Box<View> make_box(const char* p, unsigned long n) noexcept;
unsigned long take_box(Box<View> b) noexcept;

Wrapped make_wrapped(const char* p, unsigned long n) noexcept;
unsigned long take_wrapped(Wrapped w, long z) noexcept;
WrappedLong make_wrapped_long(const char* p, long k) noexcept;
long take_wrapped_long(WrappedLong w, long z) noexcept;
HoldsDefaulted make_holds_defaulted(const char* p, unsigned long n) noexcept;
unsigned long take_holds_defaulted(HoldsDefaulted h, long z) noexcept;
Pair<View> make_pair(const char* p) noexcept;
unsigned long take_pair(Pair<View> p, long z) noexcept;
Tagged make_tagged(const char* p, unsigned long n) noexcept;
unsigned long take_tagged(Tagged t, long z) noexcept;
