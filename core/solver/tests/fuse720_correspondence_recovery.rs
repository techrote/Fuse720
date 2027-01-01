// SPDX-License-Identifier: MIT
//! A persistent tangent/symmetric correspondence must be chosen from valid geometry.
use mitcad_solver::{Constraint, Error, SolveOptions, System};

fn rejected(s: &mut System, c: Constraint) {
    let before = s.constraints().count();
    let result = s.add_constraint(c);
    assert!(matches!(result, Err(Error::InvalidValue(_))), "{result:?}");
    assert_eq!(s.constraints().count(), before);
}

#[test]
fn line_round_tangent_requires_finite_side() {
    for invalid in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        let mut s = System::new();
        let a = s.add_point(0.0, 0.0);
        let b = s.add_point(10.0, 0.0);
        let line = s.add_line(a, b).unwrap();
        s.add_constraint(Constraint::FixEntity(line)).unwrap();
        let p = s.add_point(5.0, invalid);
        let circle = s.add_circle(p, 2.0).unwrap();
        let tangent = Constraint::Tangent(line, circle);
        let bits = s.point(p).unwrap().map(f64::to_bits);
        rejected(&mut s, tangent.clone());
        assert_eq!(s.point(p).unwrap().map(f64::to_bits), bits);
        s.set_point(p, [5.0, -2.0]).unwrap();
        s.add_constraint(tangent).unwrap();
        assert!(s.solve(&SolveOptions::default()).is_ok());
        assert!((s.point(p).unwrap()[1] + s.radius(circle).unwrap()).abs() < 1e-7);
    }
}

#[test]
fn round_round_tangent_requires_finite_branch_distances() {
    for invalid in [f64::NAN, f64::INFINITY, -1e308] {
        let mut s = System::new();
        let a = s.add_point(0.0, 0.0);
        let b = s.add_point(invalid, 0.0);
        let outer = s.add_circle(a, 5.0).unwrap();
        let inner = s.add_circle(b, 2.0).unwrap();
        s.add_constraint(Constraint::FixEntity(outer)).unwrap();
        let tangent = Constraint::Tangent(outer, inner);
        rejected(&mut s, tangent.clone());
        s.set_point(b, [3.0, 0.0]).unwrap();
        s.add_constraint(tangent).unwrap();
        assert!(s.solve(&SolveOptions::default()).is_ok());
        assert!((s.point(b).unwrap()[0] + s.radius(inner).unwrap() - 5.0).abs() < 1e-7);
    }
}

#[test]
fn mirrored_lines_require_finite_nearest_endpoint() {
    for about_point in [false, true] {
        let mut s = System::new();
        let o = s.add_point(0.0, 0.0);
        let end = s.add_point(0.0, 10.0);
        let axis = s.add_line(o, end).unwrap();
        let p = s.add_point(-2.0, 1.0);
        let q = s.add_point(-6.0, 4.0);
        let a = s.add_line(p, q).unwrap();
        let x = s.add_point(6.0, f64::NAN);
        let y = s.add_point(2.0, if about_point { -1.0 } else { 1.0 });
        let b = s.add_line(x, y).unwrap();
        s.add_constraint(Constraint::FixEntity(axis)).unwrap();
        s.add_constraint(Constraint::FixEntity(a)).unwrap();
        let relation = if about_point {
            Constraint::SymmetricAbout {
                a,
                b,
                center: o,
                radii: true,
            }
        } else {
            Constraint::SymmetricEntities { a, b, axis }
        };
        rejected(&mut s, relation.clone());
        s.set_point(x, [6.0, if about_point { -4.0 } else { 4.0 }])
            .unwrap();
        s.add_constraint(relation).unwrap();
        assert!(s.solve(&SolveOptions::default()).is_ok());
        let [xx, xy] = s.point(x).unwrap();
        let [yx, yy] = s.point(y).unwrap();
        assert!(
            (xx - 6.0).abs() < 1e-7 && (xy - if about_point { -4.0 } else { 4.0 }).abs() < 1e-7
        );
        assert!(
            (yx - 2.0).abs() < 1e-7 && (yy - if about_point { -1.0 } else { 1.0 }).abs() < 1e-7
        );
    }
}

#[test]
fn overflowing_directions_cannot_create_false_tie() {
    let mut s = System::new();
    let o = s.add_point(0.0, 0.0);
    let end = s.add_point(0.0, 1e200);
    let axis = s.add_line(o, end).unwrap();
    let p = s.add_point(-2.0, 1.0);
    let q = s.add_point(-6.0, 4.0);
    let a = s.add_line(p, q).unwrap();
    let x = s.add_point(6.0, 4.0);
    let y = s.add_point(2.0, 1.0);
    let b = s.add_line(x, y).unwrap();
    let circle = s.add_circle(p, 2.0).unwrap();
    rejected(&mut s, Constraint::SymmetricEntities { a, b, axis });
    rejected(&mut s, Constraint::Tangent(axis, circle));
    s.set_point(end, [0.0, 10.0]).unwrap();
    s.add_constraint(Constraint::FixEntity(axis)).unwrap();
    s.add_constraint(Constraint::FixEntity(a)).unwrap();
    s.add_constraint(Constraint::SymmetricEntities { a, b, axis })
        .unwrap();
    s.add_constraint(Constraint::Tangent(axis, circle)).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    assert_eq!(s.point(p).unwrap(), [-2.0, 1.0]);
    assert_eq!(s.point(x).unwrap(), [6.0, 4.0]);
}

#[test]
fn explicitly_paired_symmetry_points_can_still_be_repaired() {
    let mut s = System::new();
    let o = s.add_point(0.0, 0.0);
    let end = s.add_point(0.0, 10.0);
    let axis = s.add_line(o, end).unwrap();
    let p = s.add_point(-2.0, 1.0);
    let q = s.add_point(f64::NAN, 1.0);
    s.add_constraint(Constraint::FixEntity(axis)).unwrap();
    s.add_constraint(Constraint::FixPoint(p)).unwrap();
    s.add_constraint(Constraint::SymmetricPoints { a: p, b: q, axis })
        .unwrap();
    s.set_point(q, [3.0, 1.5]).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(q).unwrap();
    assert!((x - 2.0).abs() < 1e-7 && (y - 1.0).abs() < 1e-7);
}
