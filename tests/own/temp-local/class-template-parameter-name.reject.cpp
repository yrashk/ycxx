// [temp.local]/6 prohibits redeclaring a template parameter in its scope.
template<class Type> class Type;                       //! error
template<int Value> class Value {};                    //! error
template<template<class> class Pack> struct Pack {};   //! error

template<class Type> class Box;
template<class Type> class Box {};
template<class Type> class Box<Type*> {};
