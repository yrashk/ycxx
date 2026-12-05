// A template-id whose name ordinary lookup finds nothing or only functions for names only the
// function templates argument-dependent lookup adds ([temp.names]/3, [temp.arg.explicit]) (#1766).
namespace n {
struct S {};
}
int g(int);
int non_template() { return g<long>(1); } //! error
int undeclared_name() { return missing<int>(n::S{}); } //! error
void f(int);
void f(double);
void overloads() { f<int>(1); } //! error
