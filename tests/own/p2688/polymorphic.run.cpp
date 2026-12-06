// STDOUT-CHECKS: matching-virtual-shapes pointer-patterns exact-and-cast-patterns
// P2688R6 §7 and the post "Pattern Matching for C++29": declaration patterns on polymorphic class
// subjects use a dynamic_cast, and a pointer is matched through its nullable projection.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx polymorphic patterns need dynamic_cast (#1924)
// STDOUT: 12.57 6.00 unknown
// STDOUT: null circle rectangle shape
// STDOUT: exact cast none
#include <cstdio>
#include <numbers>
#include <stdexcept>

struct Shape {
  virtual ~Shape() = default;
};
struct Circle : Shape {
  double r = 2;
  double radius() const { return r; }
};
struct Rectangle : Shape {
  double width() const { return 2; }
  double height() const { return 3; }
};
struct Triangle : Shape {};

double compute_area(const Shape& shape) {
  return match (shape) {
    case const Circle& c => std::numbers::pi * c.radius() * c.radius();
    case const Rectangle& r => r.width() * r.height();
    case _ => throw std::invalid_argument("unknown shape");
  };
}

void draw_shape(Shape* shape) {
  match (shape) {
    case {} => std::printf("null ");
    case { Circle& circle } => std::printf("circle%s ", circle.radius() > 0 ? "" : "?");
    case { Rectangle& } => std::printf("rectangle ");
    case { Shape& unknown } => std::printf("shape%s", &unknown == shape ? "" : "?");
  }
}

int dispatch(auto& value) {
  return match (value) {
    case Circle& circle => circle.radius() > 0 ? 1 : 0;
    case _ => 2;
  };
}

int main() {
  Circle c;
  Rectangle r;
  Triangle t;
  std::printf("%.2f %.2f ", compute_area(c), compute_area(r));
  try {
    compute_area(t);
  } catch (const std::invalid_argument&) {
    std::printf("unknown\n");
  }
  draw_shape(nullptr);
  draw_shape(&c);
  draw_shape(&r);
  draw_shape(&t);
  std::printf("\n");
  std::printf("%s %s %s\n", dispatch(c) == 1 ? "exact" : "?", dispatch(static_cast<Shape&>(c)) == 1 ? "cast" : "?",
              dispatch(static_cast<Shape&>(t)) == 2 ? "none" : "?");
}
