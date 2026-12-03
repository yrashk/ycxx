// ycxx.org/try: geo, a 2-D geometry toolkit: vectors and matrices over any Scalar (double, or a
// 16.16 fixed-point type with its own operators), polygons, a convex hull, and an ASCII canvas
// that draws a rotated star with its hull. Tables and checks are computed at compile time.
//   ycxx cxx geometry.cpp -o geometry && ./geometry
//   g++ -std=c++26 geometry.cpp -o geometry-gcc && ./geometry-gcc
// Watch it rebuild (#1990). In one terminal:
//   ycxx cxx --watch --trace-engine=interactive geometry.cpp -o geometry
// and in another, edit and save:
//   - the frame `Canvas::show` prints: that function is compiled again, of about 130;
//   - the star in `make_star`: both of its instantiations (double and Fixed) are compiled again;
//   - `sine`, a consteval function: sum fewer terms (`n < 4`), and the static_asserts on the
//     table fail at once; the watcher shows the same with `-fsyntax-only`, without linking.
// expect-output: star: 10 points, area 44.08, perimeter 42.40; hull: 5 points, area 85.60
#include <compare>
#include <concepts>
#include <cstdio>

namespace geo {

// ---------------------------------------------------------------------------------------------
// Numbers

template <typename T>
concept Scalar = requires(T a, T b) {
  a + b;
  a - b;
  a * b;
  a / b;
  a < b;
  T{};
};

// 16.16 fixed point: exact, deterministic arithmetic with its own operators.
struct Fixed {
  int raw = 0;
  static constexpr int one = 1 << 16;

  static constexpr Fixed of(double d) { return Fixed{static_cast<int>(d * one + (d < 0 ? -0.5 : 0.5))}; }
  constexpr double to_double() const { return static_cast<double>(raw) / one; }

  friend constexpr Fixed operator+(Fixed a, Fixed b) { return Fixed{a.raw + b.raw}; }
  friend constexpr Fixed operator-(Fixed a, Fixed b) { return Fixed{a.raw - b.raw}; }
  friend constexpr Fixed operator*(Fixed a, Fixed b) {
    return Fixed{static_cast<int>((static_cast<long long>(a.raw) * b.raw) / one)};
  }
  friend constexpr Fixed operator/(Fixed a, Fixed b) {
    return Fixed{static_cast<int>((static_cast<long long>(a.raw) * one) / b.raw)};
  }
  constexpr auto operator<=>(const Fixed&) const = default;
  constexpr bool operator==(const Fixed&) const = default;
};

static_assert(Scalar<double> && Scalar<int> && Scalar<Fixed>);
static_assert(!Scalar<const char*>);
static_assert(Fixed::of(1.5) * Fixed::of(2.0) == Fixed::of(3.0));
static_assert(Fixed::of(1.0) / Fixed::of(4.0) == Fixed::of(0.25));
static_assert(Fixed::of(-2.5) < Fixed::of(0.5));

constexpr double to_double(double d) { return d; }
constexpr double to_double(Fixed f) { return f.to_double(); }

template <Scalar T>
constexpr T from_double(double d) {
  if constexpr (requires { T::of(d); }) return T::of(d);
  else return static_cast<T>(d);
}

constexpr double abs(double x) { return x < 0 ? -x : x; }

constexpr double sqrt(double v) {
  if (v <= 0) return 0;
  double x = v > 1 ? v : 1;
  for (int i = 0; i < 60; ++i) x = 0.5 * (x + v / x);
  return x;
}

inline constexpr double pi = 3.14159265358979323846;

// sin(x) by its Taylor series, for |x| <= pi/2.
consteval double sine(double x) {
  double term = x, sum = x;
  for (int n = 1; n < 14; ++n) {
    term *= -x * x / ((2 * n) * (2 * n + 1));
    sum += term;
  }
  return sum;
}

struct SineTable {
  double quarter[91];  // sin of 0..90 degrees
};

consteval SineTable make_sines() {
  SineTable t{};
  for (int d = 0; d <= 90; ++d) t.quarter[d] = sine(d * pi / 180);
  return t;
}

inline constexpr SineTable sines = make_sines();

// sin and cos of whole degrees, from the quarter-wave table.
constexpr double sin_deg(int degrees) {
  int d = degrees % 360;
  if (d < 0) d += 360;
  if (d <= 90) return sines.quarter[d];
  if (d <= 180) return sines.quarter[180 - d];
  if (d <= 270) return -sines.quarter[d - 180];
  return -sines.quarter[360 - d];
}
constexpr double cos_deg(int degrees) { return sin_deg(degrees + 90); }

static_assert(abs(sin_deg(30) - 0.5) < 1e-12);
static_assert(abs(cos_deg(60) - 0.5) < 1e-12);
static_assert(abs(sin_deg(-90) + 1) < 1e-12);
static_assert(abs(sqrt(2.0) * sqrt(2.0) - 2) < 1e-12);

// ---------------------------------------------------------------------------------------------
// Vectors and matrices

template <Scalar T>
struct Vec2 {
  T x, y;

  friend constexpr Vec2 operator+(Vec2 a, Vec2 b) { return Vec2{a.x + b.x, a.y + b.y}; }
  friend constexpr Vec2 operator-(Vec2 a, Vec2 b) { return Vec2{a.x - b.x, a.y - b.y}; }
  friend constexpr Vec2 operator*(T s, Vec2 v) { return Vec2{s * v.x, s * v.y}; }
  constexpr bool operator==(const Vec2& o) const { return x == o.x && y == o.y; }

  constexpr T dot(Vec2 o) const { return x * o.x + y * o.y; }
  constexpr T cross(Vec2 o) const { return x * o.y - y * o.x; }
  constexpr T length2() const { return dot(*this); }
};

// Points sorted by x, then y.
template <Scalar T>
constexpr bool lexicographic(Vec2<T> a, Vec2<T> b) {
  return a.x < b.x || (!(b.x < a.x) && a.y < b.y);
}

static_assert(Vec2<int>{3, 4}.length2() == 25);
static_assert(Vec2<int>{1, 0}.cross(Vec2<int>{0, 1}) == 1);
static_assert(Vec2<int>{1, 2} + Vec2<int>{3, 4} == Vec2<int>{4, 6});

// A 2-D affine transform: the top two rows of a 3x3 matrix.
template <Scalar T>
struct Mat3 {
  T m[2][3] = {{T{}, T{}, T{}}, {T{}, T{}, T{}}};

  static constexpr Mat3 identity() { return scale(from_double<T>(1), from_double<T>(1)); }
  static constexpr Mat3 scale(T sx, T sy) {
    Mat3 r;
    r.m[0][0] = sx;
    r.m[1][1] = sy;
    return r;
  }
  static constexpr Mat3 translate(T dx, T dy) {
    Mat3 r = identity();
    r.m[0][2] = dx;
    r.m[1][2] = dy;
    return r;
  }
  static constexpr Mat3 rotate(int degrees) {
    const T c = from_double<T>(cos_deg(degrees));
    const T s = from_double<T>(sin_deg(degrees));
    Mat3 r;
    r.m[0][0] = c;
    r.m[0][1] = T{} - s;
    r.m[1][0] = s;
    r.m[1][1] = c;
    return r;
  }

  // Applying a * b applies b first.
  friend constexpr Mat3 operator*(const Mat3& a, const Mat3& b) {
    Mat3 r;
    for (int i = 0; i < 2; ++i) {
      for (int j = 0; j < 3; ++j) {
        T sum = j == 2 ? a.m[i][2] : T{};
        for (int k = 0; k < 2; ++k) sum = sum + a.m[i][k] * b.m[k][j];
        r.m[i][j] = sum;
      }
    }
    return r;
  }

  constexpr Vec2<T> operator()(Vec2<T> p) const {
    return Vec2<T>{m[0][0] * p.x + m[0][1] * p.y + m[0][2], m[1][0] * p.x + m[1][1] * p.y + m[1][2]};
  }

  constexpr T determinant() const { return m[0][0] * m[1][1] - m[0][1] * m[1][0]; }
};

// compose(a, b, c) applies c, then b, then a.
template <Scalar T, typename... Ms>
constexpr Mat3<T> compose(const Mat3<T>& first, const Ms&... rest) {
  return (first * ... * rest);
}

static_assert(Mat3<int>::translate(2, 3)(Vec2<int>{1, 1}) == Vec2<int>{3, 4});
static_assert(compose(Mat3<int>::translate(1, 0), Mat3<int>::scale(2, 2))(Vec2<int>{1, 1}) == Vec2<int>{3, 2});
static_assert(Mat3<int>::rotate(90)(Vec2<int>{1, 0}) == Vec2<int>{0, 1});
static_assert(Mat3<int>::scale(2, 3).determinant() == 6);

// ---------------------------------------------------------------------------------------------
// Polygons

template <Scalar T, int Capacity>
struct Polygon {
  Vec2<T> points[Capacity];
  int size = 0;

  constexpr void add(Vec2<T> p) {
    if (size < Capacity) points[size++] = p;
  }
  constexpr Vec2<T> operator[](int i) const { return points[(i % size + size) % size]; }
  constexpr const Vec2<T>* begin() const { return points; }
  constexpr const Vec2<T>* end() const { return points + size; }

  // Shoelace formula: positive when the points run counterclockwise.
  constexpr T signed_area() const {
    T twice{};
    for (int i = 0; i < size; ++i) twice = twice + (*this)[i].cross((*this)[i + 1]);
    return twice / from_double<T>(2);
  }

  constexpr double perimeter() const {
    double sum = 0;
    for (int i = 0; i < size; ++i) sum += sqrt(to_double(((*this)[i + 1] - (*this)[i]).length2()));
    return sum;
  }

  // Winding number: nonzero inside, also for star polygons.
  constexpr bool contains(Vec2<T> p) const {
    int winding = 0;
    for (int i = 0; i < size; ++i) {
      const Vec2<T> a = (*this)[i], b = (*this)[i + 1];
      const T side = (b - a).cross(p - a);
      if (!(p.y < a.y) && p.y < b.y && T{} < side) ++winding;
      else if (!(p.y < b.y) && p.y < a.y && side < T{}) --winding;
    }
    return winding != 0;
  }

  constexpr Polygon transformed(const Mat3<T>& m) const {
    Polygon out;
    for (const Vec2<T>& p : *this) out.add(m(p));
    return out;
  }
};

struct Box {
  double left, bottom, right, top;
};

template <Scalar T, int N>
constexpr Box bounds(const Polygon<T, N>& poly) {
  const double x = to_double(poly[0].x), y = to_double(poly[0].y);
  Box b{x, y, x, y};
  for (const Vec2<T>& p : poly) {
    if (to_double(p.x) < b.left) b.left = to_double(p.x);
    if (to_double(p.y) < b.bottom) b.bottom = to_double(p.y);
    if (b.right < to_double(p.x)) b.right = to_double(p.x);
    if (b.top < to_double(p.y)) b.top = to_double(p.y);
  }
  return b;
}

// Insertion sort with any comparison: small inputs, no allocation, usable at compile time.
template <typename T, typename Less>
constexpr void sort(T* first, int n, Less less) {
  for (int i = 1; i < n; ++i) {
    const T key = first[i];
    int j = i - 1;
    while (j >= 0 && less(key, first[j])) {
      first[j + 1] = first[j];
      --j;
    }
    first[j + 1] = key;
  }
}

// Andrew's monotone chain: the convex hull, counterclockwise.
template <Scalar T, int N>
constexpr Polygon<T, N> convex_hull(const Polygon<T, N>& poly) {
  Vec2<T> pts[N];
  for (int i = 0; i < poly.size; ++i) pts[i] = poly.points[i];
  sort(pts, poly.size, [](Vec2<T> a, Vec2<T> b) { return lexicographic(a, b); });

  Vec2<T> hull[2 * N];
  int k = 0;
  auto turns_left = [&hull, &k](Vec2<T> p) { return T{} < (hull[k - 1] - hull[k - 2]).cross(p - hull[k - 2]); };
  for (int i = 0; i < poly.size; ++i) {  // lower hull
    while (k >= 2 && !turns_left(pts[i])) --k;
    hull[k++] = pts[i];
  }
  for (int i = poly.size - 2, lower = k + 1; i >= 0; --i) {  // upper hull
    while (k >= lower && !turns_left(pts[i])) --k;
    hull[k++] = pts[i];
  }
  Polygon<T, N> out;
  for (int i = 0; i + 1 < k; ++i) out.add(hull[i]);
  return out;
}

// ---------------------------------------------------------------------------------------------
// Shapes: anything with an area and a name, without virtual functions.

template <typename S>
concept Shape = requires(const S& s) {
  { s.area() } -> Scalar;
  { s.name() } -> std::same_as<const char*>;
};

struct Circle {
  double r;
  constexpr double area() const { return pi * r * r; }
  constexpr const char* name() const { return "circle"; }
};

struct Rect {
  double w, h;
  constexpr double area() const { return w * h; }
  constexpr const char* name() const { return "rect"; }
};

template <int Sides>
struct Regular {
  double radius;
  constexpr double area() const { return 0.5 * Sides * radius * radius * sin_deg(360 / Sides); }
  constexpr const char* name() const { return "regular polygon"; }
};

template <Shape... Shapes>
constexpr double total_area(const Shapes&... shapes) {
  return (0.0 + ... + shapes.area());
}

static_assert(Shape<Circle> && Shape<Rect> && Shape<Regular<6>>);
static_assert(!Shape<Fixed>);
static_assert(abs(Regular<4>{1}.area() - 2) < 1e-12);  // a square of diagonal 2
static_assert(abs(total_area(Rect{2, 3}, Rect{1, 1}) - 7) < 1e-12);

// ---------------------------------------------------------------------------------------------
// Drawing

class Canvas {
 public:
  static constexpr int W = 60, H = 22;

  constexpr Canvas() {
    for (auto& row : cells_)
      for (char& c : row) c = ' ';
  }

  constexpr void plot(int x, int y, char c) {
    if (x >= 0 && x < W && y >= 0 && y < H) cells_[H - 1 - y][x] = c;
  }

  // Bresenham's line.
  constexpr void line(int x0, int y0, int x1, int y1, char c) {
    const int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    const int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
      plot(x0, y0, c);
      if (x0 == x1 && y0 == y1) return;
      const int e2 = 2 * err;
      if (e2 >= dy) err += dy, x0 += sx;
      if (e2 <= dx) err += dx, y0 += sy;
    }
  }

  template <Scalar T, int N>
  constexpr void outline(const Polygon<T, N>& poly, char c) {
    for (int i = 0; i < poly.size; ++i) {
      const Vec2<T> a = poly[i], b = poly[i + 1];
      line(round(a.x), round(a.y), round(b.x), round(b.y), c);
    }
  }

  // Fills the cells whose centres are inside.
  template <Scalar T, int N>
  constexpr int fill(const Polygon<T, N>& poly, char c) {
    int filled = 0;
    for (int y = 0; y < H; ++y) {
      for (int x = 0; x < W; ++x) {
        if (poly.contains(Vec2<T>{from_double<T>(x), from_double<T>(y)})) {
          plot(x, y, c);
          ++filled;
        }
      }
    }
    return filled;
  }

  void show() const {
    std::printf("+");
    for (int x = 0; x < W; ++x) std::printf("-");
    std::printf("+\n");
    for (const auto& row : cells_) std::printf("|%.*s|\n", W, row);
    std::printf("+");
    for (int x = 0; x < W; ++x) std::printf("-");
    std::printf("+\n");
  }

 private:
  template <Scalar T>
  static constexpr int round(T v) {
    const double d = to_double(v);
    return static_cast<int>(d < 0 ? d - 0.5 : d + 0.5);
  }

  char cells_[H][W + 1] = {};
};

}  // namespace geo

// ---------------------------------------------------------------------------------------------
// The program

using geo::Fixed;
using geo::Mat3;
using geo::Polygon;
using geo::Vec2;

// A five-pointed star of the given radii, centred on the origin.
template <geo::Scalar T>
constexpr Polygon<T, 10> make_star(double outer, double inner) {
  Polygon<T, 10> star;
  for (int i = 0; i < 10; ++i) {
    const double r = i % 2 == 0 ? outer : inner;
    const int degrees = 90 + 36 * i;
    star.add(Vec2<T>{geo::from_double<T>(r * geo::cos_deg(degrees)), geo::from_double<T>(r * geo::sin_deg(degrees))});
  }
  return star;
}

// make_star and convex_hull are constexpr: GCC checks the star in a static_assert, such as
//   static_assert(geo::convex_hull(make_star<double>(6, 2.5)).size == 5);
// ycxx's constant evaluator does not copy records into array elements yet (#1685).

int main() {
  const auto star = make_star<double>(6, 2.5);
  const auto hull = geo::convex_hull(star);
  std::printf("star: %d points, area %.2f, perimeter %.2f; hull: %d points, area %.2f\n", star.size,
              star.signed_area(), star.perimeter(), hull.size, hull.signed_area());

  const Fixed fixed_area = make_star<Fixed>(6, 2.5).signed_area();
  std::printf("in 16.16 fixed point the star's area is %.4f (raw %d)\n", fixed_area.to_double(), fixed_area.raw);

  // Turn the star, enlarge it, stretch it for the terminal's tall cells and move it to the middle.
  const auto place = geo::compose(Mat3<double>::translate(30, 11), Mat3<double>::scale(2, 1),
                                  Mat3<double>::rotate(18), Mat3<double>::scale(1.7, 1.7));
  const auto drawn = star.transformed(place);
  const auto drawn_hull = hull.transformed(place);
  const auto [left, bottom, right, top] = geo::bounds(drawn);
  std::printf("drawn between (%.1f, %.1f) and (%.1f, %.1f), turned 18 degrees\n", left, bottom, right, top);

  geo::Canvas canvas;
  const int inside = canvas.fill(drawn, '*');
  canvas.outline(drawn_hull, '.');
  canvas.show();
  std::printf("%d cells inside; shapes total %.2f\n", inside,
              geo::total_area(geo::Circle{1}, geo::Rect{2, 3}, geo::Regular<6>{2}));
  return 0;
}
