#pragma once

#include <algorithm>
#include <array>
#include <vector>


// Jump Point Search family on 8-connected uniform-cost grids (no corner cutting).
// Positions are {row, col}. Internally everything lives in a grid padded with a one cell wall border,
// so that stepping never needs bounds checks. Costs are fixed point (c_costOrth == 1.0).
namespace incom::standard::solvers::graph {
using namespace incom::standard;


// https://en.wikipedia.org/wiki/Stoer%E2%80%93Wagner_algorithm#Example_code
// Computes minimum cut of a graph so that its separated into two unconnected graphs
// Minimum cut means that it cuts edges with the lowest total value
// Takes: Adjacency matrix of MxM where individual values represent the edge value(cost), 0 means no edge
// Returns: {number of edges cut, a vector of IDs into the input Matrix of Nodes that belong only to one of the two
// separated groups}
template <typename T>
requires std::is_arithmetic_v<T>
std::pair<size_t, std::vector<size_t>>
compute_globalMinCut(std::vector<std::vector<T>> mat) {

    std::pair<size_t, std::vector<size_t>> res = {std::numeric_limits<size_t>::max(),
                                                  {}}; // {number of cuts, IDs of verts in one partition}
    size_t const                           n   = mat.size();
    std::vector<std::vector<size_t>>       co(n);

    for (size_t i = 0; i < n; i++) { co[i] = {i}; }

    for (int ph = 1; ph < n; ph++) {
        std::vector<T> w = mat[0];
        size_t         s = 0, t = 0;
        for (int it = 0; it < n - ph; it++) { // O(V^2) -> O(E log V) with prio. queue
            w[t] = std::numeric_limits<T>::min();
            s = t, t = max_element(w.begin(), w.end()) - w.begin();
            for (size_t i = 0; i < n; i++) { w[i] += mat[t][i]; }
        }
        res = min(res, {w[t] - mat[t][t], co[t]});
        co[s].insert(co[s].end(), co[t].begin(), co[t].end());
        for (size_t i = 0; i < n; i++) { mat[s][i] += mat[t][i]; }
        for (size_t i = 0; i < n; i++) { mat[i][s] = mat[s][i]; }
        mat[0][t] = std::numeric_limits<T>::min();
    }

    return res;
}
} // namespace incom::standard::solvers::graph
