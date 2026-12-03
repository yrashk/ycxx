// #218, #1934: a class-valued subobject gives its facts to the containing class ([class.prop]).
struct Child { int payload; };
struct Value { Child child; };
static_assert(__is_trivially_copyable(Value));
struct Copied { int payload; Copied(const Copied&); };
struct Holder { Copied copied; };
static_assert(!__is_trivially_copyable(Holder));
static_assert(!__is_trivially_copyable(Holder[2]));
