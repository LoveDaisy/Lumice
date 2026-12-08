#ifndef LUMICE_CORE_QUADRATURE_HPP_
#define LUMICE_CORE_QUADRATURE_HPP_

namespace lumice {

// Gauss-Legendre nodes and weights on [-1, 1], by Newton on P_n (no table).
// nodes must be positive; x and w each hold at least nodes doubles.
void GaussLegendre(int nodes, double* x, double* w);

}  // namespace lumice

#endif  // LUMICE_CORE_QUADRATURE_HPP_
