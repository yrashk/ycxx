// [basic.scope.scope] Structured binding declarations can also repeat the name _.
void ignore_both() {
    int source[2] = {1, 2};
    auto [_, _] = source;
}
