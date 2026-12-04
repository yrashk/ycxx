struct S {
  int a;
  S& operator=(const S&) = default;
  S& operator=(S&&) = default;
};
