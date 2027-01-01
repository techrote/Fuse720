// SPDX-License-Identifier: MIT
//! Inferred dimension sides must not silently select a branch from NaN.
use mitcad_solver::{Anchor, Constraint, Error, SolveOptions, SolveStatus, SpacingMode, System};

fn rejected(result: Result<mitcad_solver::ConstraintId, Error>) {
    assert!(
        matches!(result, Err(Error::InvalidValue(_))),
        "expected invalid branch: {result:?}"
    );
}

#[test]
fn unsigned_axis_dimension_refuses_nonfinite_side_then_preserves_repaired_branch() {
    for invalid in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        for horizontal in [true, false] {
            for continuation in [true, false] {
                let mut s = System::new();
                let p = s.add_point(0.0, 0.0);
                let q = s.add_point(
                    if horizontal { invalid } else { 1.0 },
                    if horizontal { 1.0 } else { invalid },
                );
                s.add_constraint(Constraint::FixPoint(p)).unwrap();
                let dim = if horizontal {
                    Constraint::HorizontalDistance {
                        a: p,
                        b: q,
                        value: 5.0,
                        signed: false,
                    }
                } else {
                    Constraint::VerticalDistance {
                        a: p,
                        b: q,
                        value: 5.0,
                        signed: false,
                    }
                };
                let before = s.constraints().count();
                let bits = s.point(q).unwrap().map(f64::to_bits);
                rejected(s.add_constraint(dim.clone()));
                assert_eq!(s.constraints().count(), before);
                assert_eq!(s.point(q).unwrap().map(f64::to_bits), bits);
                assert_eq!(
                    s.solve(&SolveOptions::default()).status,
                    SolveStatus::NotConverged
                );
                s.set_point(q, if horizontal { [-5.0, 1.0] } else { [1.0, -5.0] })
                    .unwrap();
                let id = s.add_constraint(dim).unwrap();
                let opts = SolveOptions {
                    continuation,
                    ..SolveOptions::default()
                };
                for target in [5.0, 8.0, 3.0] {
                    s.set_dimension_value(id, target).unwrap();
                    assert!(s.solve(&opts).is_ok());
                    let pt = s.point(q).unwrap();
                    assert!(
                        (pt[usize::from(!horizontal)] + target).abs() < 1e-7,
                        "{pt:?}"
                    );
                    assert!((pt[usize::from(horizontal)] - 1.0).abs() < 1e-7);
                    assert!((s.measure(id).unwrap() - target).abs() < 1e-7);
                }
                assert_eq!(s.analyze().dof, 1);
            }
        }
    }
}

#[test]
fn explicit_signed_axis_dimension_can_still_be_repaired() {
    let mut s = System::new();
    let p = s.add_point(0.0, 0.0);
    let q = s.add_point(f64::NAN, f64::INFINITY);
    s.add_constraint(Constraint::FixPoint(p)).unwrap();
    let h = s
        .add_constraint(Constraint::HorizontalDistance {
            a: p,
            b: q,
            value: -5.0,
            signed: true,
        })
        .unwrap();
    let v = s
        .add_constraint(Constraint::VerticalDistance {
            a: p,
            b: q,
            value: 3.0,
            signed: true,
        })
        .unwrap();
    assert_eq!(
        s.solve(&SolveOptions::default()).status,
        SolveStatus::NotConverged
    );
    s.set_point(q, [-5.0, 3.0]).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    s.set_dimension_value(h, 7.0).unwrap();
    s.set_dimension_value(v, -4.0).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(q).unwrap();
    assert!((x - 7.0).abs() < 1e-7 && (y + 4.0).abs() < 1e-7, "{x}, {y}");
    assert_eq!(s.analyze().dof, 0);
}

#[test]
fn inferred_point_line_distance_retries_on_correct_side() {
    let mut s = System::new();
    let p = s.add_point(0.0, 0.0);
    let q = s.add_point(10.0, 0.0);
    let line = s.add_line(p, q).unwrap();
    s.add_constraint(Constraint::FixEntity(line)).unwrap();
    let r = s.add_point(2.0, f64::NAN);
    let dim = Constraint::PointLineDistance {
        point: r,
        line,
        value: 4.0,
    };
    let before = s.constraints().count();
    rejected(s.add_constraint(dim.clone()));
    assert_eq!(s.constraints().count(), before);
    s.set_point(r, [2.0, -4.0]).unwrap();
    let d = s.add_constraint(dim).unwrap();
    s.set_dimension_value(d, 6.0).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(r).unwrap();
    assert!((x - 2.0).abs() < 1e-7 && (y + 6.0).abs() < 1e-7);
    assert!((s.measure(d).unwrap() - 6.0).abs() < 1e-7);
}

#[test]
fn directional_spacing_rejects_invalid_projected_branch() {
    let mut s = System::new();
    let a = s.add_point(0.0, 0.0);
    let b = s.add_point(f64::NAN, 1.0);
    s.add_constraint(Constraint::FixPoint(a)).unwrap();
    let d = Constraint::Spacing {
        a: Anchor::Point(a),
        b: Anchor::Point(b),
        mode: SpacingMode::Horizontal,
        value: 5.0,
    };
    rejected(s.add_constraint(d.clone()));
    s.set_point(b, [-5.0, 1.0]).unwrap();
    let id = s.add_constraint(d).unwrap();
    s.set_dimension_value(id, 7.0).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(b).unwrap();
    assert!((x + 7.0).abs() < 1e-7 && (y - 1.0).abs() < 1e-7);
}

#[test]
fn inferred_angle_does_not_guess_clockwise_or_supplement_from_invalid_line() {
    for supplement in [None, Some(false)] {
        let mut s = System::new();
        let p = s.add_point(0.0, 0.0);
        let q = s.add_point(4.0, 0.0);
        let r = s.add_point(2.0, f64::NAN);
        let a = s.add_line(p, q).unwrap();
        let b = s.add_line(p, r).unwrap();
        s.add_constraint(Constraint::FixEntity(a)).unwrap();
        let dim = Constraint::Angle {
            a,
            b,
            value: std::f64::consts::FRAC_PI_4,
            supplement,
        };
        rejected(s.add_constraint(dim.clone()));
        s.set_point(r, [2.0, -2.0]).unwrap();
        let id = s.add_constraint(dim).unwrap();
        s.set_dimension_value(id, std::f64::consts::FRAC_PI_3)
            .unwrap();
        assert!(s.solve(&SolveOptions::default()).is_ok());
        let [x, y] = s.point(r).unwrap();
        assert!(
            x > 0.0 && y < 0.0 && (y.atan2(x) + std::f64::consts::FRAC_PI_3).abs() < 1e-7,
            "{x}, {y}"
        );
    }
}

#[test]
fn finite_but_overflowed_axis_difference_cannot_seed_side() {
    let mut s = System::new();
    let a = s.add_point(-1e308, 0.0);
    let b = s.add_point(1e308, 0.0);
    let d = Constraint::HorizontalDistance {
        a,
        b,
        value: 3.0,
        signed: false,
    };
    rejected(s.add_constraint(d.clone()));
    s.set_point(a, [0.0, 0.0]).unwrap();
    s.set_point(b, [-3.0, 0.0]).unwrap();
    s.add_constraint(Constraint::FixPoint(a)).unwrap();
    s.add_constraint(d).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    assert_eq!(s.point(b).unwrap(), [-3.0, 0.0]);
}

#[test]
fn inferred_line_distance_and_along_spacing_refuse_overflowed_directions() {
    // An overflowing norm would normalize a finite line down to zero,
    // selecting the positive tie rule even though the repaired line is valid.
    let mut s = System::new();
    let a = s.add_point(0.0, 0.0);
    let b = s.add_point(1e200, 0.0);
    let line = s.add_line(a, b).unwrap();
    let p = s.add_point(2.0, -4.0);
    let q = s.add_point(8.0, -4.0);
    let other = s.add_line(p, q).unwrap();
    let ld = Constraint::LineDistance {
        a: line,
        b: other,
        value: 4.0,
    };
    let spacing = Constraint::Spacing {
        a: Anchor::Point(a),
        b: Anchor::Point(p),
        mode: SpacingMode::Along(line),
        value: 2.0,
    };
    rejected(s.add_constraint(ld.clone()));
    rejected(s.add_constraint(spacing.clone()));
    s.set_point(b, [10.0, 0.0]).unwrap();
    s.add_constraint(Constraint::FixEntity(line)).unwrap();
    s.add_constraint(Constraint::Parallel(line, other)).unwrap();
    let id = s.add_constraint(ld).unwrap();
    let sid = s.add_constraint(spacing).unwrap();
    s.set_dimension_value(id, 6.0).unwrap();
    s.set_dimension_value(sid, 3.0).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(p).unwrap();
    let [_, qy] = s.point(q).unwrap();
    assert!((x - 3.0).abs() < 1e-7 && (y + 6.0).abs() < 1e-7 && (qy + 6.0).abs() < 1e-7);
}

#[test]
fn non_directional_spacing_retains_branch_independent_import_recovery() {
    let mut s = System::new();
    let a = s.add_point(0.0, 0.0);
    let b = s.add_point(f64::NAN, 0.0);
    s.add_constraint(Constraint::FixPoint(a)).unwrap();
    let dim = Constraint::Spacing {
        a: Anchor::Point(a),
        b: Anchor::Point(b),
        mode: SpacingMode::PointToPoint,
        value: 5.0,
    };
    let id = s.add_constraint(dim).unwrap();
    assert_eq!(
        s.solve(&SolveOptions::default()).status,
        SolveStatus::NotConverged
    );
    s.set_point(b, [-5.0, 0.0]).unwrap();
    s.set_dimension_value(id, 8.0).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    assert!((s.measure(id).unwrap() - 8.0).abs() < 1e-7);
    let [x, y] = s.point(b).unwrap();
    assert!((x + 8.0).abs() < 1e-7 && y.abs() < 1e-7);
}

#[test]
fn finite_angle_products_may_overflow_and_must_not_select_an_arbitrary_branch() {
    let mut s = System::new();
    let p = s.add_point(0.0, 0.0);
    let q = s.add_point(1e200, 0.0);
    let r = s.add_point(1e200, -1e200);
    let a = s.add_line(p, q).unwrap();
    let b = s.add_line(p, r).unwrap();
    let dim = Constraint::Angle {
        a,
        b,
        value: std::f64::consts::FRAC_PI_4,
        supplement: None,
    };
    rejected(s.add_constraint(dim.clone()));
    s.set_point(q, [4.0, 0.0]).unwrap();
    s.set_point(r, [2.0, -2.0]).unwrap();
    s.add_constraint(Constraint::FixEntity(a)).unwrap();
    s.add_constraint(dim).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    assert_eq!(s.point(r).unwrap(), [2.0, -2.0]);
}
