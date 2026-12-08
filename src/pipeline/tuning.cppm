export module ycxx.pipeline:tuning;

import std;
import ycxx.ast;
import ycxx.hash;
import ycxx.ir.l2;

export namespace ycxx::pipeline {

enum class OptimizationMode : std::uint8_t { none, heuristic, solver };
constexpr std::string_view optimization_mode_name(OptimizationMode mode) {
  switch (mode) {
    case OptimizationMode::none: return "none";
    case OptimizationMode::heuristic: return "heuristic";
    case OptimizationMode::solver: return "solver";
  }
  std::unreachable();
}

enum class TuningPoint : std::uint8_t { l2_division, divrem, constant_materialization };
enum class TuningStrategy : std::uint8_t { unsigned_power_of_two, unsigned_divrem_fusion, zero_extended_immediate };

inline constexpr std::array native_tuning_targets{
    ast::x86_64_linux.triple, ast::aarch64_linux.triple, ast::aarch64_darwin.triple};
inline constexpr std::array x86_tuning_targets{ast::x86_64_linux.triple};

struct TuningContract {
  TuningPoint point;
  TuningStrategy strategy;
  std::string_view phase, input, decision, action, strategy_name;
  std::span<const std::string_view> targets;
  OptimizationMode baseline;

  constexpr bool supports(std::string_view target) const {
    return std::ranges::contains(targets, target);
  }
};

// Each versioned decision binds a strategy name to an input and compilation context.
// tools/gen-tuning-profile-schema uses these contracts to constrain rule payloads.
inline constexpr std::array tuning_contracts{
  TuningContract{TuningPoint::l2_division, TuningStrategy::unsigned_power_of_two,
                 "l2-optimize", "ycxx.l2.graph.v1",
                 "ycxx.l2.optimize.unsigned-division.v1", "apply-rewrite", "unsigned-power-of-two",
                 native_tuning_targets, OptimizationMode::none},
  TuningContract{TuningPoint::divrem, TuningStrategy::unsigned_divrem_fusion,
                 "codegen", "ycxx.l2.graph.v1",
                 "ycxx.x86_64.codegen.divrem.v1", "select-strategy", "unsigned-divrem-fusion",
                 x86_tuning_targets, OptimizationMode::heuristic},
  TuningContract{TuningPoint::constant_materialization, TuningStrategy::zero_extended_immediate,
                 "codegen", "ycxx.l2.graph.v1",
                 "ycxx.x86_64.codegen.constant-materialization.v1", "select-strategy", "zero-extended-immediate",
                 x86_tuning_targets, OptimizationMode::heuristic},
};

struct TuningId {
  std::uint32_t n = 0;
  bool operator==(const TuningId&) const = default;
};

struct TuningPatternNode {
  l2::Op op{};
  std::optional<l2::Type> result_type = std::nullopt;
  // Omitted operands are unconstrained. A null entry consumes one operand without binding it.
  std::optional<std::vector<std::optional<std::string>>> inputs = std::nullopt;
  auto operator<=>(const TuningPatternNode&) const = default;
};

struct TuningRule {
  std::string id;
  Fp128 fingerprint;
  // Compare this complete graph after the fingerprint narrows the candidates.
  std::string graph;
  std::vector<TuningPatternNode> pattern{};
  std::size_t contract = 0;
  bool exact() const { return pattern.empty(); }
  auto operator<=>(const TuningRule&) const = default;
};

struct TuningProfileRule {
  Fp128 compiler;
  TuningRule rule;
  std::vector<std::string> targets;
  std::optional<std::string> evidence = std::nullopt;
};

class TuningStore {
 public:
  TuningId add(std::vector<TuningRule> rules);
  const std::vector<TuningRule>& at(TuningId id) const;

 private:
  mutable std::mutex mutex_;
  std::map<std::vector<TuningRule>, TuningId> profiles_;
  std::vector<const std::vector<TuningRule>*> by_id_;
};

struct TuningError {
  std::string message;
  std::string pointer{};
  std::optional<std::pair<std::size_t, std::size_t>> range = std::nullopt;
};

std::expected<std::vector<TuningProfileRule>, TuningError> parse_tuning_profile(std::string_view text);
enum class PatternMatch { miss, matched, budget_exhausted };
PatternMatch match_tuning_pattern(const l2::Function& function, std::span<const TuningPatternNode> pattern,
                                  std::uint32_t& budget);

std::expected<std::string, std::string> summarize_tuning_trace(std::istream& trace, bool json);
std::string describe_tuning_profile(std::span<const TuningProfileRule> rules, bool json);
std::string capture_tuning_graph(const l2::Function& function, const ast::Interners& interners);

}  // namespace ycxx::pipeline
