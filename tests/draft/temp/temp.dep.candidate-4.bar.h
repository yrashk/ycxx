struct bar {
  friend int cat(bar, bar);
};
int dog(bar, bar);
