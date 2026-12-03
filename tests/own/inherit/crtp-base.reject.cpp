// #1280: in its own base-clause the class being defined is incomplete
// ([class.derived.general]/2), so it is not its own base, and a base whose instantiation needs
// it complete ([temp.inst]/2) is ill-formed.
struct Self : Self {};  //! error

template <class D> struct HasPlain { D d; };  //! error
struct Plain : HasPlain<Plain> {};

template <class D> struct HasTmpl { D d; };  //! error
template <class I> struct Tmpl : HasTmpl<Tmpl<I>> {};
Tmpl<int> t;

template <class D> struct HasMember { D d; };  //! error
struct Outer { struct Member : HasMember<Member> {}; };

template <class D> struct HasLocal { D d; };  //! error
int main() { struct Local : HasLocal<Local> {}; }
