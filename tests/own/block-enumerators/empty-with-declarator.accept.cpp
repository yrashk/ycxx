// [dcl.pre], [dcl.enum]
void empty_with_declarator() {
  enum {} named{};
  static_assert(__is_enum(decltype(named)));
}
