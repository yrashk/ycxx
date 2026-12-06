constexpr void square(int& value);

struct Pixel {
  int squared;
  int original;
  constexpr Pixel(int value);
};

constexpr Pixel::Pixel(int value) : squared(value), original(squared) {
  square(squared);
}

constexpr void square(int& value) {
  value *= value;
}

constexpr Pixel pixel(4);
static_assert(pixel.squared == 16);
static_assert(pixel.original == 4);
