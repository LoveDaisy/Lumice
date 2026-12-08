#include "core/quadrature.hpp"

#include <cmath>

#include "core/math.hpp"

namespace lumice {

void GaussLegendre(int nodes, double* x, double* w) {
  const int n = nodes;
  for (int i = 0; i < (n + 1) / 2; i++) {
    // Tricomi's initial guess, then Newton on P_n.
    double z = std::cos(math::kPiD * (i + 0.75) / (n + 0.5));
    double dp = 0.0;
    for (int iteration = 0; iteration < 100; iteration++) {
      double p0 = 1.0;
      double p1 = z;
      for (int k = 2; k <= n; k++) {
        const double p2 = ((2.0 * k - 1.0) * z * p1 - (k - 1.0) * p0) / k;
        p0 = p1;
        p1 = p2;
      }
      const double pn = n == 1 ? z : p1;
      const double pn1 = n == 1 ? 1.0 : p0;
      dp = n * (z * pn - pn1) / (z * z - 1.0);
      const double step = pn / dp;
      z -= step;
      if (std::fabs(step) <= 1e-16) {
        break;
      }
    }
    // One more derivative at the converged node for the weight.
    double p0 = 1.0;
    double p1 = z;
    for (int k = 2; k <= n; k++) {
      const double p2 = ((2.0 * k - 1.0) * z * p1 - (k - 1.0) * p0) / k;
      p0 = p1;
      p1 = p2;
    }
    dp = n * (z * p1 - p0) / (z * z - 1.0);
    // Ascending order, as numpy's leggauss returns them.
    x[i] = -z;
    x[n - 1 - i] = z;
    w[i] = w[n - 1 - i] = 2.0 / ((1.0 - z * z) * dp * dp);
  }
}

}  // namespace lumice
