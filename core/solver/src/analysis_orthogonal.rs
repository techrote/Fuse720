// SPDX-License-Identifier: MIT
//! Bounded creation-order row-space reference. Twice-reorthogonalized
//! modified Gram-Schmidt works on normalized weighted Jacobian rows directly:
//! no Gram matrix or new tolerance. The established sparse factor remains
//! the fast path and is not replaced for large components.
use super::{COEFF_TOL, DET_TOL, Dependent, FreeShares, Ranked};
use crate::sparse::Rows;

// Maximum ~0.5M row/column/basis entries per orthogonalization pass.
const MAX_ROWS: usize = 128;
const MAX_COLS: usize = 64;

pub(super) fn weak_pivot(pivot: f64, tol: f64) -> bool {
    pivot <= (tol * 1e4).min(1e-4)
}

pub(super) fn extreme_lengths(norms: &[f64]) -> bool {
    norms.iter().any(|&x| x > 1e75 || (x != 0.0 && x < 1e-75))
}

pub(super) struct Orthogonal {
    rank: usize,
    least_pivot: f64,
    dependent: Dependent,
    shares: Vec<f64>,
}

impl Orthogonal {
    pub(super) fn ranked(self, want_determined: bool) -> Ranked {
        Ranked {
            rank: self.rank,
            least_pivot: self.least_pivot,
            dependent: self.dependent,
            determined: want_determined
                .then(|| self.shares.into_iter().map(|s| s < DET_TOL).collect()),
        }
    }

    pub(super) fn free_shares(self) -> FreeShares {
        FreeShares {
            rank: self.rank,
            least_pivot: self.least_pivot,
            shares: self.shares,
        }
    }
}

fn dot(a: &[f64], b: &[f64]) -> f64 {
    a.iter().zip(b).map(|(a, b)| a * b).sum()
}

// Exact creation order, the same criterion as the Gram pivot: accept a row
// only when its squared distance from earlier accepted rows exceeds dep_tol.
// Each accepted original row equals sum(tri[j][k] * Q[k]), k<=j.
// The coefficients for a dependent row are recovered by reverse substitution
// against that triangular factor, preserving the newest-constraint policy.
pub(super) fn rank(jac: &Rows, dcol: &[f64], norms: &[f64], dep_tol: f64) -> Option<Orthogonal> {
    let n = dcol.len();
    let m = jac.n_rows();
    if n > MAX_COLS
        || m > MAX_ROWS
        || m != norms.len()
        || dcol.iter().any(|&d| !d.is_finite() || d <= 0.0)
        || norms.iter().any(|&v| !v.is_finite() || v < 0.0)
    {
        return None;
    }
    let weights: Vec<_> = dcol.iter().map(|d| d.sqrt()).collect();
    let mut basis: Vec<Vec<f64>> = Vec::new();
    let mut tri: Vec<Vec<f64>> = Vec::new();
    let mut accepted = Vec::new();
    let mut dependent = Vec::new();
    let mut least_pivot = 1.0_f64;
    for (i, &norm) in norms.iter().enumerate() {
        if norm == 0.0 {
            dependent.push((i, Vec::new()));
            continue;
        }
        let mut row = vec![0.0; n];
        let (cols, vals) = jac.row(i);
        for (&c, &v) in cols.iter().zip(vals) {
            row[c] = (v * weights[c]) / norm;
        }
        if row.iter().any(|v| !v.is_finite()) {
            return None;
        }
        let mut projection = vec![0.0; basis.len()];
        for _ in 0..2 {
            for (j, q) in basis.iter().enumerate() {
                let d = dot(&row, q);
                projection[j] += d;
                for (r, v) in row.iter_mut().zip(q) {
                    *r -= d * v;
                }
            }
        }
        let pivot = dot(&row, &row);
        if !pivot.is_finite() {
            return None;
        }
        if pivot > dep_tol && basis.len() < n {
            least_pivot = least_pivot.min(pivot);
            let root = pivot.sqrt();
            for v in &mut row {
                *v /= root;
            }
            projection.push(root);
            basis.push(row);
            tri.push(projection);
            accepted.push(i);
        } else {
            for k in (0..basis.len()).rev() {
                let c = projection[k] / tri[k][k];
                if !c.is_finite() {
                    return None;
                }
                projection[k] = c;
                for (j, value) in projection[..k].iter_mut().enumerate() {
                    *value -= c * tri[k][j];
                }
            }
            dependent.push((
                i,
                accepted
                    .iter()
                    .copied()
                    .zip(projection)
                    .filter(|(_, c)| c.abs() > COEFF_TOL)
                    .collect(),
            ));
        }
    }
    let mut shares = vec![1.0; n];
    for q in &basis {
        for (s, v) in shares.iter_mut().zip(q) {
            *s -= v * v;
        }
    }
    for s in &mut shares {
        // Only roundoff can leave [0,1]; these are squared distances.
        *s = s.clamp(0.0, 1.0);
    }
    Some(Orthogonal {
        rank: basis.len(),
        least_pivot,
        dependent,
        shares,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::analysis::{DEP_TOL, analyse_in, component_dependencies, free_shares, unit_norms};
    use crate::analysis_plan::Variant;
    use crate::prepare::Component;
    use crate::solve::{Equations, Work};
    use crate::sparse::GramPlan;
    use std::sync::Arc;

    fn component(rows: &[Vec<f64>], dcol: Vec<f64>) -> Component {
        let n = dcol.len();
        let columns: Vec<Vec<usize>> = rows
            .iter()
            .map(|r| (0..n).filter(|&j| r[j] != 0.0).collect())
            .collect();
        let mut jac = Rows {
            ptr: vec![0],
            ..Rows::default()
        };
        for (r, cs) in rows.iter().zip(&columns) {
            jac.col.extend(cs);
            jac.val.extend(cs.iter().map(|&c| r[c]));
            jac.ptr.push(jac.col.len());
        }
        Component {
            eqs: (0..rows.len()).collect(),
            vars: (0..n).collect(),
            jac,
            dcol,
            plan: Arc::new(GramPlan::new(&columns, n, None)),
            analysis_plans: Default::default(),
            implicit: Vec::new(),
        }
    }

    struct FixedRows<'a>(&'a Rows, Vec<f64>);

    impl Equations for FixedRows<'_> {
        fn evaluate(
            &self,
            _: &Component,
            _: &[f64],
            _: f64,
            f: &mut [f64],
            jac: Option<&mut Rows>,
        ) {
            f.copy_from_slice(&self.1);
            if let Some(j) = jac {
                j.val.copy_from_slice(&self.0.val);
            }
        }
        fn bounds(&self, _: usize) -> Option<(f64, f64)> {
            None
        }
    }

    #[test]
    fn extreme_finite_rows_do_not_erase_a_degree_of_freedom() {
        // Original sparse normalization gives rank=2 for the first fixture:
        // individual squared norms 2e200 are finite, their product infinite.
        for gain in [1e100, 1e-100] {
            let c = component(
                &[vec![gain, gain, 0.0], vec![gain, gain, 0.0]],
                vec![1.0; 3],
            );
            let norm = unit_norms(&c, &c.jac);
            let p = c.analysis_plans.get(&c.jac, 3, &[], Variant::Plain);
            let sparse = analyse_in(&p, &c, &c.jac, &norm, true, DEP_TOL).unwrap();
            assert_eq!(sparse.rank, 1, "correct ordinary sparse denominator");
            let mut w = Work::new(&c);
            let q = FixedRows(&c.jac, vec![0.0, 0.0]);
            let a = component_dependencies(&q, &c, &[0.0; 3], 1.0, &mut w, true);
            assert_eq!(a.rank, 1);
            assert_eq!(a.determined.unwrap(), vec![false, false, false]);
            assert_eq!(a.dependent.len(), 1);
            assert_eq!(a.dependent[0].row, 1);
            assert_eq!(a.dependent[0].coeffs[0].0, 0);
            assert!((a.dependent[0].coeffs[0].1 - 1.0).abs() < 1e-12);
            assert!(a.dependent[0].inconsistency.abs() < 1e-12);
            let f = free_shares(&q, &c, &[0.0; 3], 1.0, &mut w).unwrap();
            assert_eq!(f.rank, 1);
            for (got, want) in f.shares.into_iter().zip([0.5, 0.5, 1.0]) {
                assert!((got - want).abs() < 1e-12);
            }
            let inconsistent = FixedRows(&c.jac, vec![0.0, norm[1] * 0.01]);
            let a = component_dependencies(&inconsistent, &c, &[0.0; 3], 1.0, &mut w, false);
            assert!((a.dependent[0].inconsistency - 0.01).abs() < 1e-12);
        }
    }

    #[test]
    fn normalized_tolerance_and_creation_order_survive_mixed_weights() {
        // Third row is below relative threshold 1e-5; fourth adds a third
        // direction above it. Apply mixed row gains and inverse weights.
        let weights: Vec<f64> = vec![1e-60, 1e60, 1.0];
        let normalized = [
            [1.0, 0.0, 0.0],
            [1.0, 2e-5, 0.0],
            [1.0, 2e-5, 3e-6],
            [1.0, 2e-5, 4e-5],
        ];
        for gains in [[1.0; 4], [1e80, 1e-80, 1e40, 1e-40]] {
            let rows: Vec<Vec<f64>> = normalized
                .iter()
                .zip(gains)
                .map(|(r, g)| {
                    r.iter()
                        .zip(&weights)
                        .map(|(v, d)| v * g / d.sqrt())
                        .collect()
                })
                .collect();
            let c = component(&rows[..3], weights.clone());
            let norms = unit_norms(&c, &c.jac);
            let a = rank(&c.jac, &c.dcol, &norms, DEP_TOL).unwrap();
            assert_eq!(a.rank, 2);
            assert_eq!(a.dependent.len(), 1);
            assert_eq!(a.dependent[0].0, 2);
            assert_eq!(a.dependent[0].1[0].0, 1);
            assert!((a.dependent[0].1[0].1 - 1.0).abs() < 1e-8);
            assert!(a.shares[0] < 1e-12 && a.shares[1] < 1e-12);
            assert!((a.shares[2] - 1.0).abs() < 1e-12);
            let c = component(&rows, weights.clone());
            let norms = unit_norms(&c, &c.jac);
            let a = rank(&c.jac, &c.dcol, &norms, DEP_TOL).unwrap();
            assert_eq!(a.rank, 3);
            assert_eq!(a.dependent.iter().map(|r| r.0).collect::<Vec<_>>(), vec![2]);
            assert!(a.shares.iter().all(|v| v.abs() < 1e-12));
        }
    }

    #[test]
    fn weak_pivot_does_not_hide_an_exactly_determined_coordinate() {
        // Subtraction of the first original row from the second determines
        // the middle coordinate exactly. Inverse Gram projection at this
        // pivot can lose enough precision to call it mobile.
        let c = component(&[vec![1.0, 0.0, 1.0], vec![1.0, 2e-5, 1.0]], vec![1.0; 3]);
        let nrm = unit_norms(&c, &c.jac);
        let p = c.analysis_plans.get(&c.jac, 3, &[], Variant::Plain);
        let sparse = analyse_in(&p, &c, &c.jac, &nrm, true, DEP_TOL).unwrap();
        assert_eq!(sparse.rank, 2);
        assert!(weak_pivot(sparse.least_pivot, DEP_TOL));
        let q = FixedRows(&c.jac, vec![0.0; 2]);
        let mut w = Work::new(&c);
        let a = component_dependencies(&q, &c, &[0.0; 3], 1.0, &mut w, true);
        assert_eq!(a.rank, 2);
        eprintln!(
            "weak pivot {:.12e}: sparse {:?}, bounded {:?}",
            sparse.least_pivot, sparse.determined, a.determined
        );
        assert_eq!(a.determined.unwrap(), vec![false, true, false]);
        assert!(a.dependent.is_empty());

        // Same geometric construction below the established tolerance:
        // numerical rank deliberately remains one, not an unwanted rank boost.
        let c = component(&[vec![1.0, 0.0, 1.0], vec![1.0, 1e-6, 1.0]], vec![1.0; 3]);
        let q = FixedRows(&c.jac, vec![0.0; 2]);
        let a = component_dependencies(&q, &c, &[0.0; 3], 1.0, &mut Work::new(&c), true);
        assert_eq!(a.rank, 1);
        assert_eq!(a.dependent[0].row, 1);
        assert_eq!(a.determined.unwrap(), vec![false, false, false]);
    }

    #[test]
    fn large_or_invalid_components_do_not_enter_dense_reference() {
        for (m, n) in [(129, 1), (1, 65)] {
            let c = component(&vec![vec![1.0; n]; m], vec![1.0; n]);
            assert!(rank(&c.jac, &c.dcol, &unit_norms(&c, &c.jac), DEP_TOL).is_none());
        }
        let c = component(&[vec![1.0]], vec![1.0]);
        assert!(rank(&c.jac, &c.dcol, &[f64::INFINITY], DEP_TOL).is_none());
        assert!(rank(&c.jac, &[0.0], &[1.0], DEP_TOL).is_none());
    }
}
