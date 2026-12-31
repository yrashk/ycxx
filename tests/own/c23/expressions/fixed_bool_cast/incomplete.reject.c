// N3220 6.5.5 and 6.7.3.4. No declaration supplies a fixed base for this tag.
int bad(int x) {
    return (enum Missing)x;
}
//! error@3:18
//! error[clang]@3:12
