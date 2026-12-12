// #2989: [temp.variadic]/5 requires an unexpanded pack in the braced pattern.
struct Box { int value; };

template<int... Is>
void missing() {
    Box boxes[1]{{1}...}; //! error
}
