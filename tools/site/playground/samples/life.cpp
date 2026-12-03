// ycxx.org/try: life, Conway's Game of Life on a torus. Patterns are written as text, parsed
// and checked at compile time; the simulation runs a glider gun and a few classics, finds which
// of them repeat and with what period, and draws the board.
//   ycxx cxx life.cpp -o life && ./life
//   g++ -std=c++26 life.cpp -o life-gcc && ./life-gcc
// Watch it rebuild (#1990). In one terminal:
//   ycxx cxx --watch --trace-engine=interactive life.cpp -o life
// and in another, edit and save:
//   - `Board::show`'s cell characters: only `show` is compiled again;
//   - the rule in `next_state` (try "HighLife": also born with 6 neighbours, `|| (!alive &&
//     neighbours == 6)`): `next_state` is compiled again, and the rule table that a consteval
//     function fills from it is evaluated again; `step_from` reads the new table unchanged.
// expect-output: blinker: period 2, glider: period 4 (moves 1,1), block: period 1, gun: 36 cells after 0, 41 after 30
#include <cstdio>

namespace life {

// The rule, as a constexpr function of a cell and its live neighbours: B3/S23.
constexpr bool next_state(bool alive, int neighbours) {
  return neighbours == 3 || (alive && neighbours == 2);
}

static_assert(next_state(false, 3) && !next_state(false, 2));
static_assert(next_state(true, 2) && next_state(true, 3) && !next_state(true, 4));

// A rule table, computed once at compile time: index [alive][neighbours].
struct RuleTable {
  bool next[2][9];
};

consteval RuleTable make_rule() {
  RuleTable t{};
  for (int alive = 0; alive < 2; ++alive)
    for (int n = 0; n <= 8; ++n) t.next[alive][n] = next_state(alive == 1, n);
  return t;
}

inline constexpr RuleTable rule = make_rule();

static_assert(rule.next[0][3] && rule.next[1][2] && !rule.next[1][1]);

// ---------------------------------------------------------------------------------------------
// Patterns, written as rows of text: 'O' is alive, anything else is dead, '/' ends a row.

struct Pattern {
  const char* name;
  const char* rows;
};

constexpr int pattern_width(const char* rows) {
  int widest = 0, current = 0;
  for (const char* p = rows; *p; ++p) {
    if (*p == '/') {
      current = 0;
    } else if (++current > widest) {
      widest = current;
    }
  }
  return widest;
}

constexpr int pattern_height(const char* rows) {
  int h = *rows ? 1 : 0;
  for (const char* p = rows; *p; ++p) h += *p == '/';
  return h;
}

constexpr int pattern_cells(const char* rows) {
  int n = 0;
  for (const char* p = rows; *p; ++p) n += *p == 'O';
  return n;
}

inline constexpr Pattern blinker{"blinker", "OOO"};
inline constexpr Pattern glider{"glider", ".O./..O/OOO"};
inline constexpr Pattern block{"block", "OO/OO"};
inline constexpr Pattern gosper_gun{
    "gun",
    "........................O.........../"
    "......................O.O.........../"
    "............OO......OO............OO/"
    "...........O...O....OO............OO/"
    "OO........O.....O...OO............../"
    "OO........O...O.OO....O.O.........../"
    "..........O.....O.......O.........../"
    "...........O...O..................../"
    "............OO......................"};

static_assert(pattern_width(glider.rows) == 3 && pattern_height(glider.rows) == 3);
static_assert(pattern_cells(glider.rows) == 5);
static_assert(pattern_width(gosper_gun.rows) == 36 && pattern_height(gosper_gun.rows) == 9);
static_assert(pattern_cells(gosper_gun.rows) == 36);

// ---------------------------------------------------------------------------------------------
// The board: a torus, so gliders leave one side and come back on the other.

inline constexpr int width = 72;
inline constexpr int height = 36;

class Board {
 public:
  void clear() {
    for (auto& row : cells_)
      for (unsigned char& c : row) c = 0;
  }

  // Places a pattern with its top-left corner at (x, y).
  void place(const Pattern& p, int x, int y) {
    int cx = x, cy = y;
    for (const char* c = p.rows; *c; ++c) {
      if (*c == '/') {
        cx = x;
        ++cy;
        continue;
      }
      set(cx++, cy, *c == 'O');
    }
  }

  bool at(int x, int y) const { return cells_[wrap(y, height)][wrap(x, width)] != 0; }
  void set(int x, int y, bool alive) { cells_[wrap(y, height)][wrap(x, width)] = alive ? 1 : 0; }

  int neighbours(int x, int y) const {
    int n = 0;
    for (int dy = -1; dy <= 1; ++dy)
      for (int dx = -1; dx <= 1; ++dx) n += (dx != 0 || dy != 0) && at(x + dx, y + dy);
    return n;
  }

  int population() const {
    int n = 0;
    for (const auto& row : cells_)
      for (unsigned char c : row) n += c;
    return n;
  }

  // The next generation of `from`, into this board.
  void step_from(const Board& from) {
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) cells_[y][x] = rule.next[from.at(x, y) ? 1 : 0][from.neighbours(x, y)];
  }

  bool same_as(const Board& other) const {
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x)
        if (cells_[y][x] != other.cells_[y][x]) return false;
    return true;
  }

  // Whether this board is `other` moved by (dx, dy).
  bool shifted(const Board& other, int dx, int dy) const {
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x)
        if (at(x + dx, y + dy) != other.at(x, y)) return false;
    return true;
  }

  // A 64-bit fingerprint (FNV-1a) of the live cells.
  unsigned long long fingerprint() const {
    unsigned long long h = 14695981039346656037ull;
    for (const auto& row : cells_) {
      for (unsigned char c : row) {
        h ^= c;
        h *= 1099511628211ull;
      }
    }
    return h;
  }

  void show(int rows) const {
    for (int y = 0; y < rows && y < height; ++y) {
      char line[width + 1];
      for (int x = 0; x < width; ++x) line[x] = cells_[y][x] ? 'O' : '.';
      line[width] = '\0';
      std::printf("  %s\n", line);
    }
  }

 private:
  static constexpr int wrap(int v, int n) { return ((v % n) + n) % n; }

  unsigned char cells_[height][width] = {};
};

// Two boards, stepped in turn.
class World {
 public:
  void reset(const Pattern& p, int x, int y) {
    boards_[0].clear();
    boards_[0].place(p, x, y);
    current_ = 0;
    generation_ = 0;
  }
  void step() {
    boards_[1 - current_].step_from(boards_[current_]);
    current_ = 1 - current_;
    ++generation_;
  }
  void run(int generations) {
    for (int i = 0; i < generations; ++i) step();
  }
  const Board& board() const { return boards_[current_]; }
  int generation() const { return generation_; }

 private:
  Board boards_[2];
  int current_ = 0;
  int generation_ = 0;
};

struct Period {
  int generations = 0;  // 0: no period found within the limit
  int dx = 0, dy = 0;   // how far the pattern moves in one period
};

// How many generations until the pattern repeats, possibly moved by up to two cells.
Period find_period(const Pattern& p, int limit) {
  World start, world;
  start.reset(p, width / 2, height / 2);
  world.reset(p, width / 2, height / 2);
  for (int g = 1; g <= limit; ++g) {
    world.step();
    for (int dy = -2; dy <= 2; ++dy)
      for (int dx = -2; dx <= 2; ++dx)
        if (world.board().population() == start.board().population() &&
            world.board().shifted(start.board(), dx, dy))
          return Period{.generations = g, .dx = dx, .dy = dy};
  }
  return Period{};
}

}  // namespace life

int main() {
  const life::Pattern* oscillators[] = {&life::blinker, &life::glider, &life::block};
  bool first = true;
  for (const life::Pattern* p : oscillators) {
    const life::Period period = life::find_period(*p, 50);
    std::printf("%s%s: period %d", first ? "" : ", ", p->name, period.generations);
    if (period.dx != 0 || period.dy != 0) std::printf(" (moves %d,%d)", period.dx, period.dy);
    first = false;
  }

  life::World world;
  world.reset(life::gosper_gun, 1, 1);
  const int start = world.board().population();
  world.run(30);
  std::printf(", gun: %d cells after 0, %d after %d\n", start, world.board().population(), world.generation());

  // The gun's history: population, and the fingerprint, every 15 generations.
  for (int i = 0; i < 4; ++i) {
    world.run(15);
    std::printf("generation %3d: %3d cells, fingerprint %016llx\n", world.generation(),
                world.board().population(), world.board().fingerprint());
  }
  std::printf("the board after %d generations:\n", world.generation());
  world.board().show(life::height);
  return 0;
}
