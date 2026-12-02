// A GCC peer with main and a dynamic initializer, which GCC's -O2 puts in .text.startup.
int ycxx_value();
static int counter;
struct Counted {
  Counted() { ++counter; }
};
Counted counted;
int main() { return ycxx_value() + counter - 4; }
