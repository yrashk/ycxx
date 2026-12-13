// ycxx.org/try: Conway's Game of Life compiled to WebAssembly and drawn on a browser canvas.
//   ycxx cxx --target=wasm32-unknown-unknown -nostdlib -Wl,--no-entry -Wl,--export-dynamic \
//     wasm/life_canvas.cpp -o ~/browser/life.wasm
//   wasm-run ~/browser/life.wasm
// Click cells on the browser canvas to toggle a glider, or click "Save to VM" to bring a frame
// back into ~/browser/.
// expect-wasm-target: wasm32-unknown-unknown wasm64-unknown-unknown
// expect-wasm-invoke: init(); step() == 39
// try-targets: wasm32-unknown-unknown wasm64-unknown-unknown
// try-flags: -nostdlib -Wl,--no-entry -Wl,--export-dynamic
// try-actions: run compile syntax
// try-run: browser-canvas

using u8 = unsigned char;
using u32 = unsigned int;

namespace {

constexpr int W = 96;
constexpr int H = 64;
constexpr int CELLS = W * H;

u8 grid_a[CELLS];
u8 grid_b[CELLS];
u8 age[CELLS];
u32 pixels[CELLS];
int gen_count = 0;

constexpr u32 rgba(u8 r, u8 g, u8 b, u8 a = 255) {
  return u32(r) | (u32(g) << 8) | (u32(b) << 16) | (u32(a) << 24);
}

constexpr u32 palette(u8 cell_age) {
  if (cell_age == 0) return rgba(14, 18, 24);
  if (cell_age == 1) return rgba(255, 168, 52);   // newborn: warm amber
  if (cell_age < 6) return rgba(235, 118, 34);    // young: ycxx orange
  if (cell_age < 16) return rgba(95, 208, 142);   // mature: emerald
  return rgba(111, 168, 255);                     // long-lived: sky blue
}

void set_cell(int x, int y, u8 v) {
  if (x >= 0 && x < W && y >= 0 && y < H) {
    grid_a[y * W + x] = v;
    age[y * W + x] = v ? 1 : 0;
  }
}

void render_pixels() {
  for (int i = 0; i < CELLS; ++i) {
    pixels[i] = palette(grid_a[i] ? age[i] : 0);
  }
}

// Gosper glider gun coordinates (36 live cells).
constexpr int GUN_COORDS[][2] = {
    {1, 5},  {1, 6},  {2, 5},  {2, 6},  {11, 5}, {11, 6}, {11, 7}, {12, 4},
    {12, 8}, {13, 3}, {13, 9}, {14, 3}, {14, 9}, {15, 6}, {16, 4}, {16, 8},
    {17, 5}, {17, 6}, {17, 7}, {18, 6}, {21, 3}, {21, 4}, {21, 5}, {22, 3},
    {22, 4}, {22, 5}, {23, 2}, {23, 6}, {25, 1}, {25, 2}, {25, 6}, {25, 7},
    {35, 3}, {35, 4}, {36, 3}, {36, 4},
};

}  // namespace

extern "C" int width() { return W; }
extern "C" int height() { return H; }
extern "C" u32* framebuffer() { return pixels; }
extern "C" int generation() { return gen_count; }

extern "C" int live_cells() {
  int n = 0;
  for (int i = 0; i < CELLS; ++i) n += grid_a[i] ? 1 : 0;
  return n;
}

extern "C" u32 checksum() {
  u32 h = 2166136261u;
  for (int i = 0; i < CELLS; ++i) {
    h ^= grid_a[i];
    h *= 16777619u;
  }
  return h;
}

extern "C" void init() {
  for (int i = 0; i < CELLS; ++i) {
    grid_a[i] = 0;
    grid_b[i] = 0;
    age[i] = 0;
  }
  gen_count = 0;
  for (const auto& pt : GUN_COORDS) {
    set_cell(pt[0] + 4, pt[1] + 4, 1);
  }
  render_pixels();
}

extern "C" int step() {
  if (gen_count == 0 && live_cells() == 0) init();
  int live = 0;
  for (int y = 0; y < H; ++y) {
    const int ym = (y == 0 ? H - 1 : y - 1) * W;
    const int y0 = y * W;
    const int yp = (y == H - 1 ? 0 : y + 1) * W;
    for (int x = 0; x < W; ++x) {
      const int xm = (x == 0 ? W - 1 : x - 1);
      const int xp = (x == W - 1 ? 0 : x + 1);
      const int n = grid_a[ym + xm] + grid_a[ym + x] + grid_a[ym + xp] +
                    grid_a[y0 + xm] + grid_a[y0 + xp] +
                    grid_a[yp + xm] + grid_a[yp + x] + grid_a[yp + xp];
      const u8 cur = grid_a[y0 + x];
      const u8 next = (n == 3 || (cur && n == 2)) ? 1 : 0;
      grid_b[y0 + x] = next;
      if (next) {
        age[y0 + x] = cur ? (age[y0 + x] < 250 ? u8(age[y0 + x] + 1) : u8(250)) : u8(1);
        ++live;
      } else {
        age[y0 + x] = 0;
      }
    }
  }
  for (int i = 0; i < CELLS; ++i) grid_a[i] = grid_b[i];
  ++gen_count;
  render_pixels();
  return live;
}

extern "C" void on_click(int x, int y) {
  // Stamp a small glider centered on the clicked cell.
  constexpr int GLIDER[5][2] = {{0, -1}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
  for (const auto& d : GLIDER) {
    const int gx = (x + d[0] + W) % W;
    const int gy = (y + d[1] + H) % H;
    set_cell(gx, gy, 1);
  }
  render_pixels();
}
