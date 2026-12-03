// #1721: a default template argument that a redeclaration adds after the point of use is not
// available there ([temp.param]/12), whichever way the name is reached: qualified, or through a
// using-declaration ([namespace.udecl]).
namespace source { template <class> struct Box {}; }
namespace imported { using source::Box; }
source::Box<>* a;    //! error: the template arguments do not match the parameters of 'Box'
imported::Box<>* b;  //! error: the template arguments do not match the parameters of 'Box'
namespace source { template <class T = int> struct Box; }
source::Box<>* c;
imported::Box<>* d;
int main() {}
