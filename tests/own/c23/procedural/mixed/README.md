# Two C23 objects called from C++26

The C library defines its minimum and maximum functions in separate translation
units. The C++ consumer uses the same declarations through C language linkage.
It checks the full array, a positive subrange and a negative singleton. A passing
run prints nothing and returns zero. Exit codes 1 through 4 identify the failing
call in source order.

Run from this directory with GCC 16 or Clang 23. Each run compiles both C files
as C23 and links their objects into the C++26 program.

```sh
check_range() (
    set -eu
    out=$(mktemp -d) || exit 1
    trap 'rm -rf "$out"' EXIT
    "$1" -std=c23 -c minimum.c -o "$out/minimum.o" || exit 1
    "$1" -std=c23 -c maximum.c -o "$out/maximum.o" || exit 1
    "$2" -std=c++26 consumer.cpp "$out/minimum.o" "$out/maximum.o" -o "$out/consumer" || exit 1
    "$out/consumer"
)
check_range gcc-16 g++-16 &&
check_range clang-23 clang++-23
```
