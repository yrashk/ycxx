# The language: types, declarations, expressions

This guide lists the core language that ycxx compiles today: types, declarations, statements,
expressions, lambdas, constant evaluation and preprocessing. It also covers GNU extensions and
built-in functions.

Many facts below describe programs on macOS. A section or paragraph that says so applies on macOS
unless a fact in it names another platform.

## Types, arrays and pointers

On macOS, programs can use:

- the fundamental integer, character and floating types, pointers, arrays, references and
  enumerations, including opaque declarations of named enums in their namespaces;
- `float`, `double` and `long double` with literals, arithmetic, comparisons and conversions
  giving Clang's results bit for bit, and passing and returning them (classes of floating
  members included) by Clang's calling convention;
- equality and ordering of pointers to matching complete arrays whose elements differ in
  `const` or `volatile` qualification;
- pointers and references to arrays of unknown bound, and template partial specializations
  that match unknown-bound array types ([#222](https://github.com/yrashk/ycxx/issues/222));
- equality and inequality between `std::nullptr_t` values and between a `std::nullptr_t`
  value and a pointer ([#199](https://github.com/yrashk/ycxx/issues/199)).

On macOS, comparisons and conditional expressions involving object pointers and `void` pointers
combine the pointee qualifiers. One with an unscoped enumeration and an integer promotes the
enumeration. [#1833](https://github.com/yrashk/ycxx/issues/1833)

The C++23 optional `std::float32_t` and `std::float64_t` types are available in spec and GCC
compatibility modes. Include `<stdfloat>` for the aliases, or use `f32` and `f64` literals. These
types work in constant expressions, arithmetic, explicit conversions and ordinary function calls.
Their formats are binary32 and binary64. Each has its own type identity for overload resolution.
[#351](https://github.com/yrashk/ycxx/issues/351)

## Statements

On macOS, statements include:

- `switch`;
- labels and `goto`, including jumps past vacuous initialization;
- declarations in conditions, including `if constexpr`;
- init-statements in `if` and `switch`;
- range-based `for` with optional init-statements.

On macOS, ranges can be arrays or classes with member `begin` and `end` or free `begin` and `end`
found by argument-dependent lookup.

`template for` supports enumerating lists and packs and destructuring arrays and records with
public data members. In `spec` and `gcc` modes, it also accepts supported class ranges whose
iterator distance can be evaluated at compile time. Member `begin` and `end` or argument-dependent
lookup supply the endpoints. Each element has its own scope.
[#325](https://github.com/yrashk/ycxx/issues/325)

On hosted x86-64 Linux, compile and link with `ycxx cxx -fopenmp=experimental` to use standalone
`#pragma omp parallel` with an optional positive decimal `num_threads` literal. Its body can be
a block, an expression statement, or a selection or iteration statement. A parallel region can
call ordinary free functions, including definitions in separately compiled objects. Include
`<omp.h>` for team and parallel level inquiries and to adjust the current task's thread request
or active-level limit. The runtime reads numeric `OMP_NUM_THREADS` lists and `OMP_MAX_ACTIVE_LEVELS`.
Use `omp_get_wtime()` on the same thread to measure elapsed seconds and `omp_get_wtick()`
to query the timer's resolution in seconds.
The same mode supports combined `parallel for` with static scheduling and an optional integer
addition reduction. A positive decimal chunk size selects cyclic distribution of chunks.
An invariant upper bound can use integer addition, subtraction, and parentheses, as in `i < n - 1`.
Use `schedule(dynamic)` to let workers claim chunks as they finish, optionally with a positive
decimal chunk size. An increasing combined loop can advance by an invariant signed `int`, such
as `i += stride`. Add `ordered` to the loop directive and place `#pragma omp ordered` before the
block that needs to run in iteration order.
Specify automatic `int`, `float`, or `double` variables in a `private` list on `parallel`, `for`,
or `parallel for` to give each implicit task its own storage during the construct.
Use `single copyprivate` to broadcast private scalar or pointer values and `scope reduction`
to combine contributions from the current team. A standalone `parallel` region can contain
another standalone `parallel` region. The active-level limit and `OMP_THREAD_LIMIT` still apply.
On standalone `for`, `lastprivate(i)` copies the final index to the predeclared shared `int`
variable `i` after the loop.
Use `reduction(+:sum)` on a standalone `for` to add the team's partial sums to an enclosing
`int` object or referent at the implicit barrier. In spec mode, `original(private)` explicitly
selects the case where each implicit task has its own original object.
Use `#pragma omp atomic compare` with an `if` or conditional assignment for signed `int`
extrema or an equality update with a literal replacement. `fail(acquire)` selects the memory
order when the comparison fails.
Use `#pragma omp masked` to select the current team's primary thread, or `filter(1)` to select
rank 1 when it exists. The supported filters are signed decimal `int` values.
[Experimental host coverage](../design/openmp-host-coverage.md)

## Functions, overloading and lookup

The facts in this section apply on macOS.

### Functions and default arguments

Functions support default arguments, recursion, operator overloading and calls through pointers.

An out-of-class definition of an ordinary member function can add defaults. Calls after
that definition see the added defaults together with the ones declared in the class.

Default arguments that depend on template parameters are instantiated only when a call uses
them. This holds for function templates, member function templates, and members and
constructors of class templates, including virtual functions.

Member defaults and exception specifications of classes and class templates (including member
templates of ordinary classes, [#1607](https://github.com/yrashk/ycxx/issues/1607)) can refer to
members declared later in the class.

### Overload ranking

Overload resolution ranks pointer conversions as the draft does. A conversion that does not turn a
pointer into `bool` beats one that does, the nearest base class wins, and of two sequences that
differ only in an added qualification the less qualified target wins. So `f(void*)` and
`f(const void*)`, or `f(bool)` and `f(const void*)`, resolve for an `int*` argument, and
`std::cout << &i` prints the address ([#1852](https://github.com/yrashk/ycxx/issues/1852)).
Pointers to members do not convert implicitly to a base's member or to `bool` yet
([#411](https://github.com/yrashk/ycxx/issues/411)).

### Argument-dependent lookup and operators

- Unqualified calls can find and rank functions in associated namespaces, including those of
  class template type arguments in ordinary calls.
- A call with explicit template arguments, such as `get<0>(t)` or `use_facet<F>(loc)`, finds the
  function template by argument-dependent lookup even when no template of that name is visible
  ([#1766](https://github.com/yrashk/ycxx/issues/1766)).
- Ordinary free binary operators use argument-dependent lookup, including associated base
  namespaces.
- Dependent binary operators on classes, class template specializations included, also find
  associated nonmember candidates and hidden friends at instantiation
  ([#2186](https://github.com/yrashk/ycxx/issues/2186)).
- Unary operators, prefix increment and compound assignments can find hidden friends by
  argument-dependent lookup.
- Nonmember operators can be called explicitly by name, including with namespace qualification.
- A class object with a conversion function to an arithmetic type works with the built-in
  arithmetic, comparison, bitwise and shift operators, as in `w == 0` or `c + 1`
  ([#2392](https://github.com/yrashk/ycxx/issues/2392)). Unary, pointer and enumeration forms
  are [#2415](https://github.com/yrashk/ycxx/issues/2415).

[#219](https://github.com/yrashk/ycxx/issues/219)

### Conversions to a reference parameter

An argument of another type converts to a temporary that a `const T&` or `T&&` parameter binds
to, also when the argument is an lvalue. With both overloads, `T&&` wins, so
`std::vector<std::string>::push_back("hello")` moves the new string in. The converting
constructors of class template specializations, and constructor templates, take part in
overload resolution. [#2129](https://github.com/yrashk/ycxx/issues/2129)

- A conversion function returning `int&` leaves an `int&&` parameter overload nonviable.
  The same rule applies when the conversion returns a related class lvalue.
  [#2841](https://github.com/yrashk/ycxx/issues/2841)
- A selected conversion function returning `const int&&` leaves an `int&&` parameter overload
  nonviable in `spec` and `gcc` modes. In `clang` mode the call diagnoses the rejected binding.
  [#2957](https://github.com/yrashk/ycxx/issues/2957)
- A reference can bind directly to a same-bound array through pointer qualification. An
  `int*[3]` array can bind to a reference to `const int* const[3]`, and a temporary array
  can have its lifetime extended. [#2935](https://github.com/yrashk/ycxx/issues/2935)

### Subscript and call operators

A class's `operator[]` takes a C++23 subscript list (`m[i, j]`, `m[]`, `m[args...]`). Static
`operator[]` and `operator()` work, also on temporaries.
[#296](https://github.com/yrashk/ycxx/issues/296)

`x->m` on a class object calls its `operator->` until the result is a pointer: iterators,
smart-pointer-like classes, and a chain of classes that each return the next. Data members,
member function calls, `x->operator T()` and `x->~T()` all go through it, as does constant
evaluation with a `constexpr operator->`.
[#2150](https://github.com/yrashk/ycxx/issues/2150)

Postfix `x++` and `x--` on a class or enumeration call its `operator++(int)` or `operator--(int)`,
member or free, so standard iterators such as `std::vector<T>::iterator` model the iterator
concepts. [#3215](https://github.com/yrashk/ycxx/issues/3215)

### Braced arguments and overload selection

- Overloaded free functions can take braced arguments for scalar parameters and for aggregates
  whose fields the list initializes, including pointers, enumerations, nested lists and classes
  such as `std::string`.
- A class with an initializer-list constructor competes for a braced argument, so
  `f({1, 2, 3})` picks `f(std::vector<int>)` over `f(Two)` when `Two` takes two `int`s. With two
  elements, both are viable and the call is ambiguous, as in GCC and Clang.
  [#231](https://github.com/yrashk/ycxx/issues/231)
- A class template specialization such as `std::pair`, or a class with constructor templates,
  takes a braced argument by the constructor its list-initialization selects. So
  `m.insert({4, Counted(40)})` works on a `std::map`.
  [#231](https://github.com/yrashk/ycxx/issues/231)
- A function template takes a braced argument too. `count({1, 2, 3})` deduces `T` for
  `count(std::initializer_list<T>)` from the elements, and `take<int>({})` passes `{}` to a
  `const T&`. A `const T (&)[N]` or `T (&&)[N]` parameter deduces `T` and `N`, so
  `std::to_array({1, 2, 3})` works. Other parameters do not deduce from a list, as in GCC and
  Clang. [#231](https://github.com/yrashk/ycxx/issues/231),
  [#3717](https://github.com/yrashk/ycxx/issues/3717)
- `for (int x : {1, 2, 3})` and `auto il = {5, 6};` deduce `std::initializer_list<int>`; the
  elements must have one type. [#3717](https://github.com/yrashk/ycxx/issues/3717)
- A reference initialized from `{}` or from several elements binds a temporary of its referenced
  type, so `const int& r = {}` reads 0.
- A braced argument to a known function can initialize a class temporary for a reference
  parameter, including `const std::initializer_list<int>&` with libycxx.
- Member function calls take braced arguments as free functions do: `b.f({1, 2})`,
  `b[{1, 2}]`, `b({1, 2})` and `v.push_back({1, 2.0})`. A member with no overloads also takes a
  designated list, as in `a.add({.kind = 2})`.
  [#1786](https://github.com/yrashk/ycxx/issues/1786)
- A braced list initializes a class through its initializer-list constructor first, so
  `std::vector<double> v{1.5, 2.5}` holds two elements, and `std::vector<int> v{3, 4}` holds
  3 and 4, not three 4s. A by-value `std::initializer_list<E>` of any element type takes a braced
  list too. [#329](https://github.com/yrashk/ycxx/issues/329)
- A pointer or reference target type can select a free or static member overload.
- A function can take `std::initializer_list<E>` or another class template specialization by
  value even when nothing else uses that specialization, including an uncalled member or
  constructor. [#2165](https://github.com/yrashk/ycxx/issues/2165)

### Language linkage

Namespace function definitions can inherit C language linkage from a matching earlier
declaration. This includes definitions written inside their namespace and qualified definitions
outside it. [#426](https://github.com/yrashk/ycxx/issues/426),
[#455](https://github.com/yrashk/ycxx/issues/455)

A single `extern "C"` or `extern "C++"` declaration gives an ordinary namespace `const`
variable the linkage and definition rules of a written `extern` storage specifier.
[#942](https://github.com/yrashk/ycxx/issues/942)

## Function types and noexcept

Ordinary function pointers and references preserve concrete `noexcept` type identity. A
nonthrowing function can be used where the corresponding potentially throwing type is expected.
The unary `noexcept` operator checks whether calls and constructions can throw. Member function
template specializations preserve bare `noexcept` in their function types.
[#729](https://github.com/yrashk/ycxx/issues/729)

Ordinary constructor declarations and definitions check that their concrete exception
specifications agree.

An explicit specialization of a namespace function template checks its exception specification
against the primary after substitution. A different specification is diagnosed on the
specialization's declaration. [#2148](https://github.com/yrashk/ycxx/issues/2148)

Function templates, member function templates and members of class templates, constructors
included, substitute a dependent exception specification when it is needed. A function
template's condition can use the nonthrowing construction and assignment traits for arithmetic
types and supported written class move operations.
[#713](https://github.com/yrashk/ycxx/issues/713) [#828](https://github.com/yrashk/ycxx/issues/828) [#1762](https://github.com/yrashk/ycxx/issues/1762) [#218](https://github.com/yrashk/ycxx/issues/218)

A lambda's noexcept-specifier, including one that depends on an enclosing template's
parameters, is part of its call operator's type. [#807](https://github.com/yrashk/ycxx/issues/807)

## Constructors and special members

Spec and Clang modes diagnose indirect cycles between delegating constructors. GCC mode
diagnoses direct self-delegation and accepts indirect cycles. [#1751](https://github.com/yrashk/ycxx/issues/1751)

### explicit and constraints

Constructors and constructor templates, in classes and class templates, can be `explicit` or
`explicit(condition)`. A condition that depends on a constructor template's own parameters is
evaluated after deduction. Constructor templates check their `requires` constraints.
[#715](https://github.com/yrashk/ycxx/issues/715) [#1398](https://github.com/yrashk/ycxx/issues/1398)

### Mem-initializer pack expansions

Mem-initializers can expand packs, as in:

- `value(static_cast<A&&>(args)...)`;
- `value{args...}`;
- base-class packs such as `Bs(x)...` or `Leaf<Is, Ts>(x)...`.

They work alongside pack expansions in class template base-specifier lists
(`struct Derived : Bases...`).
[#1400](https://github.com/yrashk/ycxx/issues/1400) [#1645](https://github.com/yrashk/ycxx/issues/1645)
[#1267](https://github.com/yrashk/ycxx/issues/1267)

### constexpr constructors

Both targets support `constexpr` constructors in class definitions and plain out-of-class
definitions for runtime construction. Ordinary in-class constructor declarations support bare
`explicit`. Eligible inline constructors link across separate objects on both targets.

### Defaulted special members

A class or class template can explicitly default these members as their first declarations in
the class:

- its default, copy and move constructors;
- its copy and move assignment operators;
- its nonvirtual destructor.

Nontrivial ones run each base's and member's own operation, and work in constant evaluation.

Outside the class, a non-union class with no bases, no virtual functions and only scalar members
can default the same members. Local classes and defaulting outside the class for other classes
are not done.
[#157](https://github.com/yrashk/ycxx/issues/157) · [#1096](https://github.com/yrashk/ycxx/issues/1096)

### Implicit copy assignment

On macOS, programs can use implicit copy and move assignment, which assign each base and member
with its own operator, an array element by element, also in class templates and local classes.
[#360](https://github.com/yrashk/ycxx/issues/360)

## new and delete

The facts in this section apply on macOS unless they name another platform.

### Single objects

- Ordinary scalar `new` and single-object `delete` work for integral, floating-point and pointer
  objects, including cv-qualified objects.
- Scalar allocation uses the global Itanium allocation functions.
- Single objects of class type, also in templates and with placement `new`, are constructed by
  `new` with each form of initialization and destroyed by `delete`, except through a virtual
  destructor.
- `new` of a class aligned above `__STDCPP_DEFAULT_NEW_ALIGNMENT__` (16) calls
  `operator new(std::size_t, std::align_val_t)` with its size and alignment, and `delete` calls
  `operator delete(void*, std::size_t, std::align_val_t)`. A throwing constructor releases the
  storage through `operator delete(void*, std::align_val_t)`, as GCC and Clang do. Such a
  class's own allocation functions, placement `new` of it and a virtual destructor are not
  supported yet. [#2149](https://github.com/yrashk/ycxx/issues/2149) · [#293](https://github.com/yrashk/ycxx/issues/293)

On Linux, when the initializer throws, scalar or class, the storage is released before the
exception propagates ([#1135](https://github.com/yrashk/ycxx/issues/1135)). On arm64 Darwin the
exception still terminates the program ([#1930](https://github.com/yrashk/ycxx/issues/1930)).

### Arrays

Syntax checking also covers one-dimensional scalar `new T[n]` and `delete[] p`. Unary `noexcept`
accounts for the selected global array allocation function.

On arm64 macOS and Linux x86-64, functions can default- or value-initialize one-dimensional
integral, floating-point and ordinary pointer arrays with any integer bound no wider than `size_t`, evaluated at
run time. A bound whose array would exceed `SIZE_MAX` bytes, or a negative one, asks the
allocator for `SIZE_MAX` bytes, as Clang does; `std::bad_array_new_length` is
[#1878](https://github.com/yrashk/ycxx/issues/1878).

The allocation returns the original address. `delete[] p` releases it through the unsized global
deallocator, including for zero-length arrays. Arrays of classes and array cookies are not
supported yet (#293).

### Explicit calls to allocation functions

- The usual aligned scalar allocation and deallocation signatures support explicit calls with
  `std::align_val_t`.
- Written nonthrowing global scalar and array overloads with a final `const Tag&` support
  explicit calls, including `std::nothrow_t` and user-defined class tags.
- The usual global `operator new[]` and `operator delete[]` signatures support explicit calls
  and typed address selection.
- The four written C++26 non-allocating placement functions support explicit calls, including
  in constant expressions.

### Runtime placement new

Runtime placement `new` supports integral, floating-point and ordinary pointer objects with one
placement argument and a visible written reserved allocation function.

- `new (std::nothrow) T` and `new (std::nothrow) T[n]` call the nothrow allocation functions and
  yield null, without initializing anything, when they fail.
- On targets with landing pads, a throwing initializer's cleanup reuses the evaluated by-value
  class placement arguments. Nontrivial argument objects stay alive through the cleanup call
  and are destroyed afterward during unwinding ([#2558](https://github.com/yrashk/ycxx/issues/2558)).
- A new-placement can pass several arguments to a user-declared global placement allocation
  function, for a single object or a scalar array. When the initializer throws, its matching
  placement deallocation function receives the storage and the same arguments
  ([#1135](https://github.com/yrashk/ycxx/issues/1135)).
- For a single object, the global cleanup can be a function template. Its template arguments
  can be deduced or defaulted. Spec mode calls the cleanup when exactly one function matches the
  placement parameter types and satisfies its constraints
  ([#2987](https://github.com/yrashk/ycxx/issues/2987)).

### Class-specific allocation functions

A class can declare its own `operator new` and `operator delete`, which are static members even
without `static`. They can be templates or carry constraints. `new T` and `delete p` of a class
type use them, from the class or a base, before the global ones. `::new` and `::delete` skip
them.
- A new-placement's arguments follow the size.
- A throwing constructor releases the storage through the class's matching deallocation function.
- With both `operator delete(void*)` and `operator delete(void*, std::size_t)`, `delete` calls
  the one without the size. Selecting a deleted deallocation function is ill-formed.
- In a member function, an unqualified `operator new(n)` or `operator delete(p)` calls the
  class's own, as other names are found in the class first.
- Explicit calls such as `Base::operator new(n)` and `Base::operator delete(p)` use qualified
  lookup. A placement allocation must select a placement deallocator when it has a match.
  [#2719](https://github.com/yrashk/ycxx/issues/2719)
- A virtual destructor's deleting entry, which a `delete` compiled by GCC or Clang calls,
  releases the storage through the class's own `operator delete`.

The remaining allocation work covers destroying `operator delete`, `delete` through a virtual
destructor in ycxx code, class arrays, and the class-specific and placement forms for classes
aligned above 16 bytes.
[#931](https://github.com/yrashk/ycxx/issues/931) · [#293](https://github.com/yrashk/ycxx/issues/293)

[#293](https://github.com/yrashk/ycxx/issues/293) · [#854](https://github.com/yrashk/ycxx/issues/854)

## Namespaces and declarations

On macOS, programs can use:

- namespaces, nested (`namespace a::b`) and inline ones, including namespaces inside inline
  namespaces with inline namespaces of their own;
- typedefs and aliases, including function type and function pointer aliases with qualified
  return types;
- `using` declarations and directives;
- named function-pointer declarations with qualified return types;
- qualified names in grouped declarators, also in parameters (`const N::B (&table)[K]`) and
  class members (`N::S(x);`) ([#1722](https://github.com/yrashk/ycxx/issues/1722));
- unnamed function-pointer parameters.

A block-scope `using N::E;` makes `E` available as a qualifier in `E::member`.
[#953](https://github.com/yrashk/ycxx/issues/953)

On macOS, parenthesized direct initialization works from functional conversions such as
`S b(S(1));` and `Holder h(Tag(n), 2);`. This includes an additive expression inside a grouped
operand as in `Holder h(Tag(n), Tag(n + 1));`, and a conversion with several operands as in
`T t(S(input, n));`.
[#769](https://github.com/yrashk/ycxx/issues/769) · [#813](https://github.com/yrashk/ycxx/issues/813) ·
[#3820](https://github.com/yrashk/ycxx/issues/3820)

## Named module interfaces

- Compile an import-free `export module example;` interface to an object with
  `ycxx cxx -c example.cppm -o example.o`. Ordinary namespace functions and statically initialized
  namespace objects can use `export`, including inside an export block.
- A partition can use the same forms supported for its interface or implementation unit.
  Its declarations use the containing module's symbol names.
- Put the source of a primary interface and an ordinary importer in the same
  project target or compiler invocation. A top-level `import example;` makes supported exported
  namespace functions visible after the import. This covers ordinary functions with builtin parameter and
  return types. An export from an inline namespace also participates in lookup in its
  enclosing namespace. [#2852](https://github.com/yrashk/ycxx/issues/2852) ·
  [#3960](https://github.com/yrashk/ycxx/issues/3960)
- Use `export import example;` in a configured source primary interface to make
  the supported namespace functions from `example` visible to its importers. Keep the
  source of every dependency in the same configuration. An ordinary `import example;`
  exposes those functions to the importing interface and its same-module implementation
  units. [#2892](https://github.com/yrashk/ycxx/issues/2892)
- Put a `module example;` implementation unit in the same configuration as its
  primary interface. It can define the primary's public functions and call supported ordinary
  functions with module linkage from that interface. [#2892](https://github.com/yrashk/ycxx/issues/2892)
- An ordinary implementation unit can load its compiled primary with `-fmodule-file` or a
  project's `module_files` configuration. The interface records the supported declarations and
  which functions already have definitions. Version 1 interfaces remain usable for explicit imports.
  [#3947](https://github.com/yrashk/ycxx/issues/3947)
- A module interface can use `export using library::Complete;` for an externally linked concept
  from a header in its global module fragment. The name is usable in that interface. Importing
  concept definitions follows in [#2893](https://github.com/yrashk/ycxx/issues/2893).
- `ycxx cxx --precompile example.cppm -o example.ycmi` writes the compiled interface
  for a supported primary source. Compile the provider to `example.o`, then
  build a separate importer with `ycxx cxx -fmodule-file=example=example.ycmi main.cpp example.o -o main`.
  The importer can use the artifact after the provider source has been removed.
  [#2878](https://github.com/yrashk/ycxx/issues/2878)
- A primary interface can ordinarily import another compiled primary interface in this
  function subset. Supply the dependency mapping when building the derived interface and
  when consuming it. Pass every provider object at link time. The same mappings work in a
  native project's `module_files`. Each dependency stays outside the importer’s ordinary
  lookup until the importer names it directly.
  [#3874](https://github.com/yrashk/ycxx/issues/3874)
- Write imports directly in named module purview. Spec mode diagnoses an import introduced by
  including a file there. GCC mode reports it when compiling, and Clang mode permits it.
  [#3130](https://github.com/yrashk/ycxx/issues/3130)

Additional import forms and BMI production are tracked in [#319](https://github.com/yrashk/ycxx/issues/319).
Header units and `import std;` are tracked in [#320](https://github.com/yrashk/ycxx/issues/320).

## Attributes and GNU extensions

The facts in this section apply on macOS unless they name another platform.

### GNU markers and keyword spellings

Programs can use the leading GNU `__extension__` marker on declarations and class members, as
glibc writes it on `typedef struct`, `extern` functions, members and C-linkage blocks. The marker
also accepts a cast-expression operand, as in glibc's `<assert.h>`.
[#1913](https://github.com/yrashk/ycxx/issues/1913)

Programs can also use the GNU alternate keyword spellings `__inline`, `__inline__`, `__const`,
`__volatile__`, `__signed__`, `__asm__` and their siblings.
[#791](https://github.com/yrashk/ycxx/issues/791) · [#1904](https://github.com/yrashk/ycxx/issues/1904)

They can use GNU `__typeof(e)` and `__typeof__(e)`, the type of `e` without a reference, and the
empty dynamic exception specification `throw ()`, which means `noexcept`, as glibc's `<math.h>`
does. [#2117](https://github.com/yrashk/ycxx/issues/2117)

### Attributes, qualifiers and type-trait built-ins

Programs can use:

- `[[…]]` attributes;
- the GNU attributes and `asm` labels the macOS SDK's headers use;
- the GNU pointer qualifiers glibc uses;
- the type-trait built-ins libycxx's headers use (`__is_same`, `__remove_cv`, …);
- the `__builtin_coro_*` built-ins of `<coroutine>`: a `std::coroutine_handle` resumes, destroys
  and reads the promise of a coroutine that GCC or Clang compiled, and `std::noop_coroutine()`
  works.

An attribute list with a namespace prefix uses unqualified names, as in
`[[using vendor: opt(1), debug]]`. Parenthesize a lambda call used as a subscript index, as in
`values[([] { return 0; }())]`, to keep its opening bracket separate from the subscript's.

`__is_destructible`, `__is_nothrow_destructible`, and `__is_trivially_destructible` give true
for references, scalars, enumerations, and bounded arrays of destructible types. They give false
for cv `void`, function types, and arrays of unknown bound. A complete class or class template
specialization is destructible unless its destructor is deleted, defined as deleted, private or
protected; the nothrow and trivial forms follow the destructor's exception specification and
triviality.

See [docs/EXTENSIONS.md](../EXTENSIONS.md).

### 128-bit integers

The 128-bit integer types `__int128` and `unsigned __int128` (with `__SIZEOF_INT128__`) work in
constant evaluation and in native code on both targets. Their division, remainder and floating
conversions call the compiler runtime (`__divti3` and its siblings). macOS's system library
provides these functions, and a Linux link takes them from libgcc or compiler-rt.
[#1172](https://github.com/yrashk/ycxx/issues/1172)

### `__PRETTY_FUNCTION__`

`__PRETTY_FUNCTION__` in ordinary namespace-scope function bodies gives a static,
NUL-terminated spelling. A function template includes the canonical arguments of its
specialization, as needed by libycxx's type comparisons.
[#1361](https://github.com/yrashk/ycxx/issues/1361)

## Literals

### String literals

Both targets support UTF-16, UTF-32 and wide string literals (`u`, `U` and `L`), including:

- raw strings;
- constant evaluation;
- initialization of matching character arrays.

[#288](https://github.com/yrashk/ycxx/issues/288) · [#1117](https://github.com/yrashk/ycxx/issues/1117)

### User-defined literals

Both targets support cooked integer and floating-point user-defined literals through
namespace-scope operators with `unsigned long long` and `long double` parameters, including
constant evaluation. A matching cooked operator takes precedence over a raw operator. A raw
numeric operator receives the numeric spelling up to the suffix through a `const char*`.
Digit separators and exponent signs are preserved. [#3227](https://github.com/yrashk/ycxx/issues/3227)
Cooked string operators take a pointer to a const code unit of the matching encoding and a
`size_t` length that excludes the terminating null. Raw strings and adjacent concatenation
use the same call form. String literal operator template selection remains tracked in
[#289](https://github.com/yrashk/ycxx/issues/289).
[#2202](https://github.com/yrashk/ycxx/issues/2202)

### Binary resources with #embed

Both targets support `#embed` and `__has_embed` with the standard parameters.
[#125](https://github.com/yrashk/ycxx/issues/125)

## Placeholder types

### auto and decltype(auto)

On macOS, programs can use placeholder types:

- `auto` and `decltype(auto)` variables (`const auto&`, `auto*`, `auto&&`);
- deduced and trailing return types, in templates too;
- `Concept auto` in ordinary block variables with an `= expression` initializer, with a prior
  unqualified type concept;
- abbreviated function templates (`int f(auto x)`, `Concept auto`, `Concept<int> auto`,
  `auto... xs`) at namespace scope, as member functions and as constructors, also of class
  templates and defined outside the class, with Clang's and GCC's names.

[#286](https://github.com/yrashk/ycxx/issues/286)

On macOS, a function template's trailing `decltype` can name a dependent call, member call or
operator. It is found by argument-dependent lookup where it is instantiated, with Clang's and
GCC's names. Member function templates, also of class templates, can too, so the algorithms
that compare through `std::less<>`, such as `std::max` and `std::max_element`, work. A
`static_cast<T&&>` operand still gets GCC's name in every mode. A member function's trailing
return type can use `this` and the class's earlier members (`-> decltype(base + a)`,
`-> decltype(m(a))`).
[#1884](https://github.com/yrashk/ycxx/issues/1884), [#1893](https://github.com/yrashk/ycxx/issues/1893),
[#2181](https://github.com/yrashk/ycxx/issues/2181), [#2182](https://github.com/yrashk/ycxx/issues/2182)

### auto(x) and auto{x}

Single-expression `auto(x)` and `auto{x}` perform decay-copy of scalars, pointers and classes,
including array and function decay, also with dependent operands in requires-expressions.

Concrete constant template arguments can use braced conversions such as `Tag<auto{7}>` and
integer-literal-led parenthesized conversions such as `Tag<auto(7)>`.
[#286](https://github.com/yrashk/ycxx/issues/286)

### Related template features

- Non-type template parameters can have enumeration types
  ([#774](https://github.com/yrashk/ycxx/issues/774)).
- Non-type template parameters can have defaults that depend on earlier parameters through
  concept-ids, variable template-ids and conditionals over them, as in `std::ranges::subrange`
  ([#1779](https://github.com/yrashk/ycxx/issues/1779)).
- Function-template bodies can defer supported dependent operands to instantiation, and a
  function template whose signature holds a dependent variable-template-id or its negation
  compiles to an object ([#773](https://github.com/yrashk/ycxx/issues/773)).
- C++26 pack indexing selects an element of a pack: a type with `T...[I]`, and a function
  parameter or a non-type template argument with `t...[I]`, also in `decltype` and in
  signatures ([#297](https://github.com/yrashk/ycxx/issues/297)).

## Lambdas

The facts in this section apply on macOS.

### Lambdas in function bodies

Lambdas in function bodies support:

- captures by copy and by reference;
- capture-defaults;
- `this` and `*this`;
- init-captures;
- `mutable`;
- conversion to a pointer to function;
- generic lambdas (`auto` parameters);
- template lambdas (`[]<class T>`, `[]<class... U>(U... xs)`);
- front-attribute syntax before the parameter list, including after a template-head requires-clause;
- closures passed to and called from function templates.

Closure types get Clang's names ([#1856](https://github.com/yrashk/ycxx/issues/1856)). An
enclosing constant named for its value needs no capture, also when its initializer depends on a
template parameter ([#1826](https://github.com/yrashk/ycxx/issues/1826)). Under a capture-default
it is still a constant, in generic lambdas and in templates
([#2783](https://github.com/yrashk/ycxx/issues/2783)).

### Lambdas outside function bodies

Programs can use:

- lambdas in the initializers of namespace-scope variables, static data members (of class
  templates too) and variable templates;
- lambdas in constraints and declaration-scope `static_assert` conditions
  ([#2201](https://github.com/yrashk/ycxx/issues/2201));
- lambdas in default arguments of non-template namespace-scope functions
  ([#2210](https://github.com/yrashk/ycxx/issues/2210));
- lambdas in defaults written on non-template member functions inside ordinary class definitions
  ([#2236](https://github.com/yrashk/ycxx/issues/2236));
- constexpr lambdas, except captures by reference
  ([#338](https://github.com/yrashk/ycxx/issues/338));
- captureless lambdas that read enclosing scalar constants and scalar members of supported record
  constants in non-odr-uses, and constexpr lambdas that explicitly copy-capture supported trivial
  records ([#1447](https://github.com/yrashk/ycxx/issues/1447), [#1694](https://github.com/yrashk/ycxx/issues/1694));
- lambdas in `decltype` and other unevaluated operands of alias-declarations, alias templates,
  member aliases of class templates and function declarators, except a function template's
  ([#1269](https://github.com/yrashk/ycxx/issues/1269)).

## Coroutines

Programs can write coroutines ([#318](https://github.com/yrashk/ycxx/issues/318)) as functions,
member functions, function templates, lambdas and generic lambdas, with:

- `co_await`, `co_yield` and `co_return`;
- the promise's `await_transform`, and member or non-member `operator co_await`;
- `await_suspend` returning `void`, `bool` or a `coroutine_handle`, the last a guaranteed tail
  call, so symmetric transfer runs in constant stack;
- the global `operator new` and `operator delete` for the frame;
- frames that GCC- and Clang-compiled code resumes and destroys, and the reverse.

A move-eligible local or parameter named in `co_return` is passed to `promise.return_value`
as an xvalue. [#2691](https://github.com/yrashk/ycxx/issues/2691)

A promise's own `operator new` and `operator delete` allocate and release the frame: the
`operator new` that takes the coroutine's arguments after the size when there is one. When the
promise declares `get_return_object_on_allocation_failure`, the allocation must not throw (the
global one is `operator new(std::size_t, const std::nothrow_t&)`), and a null frame makes the
coroutine return that function's result without running.

A lambda's closure is passed to its promise's constructor, as the draft says and GCC does;
`-fcompat=clang` leaves it out, as Clang does.

Not yet: a function parameter pack among a coroutine's parameters
([#2685](https://github.com/yrashk/ycxx/issues/2685)); exceptions inside a coroutine, which
terminate for now.

## Casts and conversions

The facts in this section apply on macOS.

Programs can use:

- casts, including `static_cast<T&&>` from a compatible object lvalue;
- runtime `static_cast` downcasts of object pointers, lvalue references and base xvalues through
  accessible, unambiguous nonvirtual base paths;
- `sizeof`/`alignof` (classes included);
- direct-member `offsetof` for ordinary standard-layout classes;
- `decltype`;
- calls through pointers to functions.

Named `const_cast` changes cv-qualification on matching ordinary pointer types and on scalar,
class and array glvalues while retaining the original address. A class prvalue cast to `T&&`
names its materialized temporary.

Named `reinterpret_cast` converts between object and function pointers, between pointers and
pointer-width integers, and between object glvalues of different types, in templates too.

A standalone `decltype(e)` can name the target of a parenthesized or braced functional cast.
A template can use `decltype(value / factor){}` to value-initialize the result type.

Qualified functional casts check access to aliases and typedefs declared directly in an ordinary
class. A statement that can be a declaration is one: `N::T(x);` declares `x`. In a template,
`s::value_t<I> v(x);` declares `v` when the alias template names a dependent member type.

[#711](https://github.com/yrashk/ycxx/issues/711) · [#199](https://github.com/yrashk/ycxx/issues/199) ·
[#216](https://github.com/yrashk/ycxx/issues/216) · [#248](https://github.com/yrashk/ycxx/issues/248)

## Constant evaluation

### The interpreter

On macOS, constant evaluation runs on ycxx's own interpreter. It supports:

- `constexpr`;
- `consteval`;
- `constinit`;
- `static_assert`;
- `if consteval`.

Errors explain why something is not constant. Native objects can omit eligible private static
constexpr helpers used only by the constant-evaluated arms.
[#1174](https://github.com/yrashk/ycxx/issues/1174)

A constant expression can call a non-virtual constexpr member function on a class object it
cannot read, as long as the call reads nothing, as P2280 allows. Such objects are namespace-scope
objects and references that are not usable in constant expressions, such as
`extern const T tok;`, and reference parameters.
[#2140](https://github.com/yrashk/ycxx/issues/2140)

A constant expression can create and use a local of a class with private or protected data
members and default member initializers, such as `std::formatter`.
[#2530](https://github.com/yrashk/ycxx/issues/2530)

On macOS, these also hold:

- Class member assertions are checked when the containing class needs completion
  ([#257](https://github.com/yrashk/ycxx/issues/257)).
- Scalar `&&`, `||` and `?:` expressions keep scalar reference-argument temporaries alive until
  the end of the full-expression on each executed path
  ([#902](https://github.com/yrashk/ycxx/issues/902)).
- Ordinary virtual calls dispatch on a completed fieldless local object with implicit default
  construction, including through its single public nonvirtual base. The final overrider must
  be constexpr and defined before evaluation
  ([#322](https://github.com/yrashk/ycxx/issues/322)).
- A constant evaluation can bypass a block-scope static aggregate
  ([#872](https://github.com/yrashk/ycxx/issues/872)).
- Scalar enumeration values work in constexpr variables, calls, casts and switch conditions
  ([#262](https://github.com/yrashk/ycxx/issues/262)).

### consteval

The facts in this section apply on macOS.

Ordinary namespace-scope `consteval` definitions with neither static locals nor closures can
supply compile-time results without requiring a native function body.
[#1006](https://github.com/yrashk/ycxx/issues/1006)

Nonvirtual `consteval` member functions and function template specializations with the same body
restrictions also link without a native definition when used only in constant evaluation.
[#1097](https://github.com/yrashk/ycxx/issues/1097)

Ordinary nonvirtual member calls with void or supported integral and enum results use immediate
evaluation, including eligible flat local records as receivers.
[#1175](https://github.com/yrashk/ycxx/issues/1175)

`consteval` constructors work, including the implicit conversion libycxx's comparison categories
use for their literal `0` operand. `constexpr` and `consteval` constructors of classes without
bases or class-typed fields evaluate at compile time.
[#102](https://github.com/yrashk/ycxx/issues/102)

### Aggregates and class members

The facts in this section apply on macOS.

- A flat static constexpr aggregate member initialized with `T{...}` has addressable storage
  and runtime field access. Direct-list braces also work for aggregates of public integral
  fields in namespace-scope classes without bases
  ([#262](https://github.com/yrashk/ycxx/issues/262)).
- Inline static integral, pointer, and supported floating-point members can use constant direct
  and copy lists in those classes, including fixed arrays of those types
  ([#964](https://github.com/yrashk/ycxx/issues/964)).
- Constant expressions can read non-mutable integral and enumeration fields of flat
  namespace-scope constexpr aggregates
  ([#862](https://github.com/yrashk/ycxx/issues/862) · [#876](https://github.com/yrashk/ycxx/issues/876)).
- A default member initializer in a flat constexpr aggregate can directly read an earlier
  integral or enumeration field ([#895](https://github.com/yrashk/ycxx/issues/895)).
- Constant expressions can read integral and enumeration fields of a flat aggregate temporary,
  such as `Limits{42}.quota` ([#900](https://github.com/yrashk/ycxx/issues/900)).
- Class-template static constexpr members can use these reads in their initializers
  ([#991](https://github.com/yrashk/ycxx/issues/991)).
- Constant expressions can iterate over a named local array of flat aggregate records
  initialized with braced lists for their integral or enumeration fields
  ([#1642](https://github.com/yrashk/ycxx/issues/1642)).
- Constant expressions can also initialize, read and write fixed one-dimensional scalar arrays
  in supported named automatic aggregates, and return, copy and store records with fixed scalar
  array fields ([#1140](https://github.com/yrashk/ycxx/issues/1140)).
- Constant evaluation handles objects with base classes, class members, array members and
  reference members, local arrays of such records, and copies of any of their subobjects: a
  record passed by value, copied in a mem-initializer, or assigned to an array element
  ([#1140](https://github.com/yrashk/ycxx/issues/1140), [#2033](https://github.com/yrashk/ycxx/issues/2033),
  [#1685](https://github.com/yrashk/ycxx/issues/1685)). A constructor body, a later
  mem-initializer or a default member initializer can read a member initialized before it
  ([#1870](https://github.com/yrashk/ycxx/issues/1870)), and an element initializer of a local
  array can read an earlier element ([#2066](https://github.com/yrashk/ycxx/issues/2066)).
- A constant expression can return a named empty or flat aggregate and use the result,
  including an initialized fixed-size `char` member array
  ([#975](https://github.com/yrashk/ycxx/issues/975)).

### Arrays and addresses

Both targets support typed constant addresses and reads within named namespace-scope constexpr
arrays of supported scalar types, including arithmetic on saved pointers just past a nested row.
[#111](https://github.com/yrashk/ycxx/issues/111)

A block-scope `constexpr` array of scalars can be initialized from a braced list, including a
pack expansion, and used in later constant expressions of its function.
[#1860](https://github.com/yrashk/ycxx/issues/1860)

A block-scope `static constexpr` array, and a `constexpr` character array initialized by a string
literal, can be used in later constant expressions of its function, including from a lambda.
[#1901](https://github.com/yrashk/ycxx/issues/1901)

On macOS, namespace-scope `constexpr` pointers to `void` can retain scalar and array element
addresses. [#330](https://github.com/yrashk/ycxx/issues/330)

### Variables without an initializer

A `constexpr` variable without an initializer is accepted when its class type is
const-default-constructible, and its value is usable in constant expressions.
[#1825](https://github.com/yrashk/ycxx/issues/1825)

### Name-independent variables

Automatic variables named `_` can be declared more than once in the same block. Each
declaration runs its own initializer. After a second declaration, a reference or simple
capture of `_` in that scope is ambiguous. An inner block can introduce its own binding.
[#2290](https://github.com/yrashk/ycxx/issues/2290)

## Built-in functions

The facts in this section apply on macOS unless they name another platform.

### Addresses and control flow

`__builtin_addressof`, used by libycxx's `std::addressof`, bypasses overloaded `operator&`. It
supports runtime addresses and constant expressions such as a scalar global's address.

`__builtin_launder`, used by libycxx's `std::launder`, returns its object-pointer operand with
the same type and address, at run time and in constant expressions. In `-fcompat=clang` the
pointee must be complete. [#2951](https://github.com/yrashk/ycxx/issues/2951)

`__builtin_unreachable`, used by libycxx's `std::unreachable`, ends a path in a `[[noreturn]]` or
value-returning function; reaching it in a constant expression is an error.
[#330](https://github.com/yrashk/ycxx/issues/330)

`__builtin_constant_p` reports whether it can prove a scalar or string operand constant without
executing it. [#1065](https://github.com/yrashk/ycxx/issues/1065)

`__builtin_LINE()` reports the presumed line, including the call site of an omitted ordinary
function argument. [#327](https://github.com/yrashk/ycxx/issues/327)

`__builtin_return_address(n)` and `__builtin_frame_address(n)`, used by libycxx's
`<stacktrace>`, read the return address or frame record `n` frames up, on arm64 macOS and on
x86-64 and arm64 Linux. The level is a constant from 0 to 65535; GCC accepts a larger one.
[#2097](https://github.com/yrashk/ycxx/issues/2097)

### Checked arithmetic

The checked add, subtract and multiply builtins (`__builtin_add_overflow` and its siblings)
take operands of any integer, character, `bool` or unscoped enumeration type and a writable
integer destination other than `bool`, each up to 64 bits. They store the exact result
converted to the destination's type and report whether that changed it, in constant
expressions and native code.
[#1077](https://github.com/yrashk/ycxx/issues/1077) [#1636](https://github.com/yrashk/ycxx/issues/1636) [#2597](https://github.com/yrashk/ycxx/issues/2597)

### Bit counting

- The type-generic `__builtin_ctzg`, `__builtin_clzg`, `__builtin_popcountg` and
  `__builtin_parityg` count the bits of any unsigned integer up to `unsigned __int128`, and
  `__builtin_ffsg` and `__builtin_clrsbg` those of a signed one, in constant expressions and
  native code. `__builtin_ctzg(x, n)` and `__builtin_clzg(x, n)` give the `int` `n` for a zero
  `x`, as libycxx's `std::countr_zero` and `std::countl_zero` use them.
- `__builtin_ctz`, used by libycxx's `<charconv>`, converts its argument to `unsigned int` and
  counts trailing zero bits as an `int` ([#1479](https://github.com/yrashk/ycxx/issues/1479)).
- `__builtin_clzll` converts its argument to `unsigned long long` and counts leading zero bits
  as an `int` in constant expressions and native code
  ([#1539](https://github.com/yrashk/ycxx/issues/1539)).
- `__builtin_clz` provides the same count for a nonzero argument converted to `unsigned int`
  ([#1654](https://github.com/yrashk/ycxx/issues/1654)).
- `__builtin_ctzll` does the same for trailing zero bits
  ([#1564](https://github.com/yrashk/ycxx/issues/1564)).

### Floating classification and bit casts

`__builtin_isnan`, `__builtin_issignaling` and `__builtin_signbit` classify a `float`, `double`
or `long double` (binary64, x87 or binary128) in constant expressions, and in native code on the
targets ycxx generates code for.

`__builtin_isinf`, `__builtin_isfinite`, `__builtin_isnormal` and `__builtin_fpclassify` classify
the same types, and `__builtin_isgreater`, `__builtin_isgreaterequal`, `__builtin_isless`,
`__builtin_islessequal`, `__builtin_islessgreater` and `__builtin_isunordered` compare them without
promotion beyond their common type, as libycxx's `<cmath>` uses them.
[#1625](https://github.com/yrashk/ycxx/issues/1625)

`__builtin_bit_cast` converts between the binary32 and binary64 types and the unsigned integers
of their width, and an x87 or binary128 `long double` to and from a 16-byte class of unsigned
members. [#1997](https://github.com/yrashk/ycxx/issues/1997)
[#1911](https://github.com/yrashk/ycxx/issues/1911)
[#1824](https://github.com/yrashk/ycxx/issues/1824)

`__builtin_bit_cast` also converts to and from classes whose members are integers or arrays of
them, such as `<charconv>`'s byte view of a floating value, and from a `bool` or an object pointer
(the pointer only at run time). [#1875](https://github.com/yrashk/ycxx/issues/1875)
[#328](https://github.com/yrashk/ycxx/issues/328)

`__builtin_bit_cast` preserves the representation of `int` and `unsigned int` scalars, including
through libycxx's `std::bit_cast`. [#1531](https://github.com/yrashk/ycxx/issues/1531)

`__builtin_convertvector(e, T)` parses in templates, such as `<simd>`'s discarded vector
branches, but ycxx has no GNU vector types to convert yet, so a use with known types is an error.
[#2785](https://github.com/yrashk/ycxx/issues/2785)
[#2800](https://github.com/yrashk/ycxx/issues/2800)

### String and memory functions

`__builtin_strlen`, used by libycxx's exception headers, scans character storage in constant
expressions and native code. [#531](https://github.com/yrashk/ycxx/issues/531)

These built-ins, used by libycxx's `<cstring>`, string searches and containers, call the C
library's functions at run time:

- `__builtin_memchr`
- `__builtin_memcmp`
- `__builtin_memcpy`
- `__builtin_memmove`
- `__builtin_memset`
- `__builtin_strchr`
- `__builtin_strpbrk`
- `__builtin_strrchr`
- `__builtin_strstr`

`__builtin_strcmp` does the same for libycxx's runtime `type_info` comparisons.
`__builtin_memchr` and `__builtin_memcmp` also search and compare character arrays in constant
expressions.
[#248](https://github.com/yrashk/ycxx/issues/248) [#1093](https://github.com/yrashk/ycxx/issues/1093)
[#1092](https://github.com/yrashk/ycxx/issues/1092) [#1170](https://github.com/yrashk/ycxx/issues/1170)

The `<math.h>` built-ins that libycxx's `<cmath>`, `<complex>` and `<valarray>` use, such as
`__builtin_acosf`, `__builtin_acosl`, `__builtin_sqrt`, `__builtin_frexpl` and `__builtin_lroundl`,
call the C library's `float`, `double` and `long double` functions at run time.
[#1615](https://github.com/yrashk/ycxx/issues/1615) [#1625](https://github.com/yrashk/ycxx/issues/1625)

### Allocation

`__builtin_operator_new` and `__builtin_operator_delete`, used by libycxx's `std::allocator`,
call the replaceable global `operator new` or `operator delete` their arguments select,
including one the program replaces, at run time.
[#1681](https://github.com/yrashk/ycxx/issues/1681)

### Atomics

The GNU `__atomic_*` built-ins libycxx's streams and locales use work on naturally aligned 1-,
2-, 4- and 8-byte integers and enumerations, and on pointers. A pointer's add and subtract forms
count bytes, as in GCC and Clang, and its AND, OR and XOR forms are refused, as in Clang
([#2630](https://github.com/yrashk/ycxx/issues/2630)). They cover:

- loads, stores and exchange;
- compare-exchange;
- add, subtract, AND, OR and XOR;
- fences;
- the `__ATOMIC_*` orders.

They work as LSE atomics on arm64 macOS and as locked instructions on Linux x86-64. On arm64
Linux they are checked the same way, without code generation yet. `__GCC_ATOMIC_*_LOCK_FREE` is
predefined on every target.
[#328](https://github.com/yrashk/ycxx/issues/328) [#1293](https://github.com/yrashk/ycxx/issues/1293)
[#2004](https://github.com/yrashk/ycxx/issues/2004)

`__has_unique_object_representations` answers for scalars and complete trivially copyable
classes, and `__builtin_clear_padding` zeroes a trivially copyable object's padding bits, as GCC
and Clang do. libycxx's `std::atomic` uses both to decide which types need their padding cleared.
[#328](https://github.com/yrashk/ycxx/issues/328)

## Structured bindings

Local bindings can copy or alias scalar-element arrays, including multidimensional arrays. They
can also copy or alias classes and class template specializations and bind to their public,
addressable data members, including array and reference members. The members may come from one
base class, as in `struct D : B {}`. Bit-fields do not bind yet.

- Tuple-like types bind through `std::tuple_size`, `std::tuple_element` and `get`: a member `get`
  template first, otherwise `get<i>(e)` found by argument-dependent lookup. This covers
  `std::pair`, `std::array`, and the elements of `std::map` and `std::unordered_map`.
  `std::tuple` ([#329](https://github.com/yrashk/ycxx/issues/329),
  [#340](https://github.com/yrashk/ycxx/issues/340)) does not compile yet.
- A range-based `for` can declare bindings: `for (auto& [key, value] : pairs)`.
- In a template or generic lambda, an initializer of dependent type binds at instantiation.

[#285](https://github.com/yrashk/ycxx/issues/285)

## Preprocessing

Translation phase 4 supports:

- includes;
- object-like and function-like macros;
- GNU named variadic parameters (`rest...`) and the `, ## __VA_ARGS__` comma elision, which
  Linux headers use;
- conditionals;
- `_Pragma`;
- the predefined macros.

`ycxx cxx -E` preprocesses explicit header-unit imports using the configured include search
paths and command-line options. Imported macro definitions are available after the import.
With a macro-reconstructed angle header name, spec mode ignores boundary whitespace.
GCC mode keeps a leading space, and Clang mode keeps a leading and trailing space.
With a whitespace-only operand, GCC mode searches for a one-space filename in `__has_include`,
rejects the include, and emits an empty quoted import during preprocessing. Clang mode uses a
one-space filename for all three operations. [#3949](https://github.com/yrashk/ycxx/issues/3949)

Spec and Clang modes reconstruct an angle header name such as `import HEADER(unit);` where
`HEADER(name)` expands to `<name.h>`. For this form GCC mode retains ordinary angle tokens
and leaves the header macro state inactive. A complete operand such as
`import <unit.h>;` activates the header macros in every mode.
[#3945](https://github.com/yrashk/ycxx/issues/3945)

Clang mode compares active definitions in pairs and can expand imported function-like macros
quietly when their replacement tokens match by spelling or by parameter position.
Spec and GCC modes check parameter spellings.
A written macro redefinition checks those spellings in every mode.
[#3992](https://github.com/yrashk/ycxx/issues/3992)

Compiling declarations from header units is tracked in [#320](https://github.com/yrashk/ycxx/issues/320).

### Targets and system headers

- `ycxx cxx -E --target=x86_64-linux-gnu` selects Linux macros and resource headers.
- On native x86-64 Linux it also searches glibc's multiarch include path and preprocesses
  glibc's `<stdio.h>`.
- `<stdarg.h>` supplies `va_list` and its macros on both targets.
- On Linux, direct `<float.h>` and `<limits.h>` provide the target's numeric limits.
- On native Linux, glibc's `<stdint.h>` and the pinned libycxx's hosted `<cstdint>`,
  `<cinttypes>`, and `<inttypes.h>` compile.
- A Darwin target can use the configured SDK or one selected by `SDKROOT`.
- Cross-target builds can also supply target headers with `-I` or `-isystem`.
- When no target `<stdint.h>` is available, `<cstdint>` uses compiler predefines.

### Include directory flags

- `-nostdinc` omits the automatic include directories and keeps the explicit ones.
- `-nostdinc++` omits only the automatic libycxx source and generated include directories.

[#251](https://github.com/yrashk/ycxx/issues/251) · [#997](https://github.com/yrashk/ycxx/issues/997) ·
[#475](https://github.com/yrashk/ycxx/issues/475) · [#657](https://github.com/yrashk/ycxx/issues/657) ·
[#664](https://github.com/yrashk/ycxx/issues/664) · [#690](https://github.com/yrashk/ycxx/issues/690)

## C library calls

On macOS, programs can call `extern "C"` functions from libSystem, including `printf` with
integers, characters, floating values, pointers and strings as arguments. They can also use the
SDK `<math.h>`'s built-ins:

- `__builtin_fabs`
- `__builtin_inf`
- `__builtin_huge_val`
- `__builtin_nan`
