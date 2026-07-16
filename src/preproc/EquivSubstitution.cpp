/**
 * bipe — equivalence substitution preprocessing pass (implementation).
 */
#include "EquivSubstitution.hpp"

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace bipe {
namespace preproc {

namespace {

/**
 * @brief Iterative Tarjan SCC on a directed graph over @p nNodes nodes.
 * @param adj  adjacency lists; @param comp out: component id per node.
 */
void tarjanSCC(unsigned nNodes, const std::vector<std::vector<unsigned>>& adj,
               std::vector<int>& comp, int& numComp) {
  std::vector<int> idx(nNodes, -1), low(nNodes, 0);
  std::vector<char> onStack(nNodes, 0);
  std::vector<unsigned> sccStk, nodeStk, itStk;
  comp.assign(nNodes, -1);
  int counter = 0;
  numComp = 0;

  for (unsigned s = 0; s < nNodes; s++) {
    if (idx[s] != -1) continue;
    nodeStk.push_back(s);
    itStk.push_back(0);
    idx[s] = low[s] = counter++;
    sccStk.push_back(s);
    onStack[s] = 1;

    while (!nodeStk.empty()) {
      unsigned v = nodeStk.back();
      if (itStk.back() < adj[v].size()) {
        unsigned w = adj[v][itStk.back()];
        itStk.back()++;
        if (idx[w] == -1) {
          idx[w] = low[w] = counter++;
          sccStk.push_back(w);
          onStack[w] = 1;
          nodeStk.push_back(w);
          itStk.push_back(0);
        } else if (onStack[w] && idx[w] < low[v]) {
          low[v] = idx[w];
        }
      } else {
        if (low[v] == idx[v]) {
          while (true) {
            unsigned w = sccStk.back();
            sccStk.pop_back();
            onStack[w] = 0;
            comp[w] = numComp;
            if (w == v) break;
          }
          numComp++;
        }
        nodeStk.pop_back();
        itStk.pop_back();
        if (!nodeStk.empty() && low[v] < low[nodeStk.back()])
          low[nodeStk.back()] = low[v];
      }
    }
  }
}

}  // namespace

unsigned EquivSubstitution::run(Problem& problem, int maxIter, int verbosity,
                                std::ostream& out) {
  const unsigned nbVar = problem.getNbVar();

  // Protected variables carry polarity-sensitive weights: they must survive
  // with their identity, so they are always kept as class representatives and
  // two protected variables are never merged together.
  std::vector<char> isProtected(nbVar + 1, 0);
  for (Var v : problem.getProtectedVar())
    if (v >= 1 && (unsigned)v <= nbVar) isProtected[v] = 1;

  // Projected variables are the ones the count ranges over.  Substituting a
  // projected variable by a non-projected representative silently drops it
  // from the projection (its two values were both counted, the representative
  // is existentially quantified), so a projected variable may only be merged
  // into a projected root.
  std::vector<char> isProjected(nbVar + 1, 0);
  for (Var v : problem.getProjectedVar())
    if (v >= 1 && (unsigned)v <= nbVar) isProjected[v] = 1;

  // Parity union-find over variables: x_v == x_parent XOR par.  Persistent
  // across iterations and used as the single source of truth for substitution.
  std::vector<Var> parent(nbVar + 1);
  std::vector<char> par(nbVar + 1, 0);
  for (unsigned v = 0; v <= nbVar; v++) parent[v] = v;

  std::function<std::pair<Var, int>(Var)> find = [&](Var v) {
    int p = 0;
    while (parent[v] != v) {
      p ^= par[v];
      v = parent[v];
    }
    return std::make_pair(v, p);
  };
  // Union: x_a == x_b XOR rel.  Returns -1 on contradiction (UNSAT), 0 when
  // nothing was merged (already united, or both roots protected), 1 on merge.
  auto unite = [&](Var a, Var b, int rel) -> int {
    auto [ra, pa] = find(a);
    auto [rb, pb] = find(b);
    if (ra == rb) return ((pa ^ pb) == rel) ? 0 : -1;
    if (isProtected[ra] && isProtected[rb]) return 0;  // both must survive
    int newpar = pa ^ pb ^ rel;  // x_ra = x_rb XOR newpar
    // Root choice: a protected variable always stays root; then a projected
    // variable wins over a non-projected one; otherwise keep the smaller id.
    Var root, child;
    if (isProtected[ra] ||
        (!isProtected[rb] &&
         (isProjected[ra] > isProjected[rb] ||
          (isProjected[ra] == isProjected[rb] && ra < rb)))) {
      root = ra;
      child = rb;
    } else {
      root = rb;
      child = ra;
    }
    // Never substitute a projected variable by a non-projected root: the
    // projected count would change (see bug.cnf: 1 <-> 3 with only 3 shown).
    // Can only happen when the root is pinned by protection.
    if (isProjected[child] && !isProjected[root]) return 0;
    parent[child] = root;
    par[child] = newpar;
    return 1;
  };

  auto& clauses = problem.getClauses();
  auto substLit = [&](Lit l) -> Lit {
    auto [r, p] = find(l.var());
    bool positive = !l.sign();
    bool positiveNew = positive ^ (p != 0);
    return positiveNew ? Lit::makeLitTrue(r) : Lit::makeLitFalse(r);
  };

  bool unsat = false;
  std::vector<signed char> seen(2 * (nbVar + 1), 0);

  for (int iter = 0; (maxIter < 0 || iter < maxIter) && !unsat; iter++) {
    // 1. Build the binary-implication graph from current binary clauses.
    const unsigned nNodes = 2 * (nbVar + 1);
    std::vector<std::vector<unsigned>> adj(nNodes);
    for (const auto& cl : clauses) {
      if (cl.size() != 2) continue;
      Lit a = cl[0], b = cl[1];  // a v b  =>  ~a -> b , ~b -> a
      adj[(~a).intern()].push_back(b.intern());
      adj[(~b).intern()].push_back(a.intern());
    }

    // 2. SCC.
    std::vector<int> comp;
    int numComp;
    tarjanSCC(nNodes, adj, comp, numComp);

    // 3. Turn shared components into equivalences (skip non-root vars).
    std::vector<int> firstLitOfComp(numComp, -1);
    bool changed = false;
    for (unsigned v = 1; v <= nbVar && !unsat; v++) {
      if (find(v).first != v) continue;  // already merged away
      Lit lt = Lit::makeLitTrue(v);
      int cT = comp[lt.intern()];
      int cF = comp[(~lt).intern()];
      if (cT == cF) {  // v == ~v  -> UNSAT
        unsat = true;
        break;
      }
      if (firstLitOfComp[cT] == -1) {
        firstLitOfComp[cT] = (int)lt.intern();
        firstLitOfComp[cF] = (int)(~lt).intern();
        continue;
      }
      Lit rep{firstLitOfComp[cT]};
      // lt == rep  =>  rel = sign(lt) XOR sign(rep)
      int st = unite(v, rep.var(), (lt.sign() ? 1 : 0) ^ (rep.sign() ? 1 : 0));
      if (st < 0) {
        unsat = true;
        break;
      }
      if (st > 0) changed = true;
    }
    if (unsat || !changed) break;

    // 4. Substitute every clause; dedup literals, drop tautologies.
    std::vector<std::vector<Lit>> next;
    next.reserve(clauses.size());
    for (const auto& cl : clauses) {
      std::vector<Lit> nc;
      bool taut = false;
      for (const Lit& orig : cl) {
        Lit l = substLit(orig);
        if (seen[l.intern()]) continue;  // duplicate literal
        if (seen[(~l).intern()]) {
          taut = true;
          break;
        }  // tautology
        seen[l.intern()] = 1;
        nc.push_back(l);
      }
      for (const Lit& l : nc) seen[l.intern()] = 0;
      if (taut) continue;
      if (nc.empty()) {  // falsified clause -> UNSAT
        next.clear();
        next.push_back({});
        unsat = true;
        break;
      }
      next.push_back(std::move(nc));
    }
    clauses.swap(next);
  }

  if (unsat) {
    clauses.clear();
    clauses.push_back({});
    return 0;
  }

  // 5. Re-pin every substituted-away variable with a unit clause.  The
  //    variable no longer occurs anywhere, so fixing it to an arbitrary value
  //    keeps the count over the FULL variable set equal to the count of the
  //    reduced formula (it was a factor-1 equivalent, it becomes a factor-1
  //    fixed variable).  This keeps nbVar, the projected set, the protected
  //    set and every surviving id untouched (proj == vars stays true for d4);
  //    the backbone phase absorbs the units before the bipartition runs.
  unsigned totalRemoved = 0;
  for (unsigned v = 1; v <= nbVar; v++)
    if ((unsigned)find(v).first != v) {
      clauses.push_back({Lit::makeLitTrue(v)});
      totalRemoved++;
    }

  if (verbosity && totalRemoved)
    out << "c [EQUIV-SUBST] substituted " << totalRemoved
        << " variable(s) (unit-pinned, ids kept)\n";
  return totalRemoved;
}

}  // namespace preproc
}  // namespace bipe
