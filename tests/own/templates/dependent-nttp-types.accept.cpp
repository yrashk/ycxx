// [temp.deduct.type]: deduction preserves both the type and the value of a dependent constant argument.
template<class Left, class Right> constexpr bool same = false;
template<class Type> constexpr bool same<Type, Type> = true;

template<class Type, Type Value> struct Witness {};
template<long> struct LongConstant {};
template<unsigned short> struct ShortConstant {};

template<class> struct Decode;
template<class Type, Type Value>
struct Decode<LongConstant<Value>> { using result = Witness<Type, Value>; };
template<class Type, Type Value>
struct Decode<ShortConstant<Value>> { using result = Witness<Type, Value>; };

template<class Type, Type Value> Witness<Type, Value> decode(LongConstant<Value>);
template<class Type, Type Value> Witness<Type, Value> decode(ShortConstant<Value>);

static_assert(same<Decode<LongConstant<-19>>::result, Witness<long, -19>>);
static_assert(same<Decode<ShortConstant<37>>::result, Witness<unsigned short, 37>>);
static_assert(same<decltype(decode(LongConstant<-19>{})), Witness<long, -19>>);
static_assert(same<decltype(decode(ShortConstant<37>{})), Witness<unsigned short, 37>>);

// An independently deduced type must agree with the constant argument's type.
template<class Constant, class Hint> struct Join { using result = void; };
template<class Type, Type Value>
struct Join<LongConstant<Value>, Type> { using result = Witness<Type, Value>; };
static_assert(same<Join<LongConstant<-19>, long>::result, Witness<long, -19>>);
static_assert(same<Join<LongConstant<-19>, int>::result, void>);

template<class Hint, class Constant> struct JoinReversed { using result = void; };
template<class Type, Type Value>
struct JoinReversed<Type, LongConstant<Value>> { using result = Witness<Type, Value>; };
static_assert(same<JoinReversed<long, LongConstant<-19>>::result, Witness<long, -19>>);
static_assert(same<JoinReversed<int, LongConstant<-19>>::result, void>);

using Size = decltype(sizeof 0);
template<class> struct ArrayBound;
template<class Element, class Type, Type Count>
struct ArrayBound<Element[Count]> { using result = Witness<Type, Count>; };
template<class Element, class Type, Type Count>
Witness<Type, Count> bound(Element (&)[Count]);

char bytes[5];
static_assert(same<ArrayBound<char[5]>::result, Witness<Size, 5>>);
static_assert(same<decltype(bound(bytes)), Witness<Size, 5>>);

// A type deduced outside the bound takes precedence in either argument order.
template<class Type, Type Count> Witness<Type, Count> hint_after(char (&)[Count], Type);
template<class Type, Type Count> Witness<Type, Count> hint_before(Type, char (&)[Count]);
static_assert(same<decltype(hint_after(bytes, 0)), Witness<int, 5>>);
static_assert(same<decltype(hint_before(0, bytes)), Witness<int, 5>>);

// Deducing a value for a parameter with a fixed type still uses that type.
template<class> struct FixedArrayBound;
template<int Count> struct FixedArrayBound<char[Count]> { using result = Witness<int, Count>; };
template<int Count> Witness<int, Count> fixed_bound(char (&)[Count]);

static_assert(same<FixedArrayBound<char[5]>::result, Witness<int, 5>>);
static_assert(same<decltype(fixed_bound(bytes)), Witness<int, 5>>);
