// #1143: an explicit specialization named by a qualified name is declared in a namespace that
// encloses the template's ([temp.expl.spec]/2, [dcl.meaning.general]/2.3).
namespace a { template <class T> struct Q {}; }
namespace b {
template <> struct a::Q<int> {}; //! error
template <> struct a::Q<long>; //! error
}
int main() {}
