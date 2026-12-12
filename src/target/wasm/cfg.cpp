module ycxx.target.wasm;

import std;
import ycxx.ir;
import ycxx.ir.l2;

namespace ycxx::wasm::detail {

bool CfgAnalysis::dominates(std::uint32_t a, std::uint32_t b) const noexcept {
  if (a >= num_blocks || b >= num_blocks) return false;
  if (rpo_index[a] == invalid_index || rpo_index[b] == invalid_index) return false;
  std::uint32_t cur = b;
  while (cur != a && cur != 0) {
    const std::uint32_t parent = idom[cur];
    if (parent == cur || parent == invalid_index) return false;
    cur = parent;
  }
  return cur == a;
}

bool CfgAnalysis::in_loop(std::uint32_t header, std::uint32_t block) const noexcept {
  if (header >= loop_body.size()) return false;
  return std::ranges::binary_search(loop_body[header], block);
}

CfgAnalysis analyze_cfg(const l2::Function& f) {
  CfgAnalysis out;
  const auto n = static_cast<std::uint32_t>(f.blocks.size());
  out.num_blocks = n;
  out.rpo_index.assign(n, invalid_index);
  out.idom.assign(n, invalid_index);
  out.dom_children.resize(n);
  out.is_loop_header.assign(n, false);
  out.is_merge.assign(n, false);
  out.loop_body.resize(n);
  out.inside_merges.resize(n);
  out.outside_merges.resize(n);

  if (n == 0) return out;

  // Iterative DFS from BlockId(0) to compute discovery/finish timestamps and post-order.
  std::vector<std::uint32_t> dfs_in(n, 0);
  std::vector<std::uint32_t> dfs_out(n, 0);
  std::vector<std::uint32_t> postorder;
  postorder.reserve(n);

  struct Frame {
    std::uint32_t block = 0;
    std::size_t next_succ = 0;
  };
  std::vector<Frame> stack;
  stack.reserve(n);

  std::uint32_t timer = 0;
  dfs_in[0] = ++timer;
  stack.push_back({0, 0});

  while (!stack.empty()) {
    auto& top = stack.back();
    const auto succs = f.succs_of(f.terminator(ir::BlockId(top.block)));
    if (top.next_succ < succs.size()) {
      const auto target = ir::raw(succs[top.next_succ++].target);
      if (target < n && dfs_in[target] == 0) {
        dfs_in[target] = ++timer;
        stack.push_back({target, 0});
      }
    } else {
      dfs_out[top.block] = ++timer;
      postorder.push_back(top.block);
      stack.pop_back();
    }
  }

  out.rpo.assign(postorder.rbegin(), postorder.rend());
  for (std::uint32_t i = 0; i < out.rpo.size(); ++i) out.rpo_index[out.rpo[i]] = i;

  // Collect reachable incoming edges with multiplicity (crucial for cond_br with identical targets).
  std::vector<std::vector<std::uint32_t>> preds(n);
  for (const std::uint32_t u : out.rpo) {
    const auto succs = f.succs_of(f.terminator(ir::BlockId(u)));
    for (const auto& s : succs) {
      const auto v = ir::raw(s.target);
      if (v < n && out.rpo_index[v] != invalid_index) preds[v].push_back(u);
    }
  }

  // Cooper-Harvey-Kennedy iterative immediate dominator algorithm.
  out.idom[0] = 0;
  auto intersect = [&](std::uint32_t b1, std::uint32_t b2) -> std::uint32_t {
    while (b1 != b2) {
      while (out.rpo_index[b1] > out.rpo_index[b2]) b1 = out.idom[b1];
      while (out.rpo_index[b2] > out.rpo_index[b1]) b2 = out.idom[b2];
    }
    return b1;
  };

  bool changed = true;
  while (changed) {
    changed = false;
    for (std::size_t idx = 1; idx < out.rpo.size(); ++idx) {
      const std::uint32_t b = out.rpo[idx];
      std::uint32_t new_idom = invalid_index;
      for (const std::uint32_t p : preds[b]) {
        if (out.idom[p] == invalid_index) continue;
        new_idom = (new_idom == invalid_index) ? p : intersect(p, new_idom);
      }
      if (new_idom != invalid_index && out.idom[b] != new_idom) {
        out.idom[b] = new_idom;
        changed = true;
      }
    }
  }

  for (std::size_t idx = 1; idx < out.rpo.size(); ++idx) {
    const std::uint32_t b = out.rpo[idx];
    if (out.idom[b] != invalid_index) out.dom_children[out.idom[b]].push_back(b);
  }

  // Reducibility check: every DFS back-edge u -> v must have v dominating u.
  // Simultaneously classify loop headers, back-edges, and forward edge multiplicity for merges.
  std::vector<std::uint32_t> forward_in_count(n, 0);
  std::vector<std::vector<std::uint32_t>> back_edge_sources(n);

  for (const std::uint32_t u : out.rpo) {
    const auto succs = f.succs_of(f.terminator(ir::BlockId(u)));
    for (const auto& s : succs) {
      const auto v = ir::raw(s.target);
      if (v >= n || out.rpo_index[v] == invalid_index) continue;
      const bool is_dfs_back_edge = (dfs_in[v] <= dfs_in[u] && dfs_out[u] <= dfs_out[v]);
      const bool is_dom_back_edge = out.dominates(v, u);
      if (is_dfs_back_edge && !is_dom_back_edge) out.reducible = false;
      if (is_dom_back_edge) {
        out.is_loop_header[v] = true;
        back_edge_sources[v].push_back(u);
      } else {
        ++forward_in_count[v];
      }
    }
  }

  for (const std::uint32_t b : out.rpo) {
    if (forward_in_count[b] >= 2) out.is_merge[b] = true;
  }

  if (!out.reducible) return out;

  // Compute natural loop bodies Loop(H) for every loop header H.
  std::vector<std::uint8_t> in_cur_loop(n, 0);
  std::vector<std::uint32_t> worklist;
  for (const std::uint32_t h : out.rpo) {
    if (!out.is_loop_header[h]) continue;
    worklist.clear();
    auto& body = out.loop_body[h];
    in_cur_loop[h] = 1;
    body.push_back(h);
    for (const std::uint32_t src : back_edge_sources[h]) {
      if (!in_cur_loop[src]) {
        in_cur_loop[src] = 1;
        body.push_back(src);
        worklist.push_back(src);
      }
    }
    while (!worklist.empty()) {
      const std::uint32_t x = worklist.back();
      worklist.pop_back();
      for (const std::uint32_t p : preds[x]) {
        if (!in_cur_loop[p]) {
          in_cur_loop[p] = 1;
          body.push_back(p);
          worklist.push_back(p);
        }
      }
    }
    for (const std::uint32_t member : body) in_cur_loop[member] = 0;
    std::ranges::sort(body);
  }

  // Partition merge children of each block into inside_merges (inside Loop(b)) and outside_merges,
  // both sorted ascending by rpo_index so outer `block`s wrap later merges in topological order.
  auto by_rpo = [&](std::uint32_t a, std::uint32_t b) { return out.rpo_index[a] < out.rpo_index[b]; };
  for (const std::uint32_t b : out.rpo) {
    for (const std::uint32_t c : out.dom_children[b]) {
      if (!out.is_merge[c]) continue;
      if (out.is_loop_header[b] && out.in_loop(b, c)) {
        out.inside_merges[b].push_back(c);
      } else {
        out.outside_merges[b].push_back(c);
      }
    }
    std::ranges::sort(out.inside_merges[b], by_rpo);
    std::ranges::sort(out.outside_merges[b], by_rpo);
  }

  return out;
}

}  // namespace ycxx::wasm::detail
