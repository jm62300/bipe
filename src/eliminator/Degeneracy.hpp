/*
 * bipe
 *
 * Primal-graph heuristics shared by the gate and resolution eliminators: a
 * cheap treewidth estimate (degeneracy) and the fill-in of eliminating a
 * variable.  Both are used by the treewidth-preserving elimination guard.
 */

#pragma once

#include <vector>

#include "src/utils/ProblemTypes.hpp"

namespace bipe {
namespace eliminator {

/**
 * @brief Estimates the treewidth of an undirected graph by its *degeneracy*
 * (the Matula–Beck min-degree peeling bound): repeatedly remove a minimum-degree
 * vertex and return the maximum degree seen at removal time.
 *
 * Degeneracy is a linear-time, O(V+E) lower bound on treewidth — exact enough to
 * tell "wide" graphs from "narrow" ones, which is all the adaptive min-degree
 * elimination cap needs.  No fill edges are added, so it never overestimates.
 *
 * @param adj Symmetric adjacency lists indexed by variable (adj[v] = neighbours
 *            of v).  Isolated / absent vertices (empty lists) contribute 0.
 * @return The degeneracy of the graph.
 */
inline unsigned estimateDegeneracy(const std::vector<std::vector<Var>>& adj) {
  const size_t n = adj.size();
  if (n == 0) return 0;

  std::vector<int> deg(n);
  unsigned maxDeg = 0;
  for (size_t v = 0; v < n; v++) {
    deg[v] = (int)adj[v].size();
    if ((unsigned)deg[v] > maxDeg) maxDeg = (unsigned)deg[v];
  }

  // bucket[d] = vertices currently of degree d; pos[v] = index of v in its
  // bucket (so a vertex can be removed from the middle in O(1) via swap).
  std::vector<std::vector<Var>> bucket(maxDeg + 1);
  std::vector<size_t> pos(n);
  for (size_t v = 0; v < n; v++) {
    pos[v] = bucket[deg[v]].size();
    bucket[deg[v]].push_back((Var)v);
  }

  std::vector<char> removed(n, 0);
  unsigned degeneracy = 0;
  unsigned d = 0;  // scan pointer to the smallest non-empty bucket
  for (size_t iter = 0; iter < n; iter++) {
    // Removing the previous min vertex drops neighbours by at most one, so the
    // new minimum is at least d-1: start one below, then scan up.
    if (d > 0) d--;
    while (d <= maxDeg && bucket[d].empty()) d++;
    if (d > maxDeg) break;  // every remaining vertex already removed

    Var v = bucket[d].back();
    bucket[d].pop_back();
    removed[v] = 1;
    if ((unsigned)deg[v] > degeneracy) degeneracy = (unsigned)deg[v];

    for (Var w : adj[v]) {
      if (removed[w]) continue;
      int dw = deg[w];  // dw >= 1 since w is a live neighbour of v
      // Remove w from bucket[dw] (swap with last), then move it to bucket[dw-1].
      size_t pw = pos[w];
      Var last = bucket[dw].back();
      bucket[dw][pw] = last;
      pos[last] = pw;
      bucket[dw].pop_back();
      deg[w] = dw - 1;
      pos[w] = bucket[dw - 1].size();
      bucket[dw - 1].push_back(w);
    }
  }
  return degeneracy;
}  // estimateDegeneracy

/**
 * @brief Fill-in of eliminating @p v: the number of edges absent between pairs
 * of v's neighbours, i.e. how many new primal edges eliminating v would create
 * (it turns N(v) into a clique).  Zero iff v is simplicial (its neighbourhood
 * is already a clique) — such an elimination never increases treewidth.
 *
 * @param adj  Symmetric adjacency lists (adj[v] sorted, deduped).
 * @param v    The variable to be eliminated.
 * @param mark Scratch buffer sized >= max var + 1, all zero on entry; restored
 *             to all zero on return.
 * @return The fill-in edge count (>= 0).
 */
inline long long eliminationFillIn(const std::vector<std::vector<Var>>& adj,
                                   Var v, std::vector<char>& mark) {
  const std::vector<Var>& nb = adj[v];
  const size_t d = nb.size();
  if (d < 2) return 0;

  for (Var x : nb) mark[x] = 1;
  // Count directed (a -> b) pairs of neighbours that are already adjacent; each
  // undirected intra-neighbourhood edge is thus counted twice.
  long long directed = 0;
  for (Var a : nb)
    for (Var b : adj[a])
      if (mark[b]) directed++;
  for (Var x : nb) mark[x] = 0;

  const long long existing = directed / 2;
  const long long maxEdges = (long long)d * (long long)(d - 1) / 2;
  return maxEdges - existing;
}  // eliminationFillIn

}  // namespace eliminator
}  // namespace bipe
