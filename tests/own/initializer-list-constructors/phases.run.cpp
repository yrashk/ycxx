// [over.match.list]/1: list-initialization of a class first considers its initializer-list
// constructors, with the whole list as one std::initializer_list<E> argument (/1.1); only when
// none is viable do the elements become arguments of all constructors (/1.2). `{}` with a
// default constructor value-initializes ([dcl.init.list]/3.5) (#329).
#include <initializer_list>

using Size = decltype(sizeof 0);

struct Bag {
  Size count = 0;
  double sum = 0;
  int how = 0;
  Bag() : how(1) {}
  Bag(Size n, double value) : count(n), sum(double(n) * value), how(2) {}
  Bag(std::initializer_list<double> values) : count(values.size()), how(3) {
    for (double v : values) sum += v;
  }
};

// No default constructor: `{}` is an empty initializer_list.
struct Only {
  Size count = 99;
  Only(std::initializer_list<int> values, int extra = 0) : count(values.size() + Size(extra)) {}
};

struct Point { int x, y; };

// The list's elements do not convert to `Point`, so the elements are the arguments.
struct Names {
  int how = 0;
  Names(std::initializer_list<Point>) : how(1) {}
  Names(int, int) : how(2) {}
};

// Nested lists initialize class elements of the backing array.
struct Polygon {
  int sides = 0;
  int last_y = 0;
  Polygon(std::initializer_list<Point> points) : sides(int(points.size())) {
    for (const Point& p : points) last_y = p.y;
  }
};

Bag returned() { return {1.0, 2.0, 3.5}; }
double total(Bag b) { return b.sum; }
int count(std::initializer_list<int> values) { return int(values.size()); }

struct Holder {
  Bag member;
  Holder() : member{4.0, 5.0} {}
};

int main() {
  Bag direct{1.5, 2.5};
  if (direct.how != 3 || direct.count != 2 || direct.sum != 4.0) return 1;
  Bag copied = {3, 4};
  if (copied.how != 3 || copied.count != 2 || copied.sum != 7.0) return 2;
  Bag parenthesized(3, 4);
  if (parenthesized.how != 2 || parenthesized.count != 3 || parenthesized.sum != 12.0) return 3;
  Bag empty{};
  if (empty.how != 1 || empty.count != 0) return 4;
  Bag empty_copy = {};
  if (empty_copy.how != 1) return 5;
  Only only{};
  if (only.count != 0) return 6;
  Only three{1, 2, 3};
  if (three.count != 3) return 7;
  Names names{1, 2};
  if (names.how != 2) return 8;
  Names points{{1, 2}, {3, 4}};
  if (points.how != 1) return 9;
  Polygon triangle{{0, 0}, {1, 0}, {0, 7}};
  if (triangle.sides != 3 || triangle.last_y != 7) return 10;
  if (returned().how != 3 || returned().sum != 6.5) return 11;
  if (total({1.0, 1.0, 1.0, 1.0}) != 4.0) return 12;
  Holder holder;
  if (holder.member.how != 3 || holder.member.sum != 9.0) return 13;
  Bag* heap = new Bag{2.0, 2.0, 2.0};
  const bool heap_ok = heap->how == 3 && heap->count == 3;
  delete heap;
  if (!heap_ok) return 14;
  if (count({4, 5, 6}) != 3 || count({}) != 0) return 15;
  return 0;
}
