template<class T, int Count> constexpr int cells = Count;
int missing = cells<long>;                 //! error: template 'cells' requires an argument for parameter 2
int extra = cells<long, 3, 4>;            //! error: template 'cells' accepts at most 2 arguments, but 3 were supplied
int type_as_value = cells<long, char>;    //! error: argument 2 to template 'cells' must be a constant value
int value_as_type = cells<7, 3>;          //! error: argument 1 to template 'cells' must be a type
int wrong_constant = cells<long, nullptr>; //! error: to a constant expression of type 'int'

template<template<class> class Make, class T> constexpr int bound = sizeof(Make<T>);
template<class First, class Second> struct Pair {};
int wrong_template = bound<Pair, long>;   //! error: template 'Pair' needs an argument for parameter 2, but the receiving parameter does not supply one

template<class T, int Count = 4> constexpr int with_default = Count;
static_assert(with_default<long> == 4);
template<class... T> constexpr int items = sizeof...(T);
static_assert(items<int, short, long> == 3);

template<class T, int Count> struct Grid {};
Grid<long, 3, 4>* wrong_grid;             //! error: template 'Grid' accepts at most 2 arguments, but 3 were supplied

template<unsigned char Value> struct Byte {};
Byte<42> valid_byte;
Byte<256> narrow_byte;                    //! error: cannot be converted from 'int' to a constant expression of type 'unsigned char'

namespace sample {
template<class T, int Count> struct Grid {};
template<class T> concept Candidate = true;
}
auto qualified_grid = sample::Grid<long, 3, 4>{}; //! error: template 'Grid' accepts at most 2 arguments, but 3 were supplied
static_assert(sample::Candidate<7>);     //! error: argument 1 to template 'Candidate' must be a type

template<class T> concept Candidate = true;
static_assert(Candidate<7>);              //! error: argument 1 to template 'Candidate' must be a type

template<template<class, int> class Build>
using MissingInTemplate = Build<int>;     //! error: template 'Build' requires an argument for parameter 2
