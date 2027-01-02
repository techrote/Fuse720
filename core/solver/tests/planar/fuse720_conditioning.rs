// SPDX-License-Identifier: MIT
//! Near-tangent two-anchor linkage: the same analytically specified
//! dimensions have two mirror roots. Cold and warm solutions on each
//! declared side must agree without changing the analysis tolerance.
use mitcad_solver::{Constraint, PointId, SolveOptions, System};

fn shape(
    span: f64,
    height: f64,
    side: f64,
    perturb: f64,
) -> (
    System,
    PointId,
    mitcad_solver::ConstraintId,
    mitcad_solver::ConstraintId,
) {
    let mut s = System::new();
    let a = s.add_point(0.0, 0.0);
    let b = s.add_point(span, 0.0);
    let p = s.add_point(
        span * 0.5 + span * perturb * 1e-5,
        side * height * (1.0 + perturb * 0.2),
    );
    s.add_constraint(Constraint::FixPoint(a)).unwrap();
    s.add_constraint(Constraint::FixPoint(b)).unwrap();
    let r = (span * 0.5).hypot(height);
    let left = s
        .add_constraint(Constraint::Distance { a, b: p, value: r })
        .unwrap();
    let right = s
        .add_constraint(Constraint::Distance {
            a: b,
            b: p,
            value: r,
        })
        .unwrap();
    (s, p, left, right)
}
fn check(s: &mut System, p: PointId, span: f64, height: f64, side: f64) -> [f64; 2] {
    let result = s.solve(&SolveOptions {
        tolerance: 1e-14,
        ..SolveOptions::default()
    });
    assert!(
        result.is_ok(),
        "span {span} h {height} side {side}: {result:?}"
    );
    let got = s.point(p).unwrap();
    assert!((got[0] - span * 0.5).abs() < 1e-8 * span);
    assert!(got[1] * side > 0.0);
    assert!(
        (got[1] - height * side).abs() < height * 0.02,
        "span {span}, target {}, actual {}",
        height * side,
        got[1]
    );
    let a = s.analyze();
    assert_eq!(a.dof, 0, "span {span} h {height} side {side}");
    assert!(a.conflicts.is_empty() && a.redundant.is_empty());
    got
}
#[test]
fn mixed_scale_nearly_dependent_linkages_preserve_chosen_root_warm_and_cold() {
    for span in [0.01, 1.0, 1000.0] {
        for side in [-1.0, 1.0] {
            let (mut warm, p, left, right) = shape(span, span * 2e-4, side, 0.3);
            check(&mut warm, p, span, span * 2e-4, side);
            for ratio in [1.2e-4, 7.5e-5, 5e-5, 1.5e-4, 2e-4] {
                let h = span * ratio;
                let r = (span * 0.5).hypot(h);
                warm.set_dimension_value(left, r).unwrap();
                warm.set_dimension_value(right, r).unwrap();
                let w = check(&mut warm, p, span, h, side);
                let (mut cold, c, _, _) = shape(span, h, side, 0.4);
                let c = check(&mut cold, c, span, h, side);
                assert!((w[1] - c[1]).abs() < h * 0.025);
            }
        }
    }
}
