// SPDX-License-Identifier: MIT
//! Failed creation of a curve-contact parameter must not poison a sketch.
use mitcad_solver::{Constraint, SolveOptions, SolveStatus, System};

#[test]
fn invalid_point_contact_can_be_retried_after_geometry_repair() {
    for invalid in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        let mut s = System::new();
        let c = s.add_point(0.0, 0.0);
        let a = s.add_point(4.0, 0.0);
        let ellipse = s.add_ellipse(c, a, 2.0).unwrap();
        s.add_constraint(Constraint::FixEntity(ellipse)).unwrap();
        let p = s.add_point(invalid, 2.0);
        let before = s.constraints().count();
        let bits = s.point(p).unwrap().map(f64::to_bits);
        let attempted = s.add_constraint(Constraint::PointOnCurve(p, ellipse));
        if attempted.is_ok() {
            s.set_point(p, [0.0, 2.0]).unwrap();
            let result = s.solve(&SolveOptions::default());
            panic!(
                "invalid hidden contact accepted; after repair: {:?}",
                result.status
            );
        }
        assert_eq!(s.constraints().count(), before);
        assert_eq!(s.point(p).unwrap().map(f64::to_bits), bits);
        assert_eq!(
            s.solve(&SolveOptions::default()).status,
            SolveStatus::NotConverged
        );
        s.set_point(p, [0.0, 2.0]).unwrap();
        s.add_constraint(Constraint::PointOnCurve(p, ellipse))
            .unwrap();
        assert!(s.solve(&SolveOptions::default()).is_ok());
        let point = s.point(p).unwrap();
        assert!(point[0].abs() < 1e-7 && (point[1] - 2.0).abs() < 1e-7);
        assert_eq!(s.analyze().dof, 1);
    }
}

#[test]
fn overflowed_contact_weight_is_refused_without_poisoning_retry() {
    let mut s = System::new();
    let c = s.add_point(0.0, 0.0);
    let a = s.add_point(1e200, 0.0);
    let ellipse = s.add_ellipse(c, a, 2.0).unwrap();
    let p = s.add_point(0.0, 2.0);
    let before = s.constraints().count();
    let attempt = s.add_constraint(Constraint::PointOnCurve(p, ellipse));
    if attempt.is_ok() {
        s.set_point(a, [4.0, 0.0]).unwrap();
        let result = s.solve(&SolveOptions::default());
        panic!(
            "overflowed contact weight accepted; after repair: {:?}",
            result.status
        );
    }
    assert_eq!(s.constraints().count(), before);
    s.set_point(a, [4.0, 0.0]).unwrap();
    s.add_constraint(Constraint::FixEntity(ellipse)).unwrap();
    s.add_constraint(Constraint::PointOnCurve(p, ellipse))
        .unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    assert_eq!(s.analyze().dof, 1);
}
