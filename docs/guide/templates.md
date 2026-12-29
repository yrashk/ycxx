# Templates

This guide covers what ycxx supports for templates: function, class and variable templates,
deduction, template arguments, specialization, members of class templates, names inside
templates, type-trait built-ins and concepts. Where a fact says "On macOS", it is about what
programs on macOS can use.

## Function, class and variable templates

On macOS, programs can use:

- function, class and variable templates
- deduction
- partial ordering
- explicit and partial specializations with substitution checks for dependent type arguments
  (see [Specialization](#specialization))
- static constexpr members of class templates
- member function and constructor templates
- parameter packs and fold expressions
- alias templates
- template template parameters
- concepts and requires-expressions (see [Concepts and constraints](#concepts-and-constraints))

When an ordinary call instantiates a function-template body that fails, the diagnostic points to
the failing expression and shows the calls that required the specialization. Long chains keep the
outermost call visible. [#2197](https://github.com/yrashk/ycxx/issues/2197)

### Lookup, `if constexpr` and native calls

A call can deduce a boolean template parameter from an ordinary function pointer's
`noexcept(B)` specification. A throwing pointer supplies `false` and a non-throwing
pointer supplies `true`. Deductions from the exception specification and the other
parts of the argument type must agree. [#2348](https://github.com/yrashk/ycxx/issues/2348)

On macOS, templates support `if constexpr`, deferred template static assertion failures, and
two-phase lookup, with Itanium names identical to Clang's. Also on macOS:

- Native function templates can call an unambiguous externally linked target supplied as a
  function pointer argument, including a concrete `noexcept` signature.
- The compiler supports Clang's `__make_integer_seq`.
- Template type arguments can use terminal namespace-qualified alias specializations that expand
  to dependent member types.
- Inside a class template `N::X<T>`, `X*` uses the injected class name. A namespace-qualified
  pointer declaration uses the template arguments, as in `N::X<T>*`.

[#406](https://github.com/yrashk/ycxx/issues/406) · [#630](https://github.com/yrashk/ycxx/issues/630)

### Packs and recursion

On macOS:

- Dependent calls through class and alias template qualifiers expand argument packs, including
  packs preceded by an ordinary template parameter.
  [#890](https://github.com/yrashk/ycxx/issues/890)
- Pack expansions can have packs that appear only inside `decltype`, as in
  `tuple<decltype(get<I>(u))...>` and `common_type_t<decltype(s)...>` for a function parameter
  pack `s`, in function bodies, generic lambdas and member aliases of class templates.
  [#1819](https://github.com/yrashk/ycxx/issues/1819) [#2576](https://github.com/yrashk/ycxx/issues/2576)
- A generic lambda can expand, fold or index its enclosing function's parameter pack, as in
  `[&](auto k) { return (k + ... + a); }` or `[=]<int... I>(seq<I...>) { return (a...[I] + ...); }`.
  [#1127](https://github.com/yrashk/ycxx/issues/1127)
- In function bodies, a non-type template argument's expansion can have any expression as its
  pattern, as in `extents<I, Js * 2 ...>` or `ext<sizes[Js]...>`.
  [#2648](https://github.com/yrashk/ycxx/issues/2648)
- Namespace variable template initializers can recurse with a dependent integral argument such
  as `extent<T, I - 1>`. [#1091](https://github.com/yrashk/ycxx/issues/1091)
- Fixed braced initializer lists can use this replay while inferring a scalar array's bound.
  [#1168](https://github.com/yrashk/ycxx/issues/1168)
- Initializers of variable templates, static member templates and class templates' static data
  members can pass any value-dependent expression as a template argument, such as the member
  call in `bc<!value<T>.stop_possible()>::value`.
  [#2133](https://github.com/yrashk/ycxx/issues/2133)
- A pack expansion can name its pack only through an alias template that drops it, as in
  `regular_invocable<F, repeat<T, I>...>` with `using repeat = T`, anywhere a pattern can be
  written. [#2575](https://github.com/yrashk/ycxx/issues/2575)

## Deduction

### Class template argument deduction

Class templates deduce their arguments from an initializer:

- `Box b(3)`
- `n::pair p(1, 2.0)`
- `auto x = Box{4}`
- `new Box(5)`

Deduction uses the constructors, the copy deduction candidate and the deduction-guides declared
at namespace scope, including `explicit` and constrained ones. A guide's result can take a
value-dependent conditional argument, such as
`-> sub<I, S, (sized_range<R> || …) ? kind::sized : kind::unsized>`.
[#316](https://github.com/yrashk/ycxx/issues/316) [#1781](https://github.com/yrashk/ycxx/issues/1781)

A braced list first tries the guides whose first parameter is a `std::initializer_list`, with the
whole list as their argument, so `std::vector v{1, 2, 3}` is a `std::vector<int>`. A default
template argument written on an earlier declaration of the class template counts too.
[#1708](https://github.com/yrashk/ycxx/issues/1708) [#3849](https://github.com/yrashk/ycxx/issues/3849)

An aggregate class template without deduction-guides deduces from the elements its initializers
meet: `Agg a{4}` for `template <class T> struct Agg { T v; }`, with brace elision, designators,
string literals for array members, and a trailing pack of bases, as in
`overloaded{[](int) {…}, [](double) {…}}`. [#1707](https://github.com/yrashk/ycxx/issues/1707)

A class template's argument list can expand a pack into parameters that are not packs, as in
`cpv(Vs&&...) -> cpv<all_t<Vs>...>` for `template <class F, class... Vs> struct cpv`; the
arguments are matched once the pack is known. [#2577](https://github.com/yrashk/ycxx/issues/2577)

### Deduction through a base

Fixed reference and single-pointer arguments can deduce through a unique most-derived base that
matches a named class-template parameter.
[#1144](https://github.com/yrashk/ycxx/issues/1144)

### Non-deduced parameters and arrays

A parameter whose template parameters are all in non-deduced contexts takes no part in
deduction, even inside a template-id, as in `std::format_string<Args...>`; its argument converts
instead. `const T` deduces `T = char[2]` from `const char[2]`, so `std::remove_const_t` works on
arrays. An alias such as `format_string<Args...>` expands over the function's pack, including an
empty one, so `std::println("text")` works.
[#2509](https://github.com/yrashk/ycxx/issues/2509) [#2513](https://github.com/yrashk/ycxx/issues/2513)
[#2518](https://github.com/yrashk/ycxx/issues/2518)

For a parameter declared as `template<class T, T N>`, a typed constant argument can deduce both
`T` and `N`. An array bound supplies `std::size_t` for `T` when deduction from the other
arguments leaves it unspecified. [#1407](https://github.com/yrashk/ycxx/issues/1407)

## Template arguments

Call a generic lambda with explicit template arguments using `f.operator()<3>()` or
`f.template operator()<3>()`. An explicit empty `<>` excludes non-template overloads.
[#347](https://github.com/yrashk/ycxx/issues/347)

For `auto f = []<class T, int N = sizeof(T)> { return N; };`, `f.operator()<char>()` uses
`sizeof(char)` as the default for `N`. Defaults can also refer to a constant member of `T`.
[#2438](https://github.com/yrashk/ycxx/issues/2438)

### `auto` non-type parameters

Templates can declare these non-type parameters:

- `auto`
- `decltype(auto)`
- `auto...`

Each argument keeps its own type, so `v<1>` and `v<sizeof(char)>` are different
specializations. `auto&` and `const auto&` parameters, and reference parameters such as
`const T&`, accept a named namespace-scope variable. Constrained `C auto`, `auto*`, and reference
arguments naming static members, local statics, subobjects or functions are not supported yet.
[#1244](https://github.com/yrashk/ycxx/issues/1244) [#1401](https://github.com/yrashk/ycxx/issues/1401)

### Values of structural classes

Templates can take values of named flat aggregates with public integral fields as constant
arguments. On Linux x86-64, equivalent values share a parameter object across translation units.
The class can be declared in a namespace with an attribute such as `[[gnu::visibility("hidden")]]`.
Native output then refuses symbols that name such a value, because they would need hidden visibility.

A class template's ordinary member alias can use those fields directly or in a guarded integral
argument such as `V.ok ? V.num : 0`. An alias template can use a namespace-qualified `consteval`
call with explicit type arguments to produce the structural argument, as in
`Box<detail::make<T, U>()>`. The call can also take concrete integral arguments, as in
`detail::add<T, U, false>()`. Such an alias can be used with dependent arguments in a function
template's body, signature or requires-clause. [#317](https://github.com/yrashk/ycxx/issues/317)

### Type-id or constant expression

A template argument is a type-id only when it parses as one. These functional casts are constant
expressions:

- `B<U(3)>` (with a typedef-name `U`)
- `B<ns::I(4)>`
- `B<typename T::type{4}>`
- `B<bool(&g)>`
- `B<int((n))>`

These stay types:

- `F<int(int)>`
- `F<U (&)[3]>`
- `F<typename T::type(T)>`

[#1190](https://github.com/yrashk/ycxx/issues/1190) · [#810](https://github.com/yrashk/ycxx/issues/810)

### Conversions in template arguments

A class template's base can use a braced conversion in a template argument, including:

- `Base<int{4}>`
- `Base<typename T::type{4}>`

[#1454](https://github.com/yrashk/ycxx/issues/1454)

Functional conversions can construct namespace-qualified class-template specializations with
parentheses or braces, including through namespace aliases.
[#697](https://github.com/yrashk/ycxx/issues/697)

A class object can be the argument of an integer or other non-class parameter when its class has
one implicit conversion function to such a type. For example, `get<i>()` works with `i` a
`std::integral_constant` parameter of a generic lambda, so `std::visit` takes a generic visitor.
[#3742](https://github.com/yrashk/ycxx/issues/3742)

## Dependent expressions in template arguments

On macOS, programs can use these dependent forms in template arguments:

- Dependent concept-ids as template arguments, such as `typename conditional_t<C<I>, A, B>::type`
  in alias templates, member aliases and function signatures.
- Dependent comparisons such as `(sizeof(I) > 4)` in namespace alias templates and member aliases
  of class templates. [#1548](https://github.com/yrashk/ycxx/issues/1548)
- Fold expressions in constant arguments of member alias templates, including empty packs and
  folds over the member's pack that also use the enclosing class template's arguments.
  [#3052](https://github.com/yrashk/ycxx/issues/3052)
- Operators on value-dependent operands as template arguments in function template signatures,
  such as `std::constant_wrapper`'s hidden-friend operators returning
  `constant_wrapper<(+T::value)>`. A failed substitution removes the candidate.
  [#1748](https://github.com/yrashk/ycxx/issues/1748)
- Conditionals as template arguments in function template signatures, such as `<span>`'s
  `span<const byte, E == dynamic_extent ? dynamic_extent : sizeof(T) * E>`, and value-dependent
  array bounds of static data members of class templates (`T a[sizeof...(E) + 1]`).
  [#209](https://github.com/yrashk/ycxx/issues/209)
- Calls through a dependent qualified name, as in `bool_constant<(G::min() < G::max())>`.
  [#1855](https://github.com/yrashk/ycxx/issues/1855)
- Explicit type conversions to a dependent type, as in `bool_constant<T() == T::value>`,
  `ic<T{1, 2} + 0>` and `ic<static_cast<int>(T())>`. [#2392](https://github.com/yrashk/ycxx/issues/2392)
- Any value-dependent template argument inside a concept's definition, a requires-clause or a
  nested requirement, such as `bool_constant<T() == T::value>` or
  `bool_constant<(!v<T>.stop_possible())>`. It is evaluated when satisfaction is checked.
  [#209](https://github.com/yrashk/ycxx/issues/209)
- A pack index that depends on another template parameter in a member alias of a class template
  or of a partial specialization, as in `U...[pos_v<T> - 1]`.
  [#2100](https://github.com/yrashk/ycxx/issues/2100)
- A pack index that is another value-dependent expression in a function template's signature, as
  in a return type `pair<Ts...[J::value], J>`, a default template argument
  `enable_if_t<is_constructible_v<Ts...[J::value], U>>` or `noexcept(...)` over it.
  [#297](https://github.com/yrashk/ycxx/issues/297)
- Unqualified static members of the current instantiation, as in
  `constant_wrapper<(value = R::value)>` and a data member of type
  `__subrange_size<size_type, _StoreSize>`. [#1775](https://github.com/yrashk/ycxx/issues/1775)
- Calls of static member functions of the current instantiation in a member's declaration, as
  `<mdspan>` writes `span<_OtherIndexType, rank()>`; each specialization's member has the
  call's value. [#2647](https://github.com/yrashk/ycxx/issues/2647)
- Dependent non-type template arguments from parameterless namespace `consteval` function
  templates with explicit type arguments, including fixed namespace-qualified calls. An
  unqualified call to a single ordinary external `consteval` function can also use direct
  integral template-parameter operands. [#209](https://github.com/yrashk/ycxx/issues/209)
- A return type such as `Result<T, next(N)>` can use an unqualified call to one ordinary
  external C++ `constexpr` function with direct integral template-parameter operands.
  Substitution evaluates the call, and the specialization symbol preserves the call
  expression. [#3298](https://github.com/yrashk/ycxx/issues/3298)
- Unqualified dependent `bool` variable template-ids as `bool` template arguments, and logical
  negation of a qualified dependent `bool` variable template-id in a `bool` template argument or
  default. [#209](https://github.com/yrashk/ycxx/issues/209)
- A class template's members can negate a variable template-id over a `decltype` type, as in
  `cache<!is_ref_v<decltype(*declval<V&>())>, T>`, or use a concept-id over one, as in
  `cache<reference<Inner>, T>`. [#2646](https://github.com/yrashk/ycxx/issues/2646)
  [#2653](https://github.com/yrashk/ycxx/issues/2653)
- A non-type parameter whose type depends on earlier parameters takes a default that does not:
  `T N = 0`, `enable_if_t<C<T>, int> = 0` and `enable_if_t<C<T>, int>* = nullptr`. The default is
  converted to the substituted type, and a type that cannot be formed removes the candidate.
  [#2481](https://github.com/yrashk/ycxx/issues/2481)
- Dependent `alignof(type-id)` in integral class-template base arguments, including forwarding
  through alias templates. [#1067](https://github.com/yrashk/ycxx/issues/1067)
- Dependent `alignof(type-id)` and `sizeof(type-id)` arguments to namespace variable templates
  replay when an initializer or a nested record's direct field array bound needs them. This
  includes pack expansions. [#1371](https://github.com/yrashk/ycxx/issues/1371)
- Dependent `alignof(type-id)` and `sizeof(type-id)`, alone or as an operator's operand, as
  arguments of a concept-id in a concept's definition, as a non-type parameter's default, and
  in a function template's signature: `Aligned<T, alignof(T)>`, `size_t N = sizeof(T)`.
  [#2156](https://github.com/yrashk/ycxx/issues/2156)
- An alias template whose argument is a dependent `sizeof` or `alignof`,
  `template <class V> using Rep = typename R<sizeof(V)>::type;`, in a function template's
  signature, with the Itanium mangling GCC and Clang use.
  [#2163](https://github.com/yrashk/ycxx/issues/2163)

## Specialization

On macOS, an explicit specialization of a variable template can also use a qualified name, as in
`template <> constexpr bool ranges::enable_borrowed_range<V> = true;`.
[#1854](https://github.com/yrashk/ycxx/issues/1854)

An explicitly specialized class can name a flat structural argument directly, as in
`template<> struct Pick<Key{1}>`. A later use with an equivalent named constant selects the same
specialization. [#1248](https://github.com/yrashk/ycxx/issues/1248)

An explicit specialization of a class template can name it with a nested-name-specifier from a
namespace that encloses the template's, as in `template <> struct std::formatter<Point> { ... };`.
[#1143](https://github.com/yrashk/ycxx/issues/1143)

## Explicit instantiation

An explicit instantiation can name a function template, including with its namespace
qualifier, or a member function of a class template specialization. An `extern template`
declaration leaves a non-inline function to the translation unit that defines its instantiation.
[#2394](https://github.com/yrashk/ycxx/issues/2394)

On Linux x86-64, ycxx objects link and run with GCC and Clang objects when one unit
explicitly instantiates a function template returning `Result<T>` from textual declarations
of `template <class T> using Result = typename Identity<T>::type;`. The tests also cover
`Pair<Result<T>>` and later parameters that reuse `Identity<T>`. The same tests run with
Clang on Linux AArch64. [#3353](https://github.com/yrashk/ycxx/issues/3353)

An explicit instantiation definition such as `template class Box<int>;` instantiates the
ordinary member functions defined at that point. An ordinary variable template can also be
explicitly instantiated. The written type must match the specialization's type. The outermost
array bound can be omitted when the template supplies it. Open follow-up work includes extern
variable instantiations, member templates, and classes with virtual functions, nested classes,
or static data that need special emission.
[#315](https://github.com/yrashk/ycxx/issues/315)

## Members of class templates

### Member alias templates and static data member templates

Classes and class templates can declare member alias templates, used:

- as `C::M<args>`
- as `typename Q::template M<args>`
- as template template arguments

They can also declare static data member templates
(`template<class T> static constexpr bool v = …;`), used:

- in the class
- as `C::v<args>`
- as `object.v<args>`

They can be partially specialized in the class (`template<class T> static constexpr int v<T*> = 2;`),
also in a class template. They cannot be explicitly specialized yet.
[#340](https://github.com/yrashk/ycxx/issues/340) [#1594](https://github.com/yrashk/ycxx/issues/1594)

### Member class templates

A class or class template can define a member class template in its body
(`template<class T> struct O { template<class U> struct M { … }; };`), also after declaring it
there. It is used as `O<T>::M<args>` anywhere, and as `M<args>` in the class, its members'
bodies, its default member initializers and the class's other member classes. Its members see
both argument lists and the class's injected-class-name, and its friends work as in any class
template, hidden friends and friend function templates included. Its specializations are
mangled as GCC and Clang do (`N1O1MIiEE`, `N1OIiE1MIcEE`). A class that is not a template can
also declare one and define it outside, in a namespace that encloses the class
(`struct L { template<class E> class mapping; }; template<class E> class L::mapping { … };`).
A class template can too, after both heads (`template<int P> template<class E> class
L<P>::mapping { … };`), and the member template's members can be defined outside both classes
after both heads (`template<int P> template<class E> int L<P>::mapping<E>::get() const`), or after
three for a member template. Not yet: partial and explicit specializations.
[#340](https://github.com/yrashk/ycxx/issues/340)

### Static data members defined outside the class

A class template's static data members, and its static data member templates, can be defined
outside the class (`template<class T> int X<T>::n = sizeof(T);`). Each specialization that uses
one instantiates the definition, which every unit that uses it defines as a weak symbol, as Clang
and GCC do.

A nonconstant initializer runs once in the program, under a guard, in each unit that
defines the specialization. A member class's static data members cannot be defined outside the
class yet. [#256](https://github.com/yrashk/ycxx/issues/256)
[#1187](https://github.com/yrashk/ycxx/issues/1187) [#368](https://github.com/yrashk/ycxx/issues/368)

### Array members

A static constexpr or inline array member can take a braced initializer in any class, and its
bound from that initializer, even one that expands a pack:
`static constexpr std::size_t sizes[] = {sizeof(Ts)..., 0};`.
[#1783](https://github.com/yrashk/ycxx/issues/1783)

A class template can declare `static int values[];` and define it outside the class as
`template<class T> int Packet<T>::values[sizeof(T) + 2];`. An explicit specialization can
deduce its own bound, as in `template<> int Packet<int>::values[] = {1};`.
[#1773](https://github.com/yrashk/ycxx/issues/1773)

On macOS, a class template's non-static array member can use any value-dependent constant
expression as its bound:

- `sizeof(T)`
- a static member constant
- `sizeof...`
- a conditional or arithmetic

Examples are `C buf[len]` and `int a[sizeof...(A) == 0 ? 1 : sizeof...(A)]`. Each specialization
evaluates and checks the bound when it is completed.
[#1191](https://github.com/yrashk/ycxx/issues/1191)

Alias templates and function template parameters can use such bounds too:
`template <class A> using bytes = char[sizeof(A)];` and
`template <int M> int f(int (&a)[M + 1]);`. A function parameter's bound is not deduced, so `M`
comes from an explicit argument or another parameter.

### Ref-qualifiers and deleted assignment

Member functions and member templates of class templates can carry `&` and `&&` ref-qualifiers,
as in `T base() &&` next to `const T& base() const&`. Calls choose the overload by the object's
value category, and members defined outside the class keep their qualifier.
[#311](https://github.com/yrashk/ycxx/issues/311)

Class templates at namespace scope can delete their copy assignment on its first in-class
declaration, including with an lvalue or rvalue ref-qualifier. Specializations retain the deleted
overload. [#709](https://github.com/yrashk/ycxx/issues/709) · [#311](https://github.com/yrashk/ycxx/issues/311)

### Friend authority

A class template can grant private access to the class passed as a type argument using
`friend Authority;`. Each specialization grants access to its own authority.
[#689](https://github.com/yrashk/ycxx/issues/689)

## Bases and names inside templates

### Bases

On macOS, programs can use a single nonvirtual, nonpolymorphic base in a primary class template
or a partial specialization, including:

- an alias-selected dependent base
- a value-dependent template argument (`B<T::value>`,
  `conditional_t<!bool(B1::value) || sizeof...(Bn) == 0, B1, …>`)
- a decltype-specifier (`decltype(select<T>())`)
- qualified lookup of its static members

They can also use the bases of explicit specializations.
[#308](https://github.com/yrashk/ycxx/issues/308) · [#1134](https://github.com/yrashk/ycxx/issues/1134)

### Members of a nondependent base

In a class template, and in a member defined outside it, a member of a nondependent base hides a
template parameter of the same name. [#800](https://github.com/yrashk/ycxx/issues/800) An
unqualified name of such a member, as in `load()` or `ex = 1`, uses the current object.
[#1793](https://github.com/yrashk/ycxx/issues/1793)

### The class template's own name

Inside a class template, its own name with template arguments names that specialization:

- in the converting constructor `template <class U> A(const A<U>&)`
- in parameter and return types
- in `A<U>::member`

[#1567](https://github.com/yrashk/ycxx/issues/1567)

### `decltype(e)::`

On macOS, programs can use `decltype(e)::` before a member type or a member, dependent or not
(`typename decltype(pick<Ts...>())::type`), in class members, function bodies and
namespace-scope alias templates. [#1243](https://github.com/yrashk/ycxx/issues/1243)

### Binary operators

A binary operator chooses among the left operand's member operators and the non-member ones
together, so a better non-member wins over a viable member, as in `std::cout << "hello "`.
[#1851](https://github.com/yrashk/ycxx/issues/1851)

The member operators include those a base class declares, unless the derived class hides them,
so `in >> n` works on a `std::istringstream` and an operator inherited from a base works like an
own member. [#2453](https://github.com/yrashk/ycxx/issues/2453)

In a template, an operator on a member access or a call whose operand types are dependent, such as
`a.value == b.value` or `x.base() != y.base()`, also finds operators declared after the template,
including hidden friends, by argument-dependent lookup when it is instantiated. `std::pair`
comparisons and reverse iteration over a `std::map` rely on this.

## Type-trait built-ins

On macOS, programs can use the type-trait built-ins below. The
[Extension guide](../EXTENSIONS.md) describes them.

### Type predicates as `bool` template arguments

These built-ins work on dependent operands as `bool` template arguments or defaults, including
through alias templates:

- `__is_same`
- `__is_reference`
- `__is_const`
- `__is_volatile`
- `__is_array`
- `__is_pointer`
- `__is_function`
- `__is_enum`
- `__is_union`
- `__is_class`
- `__is_object`
- the three member-pointer predicates

[#209](https://github.com/yrashk/ycxx/issues/209)

### Array rank

`__array_rank(T)` counts array dimensions and supports dependent operands in template arguments
and variable-template initializers. [#1082](https://github.com/yrashk/ycxx/issues/1082)

### Constructibility and assignability

`__is_constructible`, `__is_nothrow_constructible` and `__is_trivially_constructible` work for
supported scalar (including pointer-from-pointer-reference), reference, function and `void`
queries, including argument packs in class-template base and variable-template initializer
replay. [Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

`__is_assignable`, `__is_nothrow_assignable` and `__is_trivially_assignable` work for arithmetic
operands, including dependent operands in supported class-template bases and variable-template
initializers. [Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

- `__is_trivially_assignable` also answers for class destinations, so `std::vector<std::string>`
  can be copied, assigned, inserted into and erased from. That includes implicit assignment with
  nontrivial bases or members and in a class-template specialization
  ([#360](https://github.com/yrashk/ycxx/issues/360)).

### Convertibility

`__is_convertible` and `__is_nothrow_convertible` work for:

- arithmetic values
- arithmetic references
- cv `void`
- object and multi-level pointers (derived-to-base, `void*`, qualification conversions, `bool`)
- references to pointers

This includes dependent operands in the same template contexts. `__is_convertible` also follows
user-defined conversions: converting constructors and a class's own non-template conversion
functions, as libycxx's `string_view` constraints use them
([#1717](https://github.com/yrashk/ycxx/issues/1717) for the rest).
[Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

`__reference_converts_from_temporary` and `__reference_constructs_from_temporary` work for
arithmetic and reference-related class operands. [#218](https://github.com/yrashk/ycxx/issues/218)

### Base and layout relations

`__is_base_of` works for known class hierarchies, including private and ambiguous bases. It
accepts dependent operands in supported class-template bases, variable-template initializers,
function template bodies and atomic constraints (concepts and requires-clauses,
nested-requirements inside them included), as libycxx's `std::derived_from` needs. The other
convertibility, assignability, constructibility and destructibility traits defer dependent
operands in constraints too.
[Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

`__builtin_is_virtual_base_of`, `__is_pointer_interconvertible_base_of` and
`__is_layout_compatible` work for known classes, enumerations and other types, including
dependent operands, as libycxx's `<type_traits>` uses them.
[Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

### Class properties

`__is_empty`, `__is_standard_layout`, and `__is_final` accept dependent operands in supported
class-template bases and variable-template initializers. The emptiness query accounts for
inherited data members and `[[no_unique_address]]` members of empty class type.
`__is_trivially_copyable` answers for closure types too, and in function template bodies. Finality queries require complete class operands, including unions and
class template specializations.
[Extension guide](../EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)

## Concepts and constraints

On macOS, programs can use concepts and requires-expressions (including `{ e } noexcept;` and
parameter packs among their parameters) in overload resolution and in choosing partial
specializations. This includes explicit trailing type packs in ordinary constrained function
overloads. Directly named non-dependent primary class specializations with explicit type or value
arguments check constraints. [#908](https://github.com/yrashk/ycxx/issues/908)

### Requires-clauses on class templates and members

On macOS, class templates and class partial specializations accept parenthesized requires-clause
operands joined by `&&` or `||`.

On macOS, members of class templates take trailing requires-clauses. This includes
constructors, prospective destructors and defaulted or deleted special members:

- A member is a candidate only while satisfied.
- The more constrained one wins.
- An ineligible special member does not count for the class's triviality.
- The clause can name a static data member of the class, as in
  `Tuple& operator=(const Tuple&) requires trivial = default;`.
  [#2156](https://github.com/yrashk/ycxx/issues/2156)

[#1417](https://github.com/yrashk/ycxx/issues/1417)

### Substitution and constraint checks

On macOS:

- A failed dependent type requirement can end substitution before later requirements instantiate
  their types. [#1283](https://github.com/yrashk/ycxx/issues/1283)
- When a function template's constraints are checked, an unsatisfied operand of `&&` (a satisfied
  one of `||`) ends the check before the later operands' arguments are instantiated, as in
  `TupleLike<T> && Fits<Seq<tuple_size_v<T>>>`. [#2156](https://github.com/yrashk/ycxx/issues/2156)
- In spec mode, a constraint that calls a concept template parameter cannot make its overload
  more constrained than another constrained function template. Viable constrained overloads can
  still outrank an unconstrained fallback. [#2247](https://github.com/yrashk/ycxx/issues/2247)
- A class template's non-template member with such a requires-clause, `int f() requires
  FromPair<U>`, no longer instantiates the later operands' arguments when its class is
  instantiated and an earlier `&&` operand is not satisfied. [#2170](https://github.com/yrashk/ycxx/issues/2170)
- A fold of concept-ids over a pack can name member types of its elements, as in
  `requires(constructible_from<decay_t<Args>, Args> && ...)`. [#2657](https://github.com/yrashk/ycxx/issues/2657)
- Non-template code outside requires-expression bodies also checks constraints on directly named
  primary namespace variable templates with explicit non-dependent type arguments.
- Directly written namespace alias-template IDs check constraints before expansion in
  non-template code outside requires-expressions when all type arguments are explicit and
  non-dependent. [#1227](https://github.com/yrashk/ycxx/issues/1227)

## Reflection annotations and immediate virtual functions

C++26 reflection annotations on class heads and ordinary function declarations accept constant
payloads and retain their types for compiler consumers.
[#662](https://github.com/yrashk/ycxx/issues/662)

Constant evaluation can dispatch immediate virtual functions on supported completed local
objects. Base reference calls select the final overrider and keep the statically selected default
arguments. Qualification calls the named implementation.
[#1097](https://github.com/yrashk/ycxx/issues/1097)
