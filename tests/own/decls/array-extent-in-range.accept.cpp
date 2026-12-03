using SmallRow = unsigned char[16];
struct Control {
  SmallRow data[32];
};
static_assert(sizeof(Control) == 512);

using Row = unsigned char[1ULL << 32];
struct LargeInRange {
  Row data[(1ULL << 28) - 1];
};
static_assert(sizeof(LargeInRange) == ((1ULL << 28) - 1) * (1ULL << 32));

struct Empty {};
struct LargeEmptyArray {
  Empty a[1ULL << 28];
  [[no_unique_address]] Empty b;
};
static_assert(sizeof(LargeEmptyArray) == (1ULL << 28) + 1);

template <unsigned long long N>
struct TemplateControl {
  SmallRow data[N];
};
static_assert(sizeof(TemplateControl<32>) == 512);

template <unsigned long long N>
struct TemplateLarge {
  Row data[N];
};
static_assert(sizeof(TemplateLarge<(1ULL << 28) - 1>) == ((1ULL << 28) - 1) * (1ULL << 32));

template <unsigned long long N>
concept valid_int_array = requires { sizeof(int[N]); };

static_assert(valid_int_array<16>);
static_assert(!valid_int_array<1ULL << 61>);

template <unsigned long long N>
concept valid_row_array = requires { sizeof(Row[N]); };

static_assert(valid_row_array<16>);
static_assert(!valid_row_array<1ULL << 32>);
