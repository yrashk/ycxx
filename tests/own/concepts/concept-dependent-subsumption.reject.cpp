// XFAIL: clang Clang 23 ranks the concept-dependent constraints
// XFAIL: gcc GCC 16 lacks concept template parameters
template<template<class> concept C>
concept OnInt = C<int>;

template<template<class> concept C>
concept Refined = true && OnInt<C>;

template<class>
concept Yes = true;

template<class>
concept No = false;

template<template<class> concept C>
constexpr int single() { return 1; }

template<template<class> concept C>
constexpr int single() requires OnInt<C> { return 2; }

static_assert(single<Yes>() == 2);
static_assert(single<No>() == 1);

template<template<class> concept C>
constexpr int choose() { return 1; }

template<template<class> concept C>
constexpr int choose() requires OnInt<C> { return 2; }

template<template<class> concept C>
constexpr int choose() requires Refined<C> { return 3; }

static_assert(choose<No>() == 1);
#if defined(ADDRESS)
using Callback = int (*)();
Callback selected = &choose<Yes>;
#elif defined(CONVERSION)
template<template<class> concept C>
struct Result { int value; };

struct From {
  template<template<class> concept C>
  constexpr operator Result<C>() const requires OnInt<C> { return {2}; }

  template<template<class> concept C>
  constexpr operator Result<C>() const requires Refined<C> { return {3}; }
};

constexpr Result<Yes> selected = From{};
#ifdef CLANG_COMPAT
static_assert(selected.value == 3);
#endif
#elif defined(CLANG_COMPAT)
static_assert(choose<Yes>() == 3);
#else
int ambiguous = choose<Yes>();  //! error
#endif
