// [dcl.link]. Provide the definition in a separate translation unit.
extern "C" int advance(int value, int delta) {
    return value + delta;
}
