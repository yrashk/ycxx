// [dcl.attr.grammar]: the prohibition also applies to a later attribute in the list.
void f() {
  [[using vendor: opt(vendor::value, [[]]), vendor::debug]]; //! error: an attribute using-prefix cannot be combined with an explicitly qualified attribute
}
