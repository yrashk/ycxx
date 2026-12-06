// STDOUT-CHECKS: first-game-state replay-state repeated-subjects repeated-match-arms repeated-optional-matches
// P2688R6 §2.1 and the post "Pattern Matching for C++29": match selection statements with value,
// declaration, wildcard and or-patterns, decomposition, guards and several subjects.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx tuple-like structured bindings and expansion statements (#1924)
// STDOUT: turns hat moved:9
// STDOUT: more lose hat reroll
// STDOUT: pairs snake boxcars hardways:4 moved:7
// STDOUT: subjects snake boxcars hardways:3 moved:5
// STDOUT: optional snake boxcars hardways:2 moved:9 again
#include <cstdio>
#include <optional>
#include <utility>

int rolls[] = {3, 9, 1, 7, 8};
int at = 0;
int dice_roll() { return rolls[at++ % 5]; }
void add_fancy_hat() { std::printf(" hat"); }
void remove_fancy_hat() { std::printf(" unhat"); }
void move_player(int n) { std::printf(" moved:%d", n); }
void lose_turn() { std::printf(" lose"); }
void reroll() { std::printf(" reroll"); }
void snake_eyes() { std::printf(" snake"); }
void boxcars() { std::printf(" boxcars"); }
void hardways(int n) { std::printf(" hardways:%d", n); }
void roll_again() { std::printf(" again"); }

void take_turn() {
  match (dice_roll()) {
    case 3 => add_fancy_hat();
    case 7 => remove_fancy_hat();
    case int roll => move_player(roll);
    //   ^^^^^^^^  declaration pattern
  }
}

static constexpr int six = 6;

void two(std::pair<int, int> roll) {
  match (roll) {
    case [1, 1] => snake_eyes();
    case [six, six] => boxcars();
    case [int r1, int r2] if (r1 == r2) => hardways(r1);
    case [int r1, int r2] => {
      move_player(r1 + r2);
    }
  }
}

void separate(int a, int b) {
  match (a, b) {
    case [1, 1] => snake_eyes();
    case [six, six] => boxcars();
    case [int r1, int r2] if (r1 == r2) => hardways(r1);
    case [int r1, int r2] => {
      move_player(r1 + r2);
    }
  }
}

void maybe(std::optional<std::pair<int, int>> roll) {
  match (roll) {
    case { [1, 1] } => snake_eyes();
    case { [six, six] } => boxcars();
    case { [int r1, int r2] } if (r1 == r2) => hardways(r1);
    case { [int r1, int r2] } => move_player(r1 + r2);
    case {} => roll_again();
  }
}

int main() {
  std::printf("turns");
  take_turn();
  take_turn();
  std::printf("\nmore");
  match (dice_roll()) {
    case 1 or 2 => lose_turn();
    //   ^^^^^^  or-pattern
    case 3 => add_fancy_hat();
    case 7 => remove_fancy_hat();
    case int roll => move_player(roll);
  }
  match (dice_roll()) {
    case 3 => add_fancy_hat();
    case 7 => std::printf(" hat");
    case _ => reroll();
  }
  match (dice_roll()) {
    case 3 => add_fancy_hat();
    case 7 => remove_fancy_hat();
    case _ => reroll();
    //   ^  wildcard pattern
  }
  std::printf("\npairs");
  two({1, 1});
  two({6, 6});
  two({4, 4});
  two({3, 4});
  std::printf("\nsubjects");
  separate(1, 1);
  separate(6, 6);
  separate(3, 3);
  separate(2, 3);
  std::printf("\noptional");
  maybe(std::pair{1, 1});
  maybe(std::pair{6, 6});
  maybe(std::pair{2, 2});
  maybe(std::pair{4, 5});
  maybe(std::nullopt);
  std::printf("\n");
}
