// FLAGS: -Wunused-variable -Wunused-label

void check(bool flag) {
  int unused_local = 1;  //! warning
  [[maybe_unused]] int marked_local = 2;
  int marked_after [[maybe_unused]] = 3;
  bool used_local = flag;
  {
    int used_local = 4;  //! warning
  }
  if (used_local)
    goto used_label;
unused_label:  //! warning
  ;
used_label:
  ;
  [[maybe_unused]] marked_label:
}

int nested_labels() {
  auto inner = []() {
    goto target;
  target:
    return 2;
  };
target:  //! warning
  return inner();
}
