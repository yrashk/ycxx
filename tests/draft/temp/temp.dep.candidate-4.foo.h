struct foo {
  friend int cat(foo, foo);
};
int dog(foo, foo);
