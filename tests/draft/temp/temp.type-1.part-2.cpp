#include <type_traits>
void error_handler1();
void error_handler2();
template<class T, void(*err_fct)()> class list { /* ... */ };
list<int,&error_handler1> x1;
list<int,&error_handler2> x2;
list<int,&error_handler2> x3;
list<char,&error_handler2> x4;

static_assert(std::is_same_v<decltype(x2), decltype(x3)>);
static_assert(!std::is_same_v<decltype(x1), decltype(x2)>);
static_assert(!std::is_same_v<decltype(x2), decltype(x4)>);
