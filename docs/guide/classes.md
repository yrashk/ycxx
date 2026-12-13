# Classes

This guide covers what ycxx supports for classes, structs and unions: members and layout,
special member functions, initialization, conversion functions, enumerations, lookup,
inheritance, virtual functions, and nested and local classes.

Items marked "on macOS" come from the list of language features that programs on macOS can use.
Items that name another platform apply to that platform.

## Class definitions and members

On macOS, programs can use classes and unions with:

- data and static members;
- named data members of unnamed nested class or union type;
- anonymous union members of classes and class templates;
- member functions;
- constructors, including delegation (in class templates too, to a constructor template or
  through `C<T>(…)`, [#1139](https://github.com/yrashk/ycxx/issues/1139));
- destructors with RAII;
- aggregate and designated initialization;
- namespace-scope objects initialized by code before `main` and destroyed after it;
- block-scope `static` variables initialized once;
- passing and returning them by value with Clang's calling convention, so ycxx and Clang
  objects call each other;
- access control (`public`, `protected`, `private`);
- friend functions and classes.

[#259](https://github.com/yrashk/ycxx/issues/259)

Both targets accept leading `[[…]]` attributes on ordinary data and function member
declarations. [#190](https://github.com/yrashk/ycxx/issues/190)

A class can declare `static int values[];` and supply its bound in a definition outside the
class, for example `int C::values[4];`. An expression can take the element address before the
definition and use `sizeof(C::values)` once the definition is visible.
[#1773](https://github.com/yrashk/ycxx/issues/1773)

### Friends

On macOS, unqualified friend definitions are found by argument-dependent lookup or through a
matching namespace declaration. This covers friend definitions in:

- namespace-scope classes and class templates;
- classes nested in non-template classes;
- member classes of class templates, of their partial specializations and explicit specializations,
  at any depth, such as an iterator's `operator==` ([#2109](https://github.com/yrashk/ycxx/issues/2109));
- friend function templates defined there.

Those a class template defines can have a trailing requires-clause, which overload resolution
checks for each specialization.

On macOS, classes and class templates can also befriend templates and dependent classes:

- A class or class template can befriend a class template (`template <class U> friend class X;`),
  granting access to all its specializations.
- A class template can befriend classes, including ones that depend on its arguments.
- A class or class template can befriend one specialization of a class template with a class-key
  (`friend struct hash<vector>;`). The same `struct X<args>` form names that class in any
  declaration.

[#259](https://github.com/yrashk/ycxx/issues/259)

On macOS, a class or class template can befriend a namespace's function template by declaring
it, `template <class U> friend R f(…);`, before or after the namespace declares it, granting
access to all its specializations. ADL finds it through the class. In a class template its
template-head can have type-constraints and requires-clauses, as `std::queue`'s `operator<=>`
does, as long as they do not name the class template's parameters. A class template's deleted
friend operators are errors to select.
[#1179](https://github.com/yrashk/ycxx/issues/1179), [#1181](https://github.com/yrashk/ycxx/issues/1181),
[#1765](https://github.com/yrashk/ycxx/issues/1765)

### Defaulted comparisons

On macOS:

- A class or a class template can default `operator==` and `operator<=>` as a member or a friend.
  Each specialization of a class template has its own: deleted, or noexcept, as its members require.
- A defaulted `auto operator<=>` returns the common comparison category.
- `a <=> b` works on arithmetic, enumeration and object pointer operands and with a
  user-declared `operator<=>`.
- `!=`, reversed `==`, `<`, `<=`, `>` and `>=` are rewritten from `==` and `<=>`.
- A class that defaults `operator<=>` and declares no `operator==` gets one implicitly, so
  `a == b` and `a != b` work too.

Conversions between comparison categories are not done yet.
[#295](https://github.com/yrashk/ycxx/issues/295) · [#339](https://github.com/yrashk/ycxx/issues/339)

## Unions

In spec mode, default initialization of a named union with no variant default member
initializer does not call a variant constructor. A variant with an unusable constructor
can be left inactive. This also works when the named union is a class member.
[#2285](https://github.com/yrashk/ycxx/issues/2285)

On macOS, ordinary named unions with a written destructor can hold nontrivially destructible
members. A member with a nontrivial copy constructor or assignment deletes the union's own copy
operations, as in GCC and Clang. An explicit union constructor
initializes its selected member. If a later initializer or the constructor body throws, the
completed member is destroyed, in union templates and anonymous union members too.
[#203](https://github.com/yrashk/ycxx/issues/203) · [#738](https://github.com/yrashk/ycxx/issues/738)

On macOS, GCC mode accepts empty union allocation when the tested variant's nested member or
base has a usable trivial defaulted constructor.
[#1483](https://github.com/yrashk/ycxx/issues/1483)

On macOS, namespace-scope union templates, and named unions nested in classes and class
templates, support the same rules for concrete nontrivially destructible variants after
instantiation.
[#203](https://github.com/yrashk/ycxx/issues/203) · [#1756](https://github.com/yrashk/ycxx/issues/1756)

On arm64 macOS and Linux x86-64, an anonymous union member of a class or class template can hold
a variant with a nontrivial constructor or destructor. The class's own constructor and
destructor neither construct nor destroy it, so you manage it with a mem-initializer, placement
new and an explicit destructor call. As in GCC and Clang, such a variant deletes the implicit
default constructor or destructor of the union and of a class that does not write its own. A
variant with a nontrivial copy constructor or assignment deletes those of the union and of such
a class in the same way, so a class that needs copies writes them and copies the active member.
[#2135](https://github.com/yrashk/ycxx/issues/2135) · [#2146](https://github.com/yrashk/ycxx/issues/2146)

An anonymous union in a block introduces its member names in that block. A namespace-scope
anonymous union likewise introduces its names in the namespace, where qualified lookup can find
them. The names share the same storage. Write `static union` in namespaces with external linkage.
GCC mode also requires `static` in unnamed namespaces. [#1755](https://github.com/yrashk/ycxx/issues/1755)

## Bit-fields and alignment

On macOS, programs can use named `int` and `unsigned int` bit-fields of width 1 through 32 in
ordinary unpacked, non-template classes without bases.

- The same classes can declare unnamed bit-fields, `int : 3;` and `int : 0;`, laid out as GCC
  and Clang lay them out on each target. They are not members: aggregate initialization and
  defaulted comparison skip them.

Class-head `alignas` requests up to 128 bytes are supported on:

- ordinary named namespace-scope classes and structs;
- namespace-scope class templates and their partial specializations, with dependent requests
  such as `alignas(T)` evaluated for each specialization;
- named member classes and local classes, including those of class templates and function
  templates, with dependent requests evaluated when the member or local class is instantiated.

Non-static object members support leading `alignas` up to 16 bytes, including dependent
requests evaluated during class instantiation. Any of these can be a pack expansion,
`alignas(T...)`, one request per element. The alignment applies to layout and storage on
both targets. Variables (`alignas(16) char buffer[64];`) do not accept `alignas` yet.
[#303](https://github.com/yrashk/ycxx/issues/303) · [#3905](https://github.com/yrashk/ycxx/issues/3905)

A class aligned above 16 bytes lays out, and objects of it with static storage duration or from
`new` are placed, at its alignment. An automatic object of it, or one passed or returned by value,
is diagnosed on x86-64 and AArch64, except an x86-64 result returned straight into the caller's
storage. So is one in a coroutine's frame, on every target, because the frame's storage is aligned
only to 16. [#2149](https://github.com/yrashk/ycxx/issues/2149) ·
[#2026](https://github.com/yrashk/ycxx/issues/2026) · [#3911](https://github.com/yrashk/ycxx/issues/3911)

A lone GNU `__attribute__((aligned(N)))` after such a class's closing brace, as the macOS SDK
writes it, raises the class's alignment to N, up to 128 bytes, and never lowers it.
[#1830](https://github.com/yrashk/ycxx/issues/1830)

## Special member functions

### Copy and move

On macOS, programs can use:

- implicit copy and move assignment, which assign each base and member with its own operator,
  an array element by element, also in class templates and local classes. A class whose base or
  member cannot be assigned gets a deleted operator. [#360](https://github.com/yrashk/ycxx/issues/360)
- copy and move assignment defaulted in the class, for ordinary classes and class templates.
  The written operator keeps its access and assigns supported members in declaration order.
  [#244](https://github.com/yrashk/ycxx/issues/244)
- user-declared copy and move assignment, which govern the availability of implicit
  constructors. [#244](https://github.com/yrashk/ycxx/issues/244)
- implicit move from an rvalue for ordinary namespace-scope classes without bases when their
  implicit copy is deleted. This covers scalar fields and class fields with proven nonthrowing
  initialization and destruction. [#747](https://github.com/yrashk/ycxx/issues/747)
- implicit move constructors that move each base and member with its own move constructor,
  or with a selected constructor template, for classes with bases, arrays, class templates and
  local classes. An lvalue still copies. [#244](https://github.com/yrashk/ycxx/issues/244)
- implicit copy constructors that take `C&` when a member's copy constructor takes a
  non-const reference, so a const `C` cannot be copied.
  [#244](https://github.com/yrashk/ycxx/issues/244)

An explicit class return can select a written move constructor for an eligible named local or
parameter. [#749](https://github.com/yrashk/ycxx/issues/749)

Reference returns and parenthesized `decltype(auto)` return deduction treat a move-eligible
local or parameter name as an xvalue. [#3539](https://github.com/yrashk/ycxx/issues/3539)

### Deleted members

On macOS, programs can use:

- first-declaration in-class deleted move assignment for unconstrained, nonvirtual members of
  ordinary classes and class templates. Assignment diagnoses use of the selected deleted
  overload. [#244](https://github.com/yrashk/ycxx/issues/244)
- deleted definitions of any member function in its class (`void f(double) = delete;`,
  `operator int() const = delete;`, `S& operator=(nullptr_t) = delete;`, `= delete("reason")`).
  Calls that select one are diagnosed. [#1716](https://github.com/yrashk/ycxx/issues/1716)

### Destructors

An ordinary class object can be destroyed explicitly through a reference or pointer with
`object.~Class()` or `pointer->~Class()`. Templates can use a dependent class name, and unary
`noexcept` uses the destructor's exception specification.
[#722](https://github.com/yrashk/ycxx/issues/722)

- A virtual destructor called this way runs the final overrider of the object's dynamic type.
  [#765](https://github.com/yrashk/ycxx/issues/765) Constant evaluation does not support this
  call yet. [#322](https://github.com/yrashk/ycxx/issues/322)
- A scalar object can be destroyed with a pseudo-destructor call. Write `i.~Int()` or
  `p->~T()`, with a typedef-name, an alias or a template parameter that names the object's
  type. So `std::destroy_at` and `std::destroy` work for every element type, at run time and
  in constant evaluation. [#765](https://github.com/yrashk/ycxx/issues/765)
- A qualified call (`p->N::T::~T()`) is not supported yet.
  [#2121](https://github.com/yrashk/ycxx/issues/2121)

On macOS, explicit specialization of a class template's written nonvirtual destructor selects
the specialized destructor for that class instance. The specialization's declaration determines
its inline status. [#1027](https://github.com/yrashk/ycxx/issues/1027)

Syntax checking enforces ordinary destructor access for automatic class objects and explicit
construction expressions. [#259](https://github.com/yrashk/ycxx/issues/259)

### Base constructor and destructor entries

Linux x86-64 can emit the base constructor and destructor entries for an ordinary class with
scalar fields, no bases, and written out-of-line definitions. A separately compiled GCC or Clang
caller can construct and destroy the ycxx-defined base as a subobject.
[#136](https://github.com/yrashk/ycxx/issues/136)

## Initializing class objects

### Default member initializers

Automatic declarations of ordinary non-template classes with only scalar fields and no bases or
unions can use default member initializers in `S s;` and `S s{…};`. A default runs in
declaration order and can call a function or read an earlier field through `this`. An explicit
initializer takes precedence.

The same rules apply to ordinary non-inline namespace objects, whose dynamic initialization runs
in definition order. [#118](https://github.com/yrashk/ycxx/issues/118)

A member of class type can have any default member initializer: `KV slot{1, 2};`, `T slot{};`
in a class template, `S s = {…};` or `S s = S(…);`, including one that calls a constructor or an
initializer-list constructor. It applies wherever the object is default-initialized (automatic,
static and `new` objects, arrays and enclosing classes), in constructors that do not
mem-initialize the member, in value-initialization and in constant evaluation. Aggregate
initialization that omits the member uses it too, unless the default may throw
([#2160](https://github.com/yrashk/ycxx/issues/2160)).
[#118](https://github.com/yrashk/ycxx/issues/118)

An array member of scalars with a constant default member initializer, such as `T w[N] = {};` in
a class template or an ordinary class, is initialized by `S s;`, `S{}`, `new S` and aggregate
initialization that omits it, with omitted elements zero, in constant evaluation too.
[#1418](https://github.com/yrashk/ycxx/issues/1418) · [#1140](https://github.com/yrashk/ycxx/issues/1140)

Lookup and checking of default member initializers:

- An out-of-line constructor evaluates a default member initializer with the namespace names
  visible where the initializer was written and lookup in the complete enclosing class.
  [#764](https://github.com/yrashk/ycxx/issues/764)
- Later class members can also hide namespace names in defaults that evaluate to scalar
  constants. [#763](https://github.com/yrashk/ycxx/issues/763)
- YCXX checks the non-dependent parts of a written default member initializer once the class is
  complete, even if no initialization selects that default.
  [#732](https://github.com/yrashk/ycxx/issues/732)
- Spec and Clang modes diagnose a reference member bound to a temporary by a constructor.
  A default member initializer is checked for this binding when the constructor uses it.
  GCC mode follows GCC's acceptance of the same bindings. [#2215](https://github.com/yrashk/ycxx/issues/2215)

In non-template code, ordinary scalar aggregates evaluate written defaults in:

- temporaries such as `S{4}`;
- empty value-initialization such as `S()`;
- return values;
- by-value arguments.

These runtime defaults can use built-in scalar operations and ordinary nonthrowing calls,
including reads of earlier fields. Required constant aggregate initialization also uses the
completed class to resolve scalar defaults. [#818](https://github.com/yrashk/ycxx/issues/818)

Function templates also use the completed-class defaults when initializing eligible ordinary
scalar aggregate types. [#846](https://github.com/yrashk/ycxx/issues/846)

### Aggregates

Automatic declarations such as `Point p(3, 4);` can initialize flat aggregates with public
arithmetic fields. Supplied expressions initialize the fields in declaration order. Omitted
fields use their default member initializer when available and otherwise get zero.

A runtime declaration can also initialize one flat public direct base from an exact-type lvalue
or an unqualified braced prvalue such as `B{7}`. Omitted trailing arithmetic fields of that
aggregate can use call-free default member initializers that read the initialized base. Fields
with no written default member initializer are value-initialized.
[#301](https://github.com/yrashk/ycxx/issues/301)

A class with a private or protected data member, or a private or protected base, is not an
aggregate, as [dcl.init.aggr]/1 says, and `__is_aggregate` reports so. Without a user-declared
constructor, `N n{}` value-initializes it, `N m{n}` copies it, and `N n{1}` is an error.
[#2531](https://github.com/yrashk/ycxx/issues/2531)

Constant aggregates with base classes, such as `inline constexpr` function objects deriving from
their callable (libycxx's ranges algorithm objects), have their bases and members in static
storage. [#1874](https://github.com/yrashk/ycxx/issues/1874)

### Class prvalues

An ordinary call returning a class by value preserves the result's cv-qualification for
`decltype` and overload resolution. [#679](https://github.com/yrashk/ycxx/issues/679)

Both targets construct a class prvalue selected by the built-in conditional or comma operator
directly into:

- an automatic variable;
- its ordinary aggregate field;
- its fixed-array element.

The supported initializers keep temporaries alive through later initializer clauses and destroy
them in reverse order. A selected arm may call a potentially throwing function in a frame
without unwind cleanups, where an exception would terminate
([#1879](https://github.com/yrashk/ycxx/issues/1879)).

A temporary with a destructor can be created in an operand of `&&`, `||` or `?:` that runs only
on some paths, as in `!tail && !ends(s).empty()`. It is destroyed at the end of the
full-expression, or during unwinding, only if it was created. The source of a trivial copy
assignment can be a selection, as in `out[g] = c ? Cap{…} : Cap{…}`.
[#740](https://github.com/yrashk/ycxx/issues/740)

A native by-value return can construct the result directly from a nonthrowing built-in
conditional, including a checked copy from a same-class lvalue, `const` or not
(`c ? cref : T()` is a `const T`).
[#740](https://github.com/yrashk/ycxx/issues/740), [#1876](https://github.com/yrashk/ycxx/issues/1876)

## Conversion functions

Declaring conversion functions:

- In-class conversion functions can name a class type alias as their conversion target,
  including a dependent alias in a class template.
- In-class conversion functions and conversion function templates of classes and class templates
  accept `explicit` and `explicit(condition)`. The condition can depend on the template's
  parameters, as in `<simd>`'s mask conversions.

Calling conversion functions:

- Conditions, `!`, `&&`, `||`, `?:` and `static_assert` call an `explicit operator bool`, and
  copy-initialization does not.
- A named `static_cast` can call a conversion function for an exact non-class value type,
  including ordinary `&`- and `&&`-qualified conversion functions.
- Copy-initialization (`B b = a;`, `int i = s;`, a call argument) calls the source class's
  non-explicit conversion functions and conversion function templates, including constrained
  and `&`/`&&`-qualified member templates of class templates, deducing the template's arguments
  from the target.
- Conversion functions inherited from a base class, virtual bases included, are candidates too,
  so a stream tests as bool through `basic_ios`'s `explicit operator bool` (`if (os << x)`,
  `!os`; input streams still need [#1892](https://github.com/yrashk/ycxx/issues/1892)).
- Direct-initialization (`V v(s);`, `V(s)`) and list-initialization (`V v{s, 1};`,
  `V v = {s, 1};`) convert a constructor's argument through a converting constructor or a
  conversion function, so `std::string_view v(str)` and `std::string`'s `==` work. A class
  template specialization target, such as `view<char>`, converts by value, by reference or as a
  non-deduced operand, through its converting constructors or the source's conversion function.

References bound directly to a conversion function's result are not supported yet. Neither are
explicit conversion functions to a class type in a cast or direct-initialization
([#2824](https://github.com/yrashk/ycxx/issues/2824)).
[#339](https://github.com/yrashk/ycxx/issues/339) [#1468](https://github.com/yrashk/ycxx/issues/1468)
[#1761](https://github.com/yrashk/ycxx/issues/1761) [#340](https://github.com/yrashk/ycxx/issues/340) [#1723](https://github.com/yrashk/ycxx/issues/1723)
[#1724](https://github.com/yrashk/ycxx/issues/1724) [#1891](https://github.com/yrashk/ycxx/issues/1891) [#2474](https://github.com/yrashk/ycxx/issues/2474)

A member access can name a non-template conversion function by its conversion-function-id,
`x.operator T()` or `p->operator T()`, including in a requires-expression with a dependent object
and a qualified template-id (`d.operator ::std::basic_string_view<C>()`).
[#1770](https://github.com/yrashk/ycxx/issues/1770)

## Enumerations

### At namespace scope

Both targets accept nonempty standalone unnamed enum definitions at namespace scope, including
fixed underlying types and definitions inside `extern "C"` blocks.
[#157](https://github.com/yrashk/ycxx/issues/157)

### In classes

- Nonempty standalone unnamed enum definitions introduce their enumerators into the enclosing
  class. Class template specializations evaluate dependent enumerator lists when the class is
  instantiated.
  [#859](https://github.com/yrashk/ycxx/issues/859) · [#894](https://github.com/yrashk/ycxx/issues/894)
- Both targets support named nested enum definitions followed by ordinary fields in the same
  member declaration, including scoped enum field initializers.
  [#500](https://github.com/yrashk/ycxx/issues/500)
- An enum with a fixed underlying type keeps that layout while its enumerators instantiate other
  enum definitions. [#897](https://github.com/yrashk/ycxx/issues/897)
- A named scoped enum in a class template has a fixed type available for layout. Looking up an
  enumerator replays the full list with that specialization's template arguments.
  [#893](https://github.com/yrashk/ycxx/issues/893)
- Named unscoped member enums in class templates can use value-dependent initializers. Each
  specialization evaluates its enumerators and determines an inferred underlying type.
  [#861](https://github.com/yrashk/ycxx/issues/861) · [#882](https://github.com/yrashk/ycxx/issues/882)
- A class can bring an enumeration's enumerators in as members with `using enum E;`.
  [#1816](https://github.com/yrashk/ycxx/issues/1816)

### Enumerator names and lookup

- Scoped enumerators stay in their enumeration's scope, so class members and class template
  members may reuse their names. [#725](https://github.com/yrashk/ycxx/issues/725)
- Nested unscoped enumerators conflict with other non-type members regardless of declaration
  order. They can hide an enum name in ordinary lookup while leaving it available as a
  qualifier. [#731](https://github.com/yrashk/ycxx/issues/731)
- Qualified elaborated specifiers such as `enum Box::State` find the enum despite a same-name
  enumerator. [#761](https://github.com/yrashk/ycxx/issues/761)
- In an ordinary function body, an enum can read enclosing constants and earlier
  enumerators. The completed enumerators are visible through the end of the declaring block.
  A named or scoped enum there (`enum class Mode : unsigned char { off, on };`) works too: its
  name is visible through the end of the block, and a scoped enum's enumerators are named
  `Mode::on`. [#1442](https://github.com/yrashk/ycxx/issues/1442)

Initializers in a nested enumeration can use preceding enclosing class members by unqualified
name. Earlier enumerators take precedence over enclosing class names within their enumeration.
Unevaluated operands can name a preceding non-static data member without an object, including
`sizeof(member)` in an initializer and `decltype(member)` as an underlying type. A call in an
unevaluated operand can select a preceding static member from an overload set.
[#760](https://github.com/yrashk/ycxx/issues/760)

The same holds anywhere in the member-specification: `static constexpr int n = sizeof(v);`,
`sizeof(A::v)`, a member function's leading `decltype(a)&`, an alias or an array bound, also in
class templates. [#1299](https://github.com/yrashk/ycxx/issues/1299)

## Lookup in classes

- Qualified value lookup can read earlier static data members and injected unscoped enumerators
  while their current class is incomplete. [#857](https://github.com/yrashk/ycxx/issues/857)
- An ordinary class's in-class static data initializer can use an unqualified inherited static
  member. Class and base declarations take precedence over names in an enclosing namespace.
  [#967](https://github.com/yrashk/ycxx/issues/967)
- An unqualified `struct X` naming no visible class in a member's parameter type, such as a
  template argument, declares X in the enclosing namespace.
  [#1246](https://github.com/yrashk/ycxx/issues/1246)

## Member pointers, ref-qualifiers and explicit object parameters

### Pointer-to-member declarations

Data and function member-pointer types can appear in declarations, type traits and
requires-expressions. Syntax checking covers ordinary data member addresses, typed nulls and
same-class `.*` and `->*`.
[#238](https://github.com/yrashk/ycxx/issues/238) · [#411](https://github.com/yrashk/ycxx/issues/411)

### Ref-qualified member functions

Ordinary non-template member functions in namespace-scope classes can use `&` and `&&` to
distinguish lvalue and rvalue receivers. [#311](https://github.com/yrashk/ycxx/issues/311)

### Explicit object parameters

Member functions and member function templates can take an explicit object parameter
(`int get(this const S& self)`, `template <class Self> auto&& get(this Self&& self)`):

- They are called through `s.get()`, `p->get()` and operators.
- `&S::get` is an ordinary function pointer.
- They use Clang's and GCC's symbol names.

Lambdas and overload sets that mix them with other members are not done yet.
[#312](https://github.com/yrashk/ycxx/issues/312) · [#1791](https://github.com/yrashk/ycxx/issues/1791)

## Inheritance

On macOS, programs can use single and multiple inheritance (not virtual):

- base classes laid out as Clang does;
- member lookup through bases;
- derived-to-base conversions;
- base initializers.

On macOS, unqualified injected class names respect base access in ordinary member bodies. Those
bodies and ordinary in-class alias declarations also check access to inherited aliases.
[#1001](https://github.com/yrashk/ycxx/issues/1001)

On macOS, a class, class template or partial specialization can bring a base's member functions
into its own overload set with a using-declaration, including from a dependent base
(`template<class Fn> struct D : Fn { using Fn::operator(); };`). Its own functions with the same
parameters hide the base's. [#1150](https://github.com/yrashk/ycxx/issues/1150)
A using-declarator can be a pack expansion, naming the member of every base in a pack
(`template<class... Fs> struct O : Fs... { using Fs::operator()...; };`).
[#2587](https://github.com/yrashk/ycxx/issues/2587)
A using-declaration can inherit a direct base's constructors (`using B::B;`), also through a
member alias (`using base = B<T>; using base::base;`). It can inherit constructor templates and
constructors of virtual bases. The most derived constructor initializes a shared virtual base
once. A base-object constructor skips the inherited arguments for that virtual base in spec and
GCC modes. Clang mode evaluates written arguments for their effects. A derived constructor
with the same parameters hides an inherited one. Passing ellipsis arguments and forwarding
class arguments by value without an extra move remain tracked in #2690.
[#308](https://github.com/yrashk/ycxx/issues/308) · [#2690](https://github.com/yrashk/ycxx/issues/2690)
A using-declaration also names a base's member types (`using typename base::size_type;`), data
members, static data members and enumerators, with the using-declaration's access.
[#1425](https://github.com/yrashk/ycxx/issues/1425)

On macOS, a base-clause can name the class being defined (CRTP: `struct X : B<X>`, also in class
templates). [#1280](https://github.com/yrashk/ycxx/issues/1280)

### Virtual base classes

On macOS, programs can use virtual base classes, in classes and class templates with several
bases:

- the Itanium layout;
- lookup and conversions through the shared subobject.

So code can use objects of such classes that GCC or Clang constructed, such as libycxx's
`std::cout`.

- Classes with virtual bases and nothing polymorphic in them are constructed, copied and
  destroyed natively, diamonds and deeper hierarchies included. They get their tables, VTT and
  type information, and GCC and Clang classes can derive from them.
- Classes with polymorphic virtual bases are constructed and destroyed natively too. Virtual
  calls reach the final overrider through the shared subobject, calls during construction and
  destruction use the base being built or torn down, and GCC and Clang classes can derive from
  them. A function with two final overriders is an error.
- A class with virtual bases has GCC's and Clang's layout as a member or a base, with or without
  [[no_unique_address]]: an empty subobject of one of its virtual bases never shares an address
  with another of the same type ([#2542](https://github.com/yrashk/ycxx/issues/2542)).
- Their implicit copy and move assignments assign each direct base, virtual ones included, then
  each member, as GCC and Clang do: a virtual base shared by two direct bases is assigned twice.
- A class can have a direct nonvirtual base that is also one of its virtual bases, as in
  `struct D : A, B {}` with `struct B : virtual A {}`. Each `A` is constructed, copied and
  destroyed as GCC and Clang do. When that base is polymorphic or has virtual bases of its own,
  the class is not constructed natively yet ([#2511](https://github.com/yrashk/ycxx/issues/2511)).
- A nearly empty polymorphic virtual base can supply the primary vptr, including when two
  branches of a diamond share that base. Nested virtual primaries and nearly empty primary
  bases with additional empty subobjects still need layout support.
  [#2492](https://github.com/yrashk/ycxx/issues/2492)
- Covariant return types and implicit virtual assignment operators with virtual bases are
  still open. [#2491](https://github.com/yrashk/ycxx/issues/2491) ·
  [#2493](https://github.com/yrashk/ycxx/issues/2493)
- The construction tables a VTT points into have GCC's shape under `-fcompat=gcc` and Clang's
  otherwise, so each mode's objects match the oracle's
  ([#2489](https://github.com/yrashk/ycxx/issues/2489)).

[#310](https://github.com/yrashk/ycxx/issues/310) · [#1780](https://github.com/yrashk/ycxx/issues/1780)

## Dynamic casts to base classes

`dynamic_cast` to an accessible, unambiguous nonvirtual base adjusts a pointer or
reference to that subobject. A null pointer stays null. Reference casts preserve the
requested qualifiers and lvalue or xvalue category.
[#2296](https://github.com/yrashk/ycxx/issues/2296)

## Virtual functions

### Native virtual functions

On arm64 macOS and Linux x86-64, ordinary classes and specializations of class templates with
external linkage and nonvirtual bases (several, nonpublic or nonpolymorphic ones included) can
declare virtual functions, virtual destructors and pure virtuals, and programs using them compile
and run. On those targets:

- Calls through a secondary base reach the final overrider through this-adjusting entries.
- Virtual functions can take and return classes by value, through either kind of table.
- Descriptors of classes with several bases are `__vmi_class_type_info`.
- Objects are constructed by implicit or written constructors, copied, assigned by the implicit
  copy and move assignments (which leave the vptrs alone), and destroyed.
- Virtual calls dispatch to the final overrider, and calls during construction and destruction
  use the class being built or torn down.
- Virtual members can be defined out of class.
- The unit defining the key function emits the vtable and RTTI, and classes without one get weak
  tables where they are constructed or destroyed.
- The objects link and interoperate with Clang and GCC objects.
- A class template can have polymorphic, dependent bases, and each specialization's table and
  virtual members are weak, instantiated where the table is used.
- A specialization for a closure type or a class in an unnamed namespace has its own table and
  RTTI in each unit, local to it.
- `typeid` gives the type_info object of a type, or of a polymorphic object's dynamic type, and
  `typeid(*p)` with a null `p` throws `std::bad_typeid`. The objects are those GCC and Clang name.
  This covers enumerations, arrays, functions, pointers and pointers to data members too. Pointers
  to incomplete classes, to arrays of unknown bound and to member functions are not supported yet
  ([#3846](https://github.com/yrashk/ycxx/issues/3846)).
- On Linux x86-64, `dynamic_cast` from a polymorphic class to a pointer or reference to another
  class checks the object at run time: downcasts, cross-casts and casts from a secondary base. A
  failed pointer cast gives null, and a failed reference cast throws `std::bad_cast`. The other
  targets reject typed casts for now ([#2071](https://github.com/yrashk/ycxx/issues/2071)).

Not supported yet:

- internal-linkage and local classes;
- specializations for them with virtual bases;
- `delete` through a virtual destructor.

[#309](https://github.com/yrashk/ycxx/issues/309) · [#1153](https://github.com/yrashk/ycxx/issues/1153) ·
[#1154](https://github.com/yrashk/ycxx/issues/1154) · [#1155](https://github.com/yrashk/ycxx/issues/1155)

### Virtual declarations

Syntax checking accepts virtual members and inline definitions in ordinary root classes. Ordinary
pure virtual declarations define abstract interfaces through a single nonvirtual base at each
level. Ordinary virtual members can use `final` to prevent further overrides.

Ordinary named namespace-scope classes and structs, class templates and their explicit and
partial specializations can use class-head `final` to prevent derivation. Derived classes also
support unqualified base initializers with parentheses or flat braces.

On Linux x86-64 and arm64 macOS:

- Pointer and reference consumers can call virtual functions with fixed integer signatures on
  peer-owned objects with an ordinary root, including a derived class with that single public
  base, at most one integral field and at most one override.
- Consumers can upcast those derived views, access ordinary integral members, and query `sizeof`
  and `alignof` for the Itanium layout.
- A translation unit can also define one non-key virtual member of an eligible root out of class.
  For that case, the peer provides the key function, virtual table and RTTI.
- A caller can also dispatch through a peer-owned abstract interface with one or two public pure
  virtual slots using fixed integer signatures and bare `noexcept`.

[#309](https://github.com/yrashk/ycxx/issues/309)

### Immediate virtual functions

Ordinary classes can also declare immediate virtual functions, including pure virtual
declarations and immediate overrides. These declarations contribute to polymorphism and
abstractness. Their definitions need no native symbol or vtable entry, and ordinary virtuals
still dispatch. Evaluated calls to immediate virtual functions remain unsupported.
[#1097](https://github.com/yrashk/ycxx/issues/1097)

## Nested and local classes

### Nested classes

On arm64 macOS and Linux x86-64, a class defined in an ordinary non-template class is a member
class. It can be:

- defined in its class;
- declared there (`class failure;`) and defined later, also out of class
  (`class O::I : public B { … };`), with members defined as `O::I::f`.

On those targets, its members find the enclosing classes' types, static members and enumerators,
and the enclosing class's own name, also after that class declares constructors. It can have
virtual functions.

Class templates and their specializations support in-class definitions of non-template member
classes. A primary class template's member class can also be defined outside it
(`template <class T> class O<T>::I { … };`). An implicit instantiation checks the member
definition when a use requires the member class to be complete. Such a member class can default or
delete its special members (`explicit W() = default;`, `W& operator=(const W&) = delete;`), and can
name itself in its base-clause (`struct I : B<I> {};`).
[#306](https://github.com/yrashk/ycxx/issues/306) · [#1187](https://github.com/yrashk/ycxx/issues/1187) · [#1853](https://github.com/yrashk/ycxx/issues/1853)

### Local classes

A class can be defined in a function body, a lambda, or a member function of a class template.
It can be:

- named or unnamed, with declarators after it;
- given constructors;
- given a destructor that runs when the block exits;
- given member functions and default member initializers.

Its members use the block's types and constants, and the function's access. They can read
enclosing scalar constants and scalar members of supported record constants in non-odr-uses.
Each specialization of a templated function has its own local class. Local enums in templated
function bodies and local classes with virtual functions remain open.
[#117](https://github.com/yrashk/ycxx/issues/117) · [#1447](https://github.com/yrashk/ycxx/issues/1447) ·
[#1442](https://github.com/yrashk/ycxx/issues/1442) ·
[#1155](https://github.com/yrashk/ycxx/issues/1155)
