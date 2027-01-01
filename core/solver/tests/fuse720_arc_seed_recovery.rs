// SPDX-License-Identifier: MIT
//! Transactional hidden parameter recovery for linked elliptical arcs.
use mitcad_solver::{Constraint, PointId, SolveOptions, System};

fn xy(t: f64) -> [f64; 2] {
    [10.0 * t.cos(), 5.0 * t.sin()]
}

fn add_at(s: &mut System, x: [f64; 2]) -> PointId {
    s.add_point(x[0], x[1])
}

fn assert_fixed_solves(s: &mut System, arc: mitcad_solver::EntityId, p: [PointId; 4]) {
    let expected = p.map(|id| s.point(id).unwrap());
    s.add_constraint(Constraint::FixEntity(arc)).unwrap();
    s.add_constraint(Constraint::FixPoint(p[2])).unwrap();
    s.add_constraint(Constraint::FixPoint(p[3])).unwrap();
    let result = s.solve(&SolveOptions::default());
    assert!(
        result.is_ok(),
        "repaired fixed arc did not solve: {result:?}"
    );
    for (id, at) in p.into_iter().zip(expected) {
        let actual = s.point(id).unwrap();
        assert!((actual[0] - at[0]).hypot(actual[1] - at[1]) < 1e-8);
    }
}

#[test]
fn rejected_nonfinite_and_overflowed_arc_creation_is_transactional() {
    for (major, end) in [
        ([10.0, 0.0], [f64::NAN, 0.0]),
        ([10.0, 0.0], [f64::INFINITY, 0.0]),
        ([1e200, 0.0], xy(3.6)),
    ] {
        let mut s = System::new();
        let p = [
            s.add_point(0.0, 0.0),
            add_at(&mut s, major),
            add_at(&mut s, xy(2.8)),
            add_at(&mut s, end),
        ];
        let before = format!("{s:?}");
        let attempt = s.add_elliptical_arc(p[0], p[1], 5.0, p[2], p[3]);
        assert!(
            attempt.is_err(),
            "bad hidden seed accepted: {major:?} {end:?}"
        );
        assert_eq!(
            format!("{s:?}"),
            before,
            "failed creation mutated solver state"
        );
        s.set_point(p[1], [10.0, 0.0]).unwrap();
        s.set_point(p[3], xy(3.6)).unwrap();
        let arc = s.add_elliptical_arc(p[0], p[1], 5.0, p[2], p[3]).unwrap();
        assert_fixed_solves(&mut s, arc, p);
    }
}

#[test]
fn rejected_reseat_preserves_both_hidden_parameters_and_can_retry() {
    let mut s = System::new();
    let p = [
        s.add_point(0.0, 0.0),
        s.add_point(10.0, 0.0),
        add_at(&mut s, xy(2.8)),
        add_at(&mut s, xy(3.6)),
    ];
    let arc = s.add_elliptical_arc(p[0], p[1], 5.0, p[2], p[3]).unwrap();
    // The first end has a valid new seed; the second is temporarily invalid.
    s.set_point(p[2], [10.0, 0.0]).unwrap();
    s.set_minor_radius(arc, 0.1).unwrap();
    s.set_point(p[3], [0.0, f64::MAX]).unwrap();
    let before = format!("{s:?}");
    assert!(
        s.seat_elliptical_arc_ends(arc).is_err(),
        "bad second end accepted"
    );
    assert_eq!(format!("{s:?}"), before, "first end partially reseated");
    s.set_minor_radius(arc, 5.0).unwrap();
    s.set_point(p[2], xy(2.85)).unwrap();
    s.set_point(p[3], xy(3.65)).unwrap();
    s.seat_elliptical_arc_ends(arc).unwrap();
    assert_fixed_solves(&mut s, arc, p);
}
