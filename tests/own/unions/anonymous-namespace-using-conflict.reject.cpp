// [namespace.udecl]/10 and [class.union.anon]/1.
// XFAIL: clang Clang diagnoses the anonymous union member clash when its name is used.
namespace source { int value; }
namespace consumer {
  using source::value;
  static union { int first; int value; }; //! error
}
