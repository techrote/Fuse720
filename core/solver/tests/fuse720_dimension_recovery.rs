// SPDX-License-Identifier: MIT
//! A dimension measured at invalid imported geometry must not poison later
//! finite edits. Native public API only; compare to an independent clean sketch.
use mitcad_solver::{Constraint, ConstraintId, PointId, SolveOptions, SolveStatus, System};

fn sketch(x: f64) -> (System, PointId, PointId, ConstraintId) {
    let mut s = System::new();
    let p = s.add_point(2.0, -3.0);
    let q = s.add_point(x, -3.0);
    s.add_constraint(Constraint::FixPoint(p)).unwrap();
    s.add_constraint(Constraint::HorizontalPoints(p, q))
        .unwrap();
    let d = s
        .add_constraint(Constraint::Distance {
            a: p,
            b: q,
            value: 5.0,
        })
        .unwrap();
    (s, p, q, d)
}

fn check_solved(s: &System, p: PointId, q: PointId, d: ConstraintId, target: f64) {
    assert_eq!(s.point(p).unwrap(), [2.0, -3.0]);
    let x = s.point(q).unwrap();
    assert!(x.iter().all(|v| v.is_finite()));
    assert!(
        (x[0] - (2.0 + target)).abs() < 1e-7,
        "point {x:?} target {target}"
    );
    assert!((x[1] + 3.0).abs() < 1e-7);
    assert_eq!(s.dimension_value(d), Some(target));
    assert!((s.measure(d).unwrap() - target).abs() < 1e-7);
}

#[test]
fn invalid_initial_dimension_history_recovers_like_cold_sketch() {
    for initial in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY, 1e200] {
        for continuation in [true, false] {
            let opts = SolveOptions {
                continuation,
                ..SolveOptions::default()
            };
            let (mut s, p, q, d) = sketch(initial);
            assert!(
                s.measure(d).is_some_and(|v| !v.is_finite()),
                "fixture {initial}"
            );
            let before = s.point(q).unwrap().map(f64::to_bits);
            let invalid = s.solve(&opts);
            assert_eq!(
                invalid.status,
                SolveStatus::NotConverged,
                "invalid {initial}: {invalid:?}"
            );
            assert_eq!(s.point(q).unwrap().map(f64::to_bits), before);
            assert_eq!(s.dimension_value(d), Some(5.0));
            s.set_point(q, [7.0, -3.0]).unwrap();
            s.set_dimension_value(d, 8.0).unwrap();
            let (mut fresh, fp, fq, fd) = sketch(7.0);
            fresh.set_dimension_value(fd, 8.0).unwrap();
            assert!(fresh.solve(&opts).is_ok());
            check_solved(&fresh, fp, fq, fd, 8.0);
            let result = s.solve(&opts);
            assert!(
                result.is_ok(),
                "recovered {initial}, continuation={continuation}: {result:?}"
            );
            check_solved(&s, p, q, d, 8.0);
            assert!((s.point(q).unwrap()[0] - fresh.point(fq).unwrap()[0]).abs() < 1e-7);
            // Warm subsequent edits must still meet the requested value.
            for target in [3.0, 21.0, 5.0] {
                s.set_dimension_value(d, target).unwrap();
                fresh.set_dimension_value(fd, target).unwrap();
                assert!(s.solve(&opts).is_ok());
                assert!(fresh.solve(&opts).is_ok());
                check_solved(&s, p, q, d, target);
                check_solved(&fresh, fp, fq, fd, target);
            }
            assert_eq!(s.analyze().dof, fresh.analyze().dof);
            assert_eq!(s.analyze().dof, 0);
        }
    }
}

#[test]
fn already_satisfied_dimension_survives_a_failed_warm_solve() {
    let opts = SolveOptions::default();
    let (mut s, p, q, d) = sketch(7.0);
    assert!(s.solve(&opts).is_ok());
    assert!(s.set_point(q, [f64::NAN, -3.0]).is_err());
    check_solved(&s, p, q, d, 5.0);
    s.set_point(q, [1e200, -3.0]).unwrap();
    assert_eq!(s.solve(&opts).status, SolveStatus::NotConverged);
    assert_eq!(s.point(q).unwrap(), [1e200, -3.0]);
    s.set_point(q, [7.0, -3.0]).unwrap();
    s.set_dimension_value(d, 11.0).unwrap();
    assert!(s.solve(&opts).is_ok());
    check_solved(&s, p, q, d, 11.0);
    assert_eq!(s.analyze().dof, 0);
}

#[test]
fn repaired_geometry_already_at_target_establishes_history() {
    let opts = SolveOptions::default();
    let (mut s, p, q, d) = sketch(f64::NAN);
    assert_eq!(s.solve(&opts).status, SolveStatus::NotConverged);
    s.set_point(q, [7.0, -3.0]).unwrap();
    // Corrected geometry already measures the unchanged target. No synthetic
    // continuation step is needed, but later warm edits must still work.
    assert!(s.solve(&opts).is_ok());
    check_solved(&s, p, q, d, 5.0);
    s.set_dimension_value(d, 9.0).unwrap();
    assert!(s.solve(&opts).is_ok());
    check_solved(&s, p, q, d, 9.0);
}
