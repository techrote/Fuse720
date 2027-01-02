// SPDX-License-Identifier: MIT
//! Rejected explicit spline-contact picks must not move or reweight a hidden branch.
use mitcad_solver::{Constraint, ConstraintId, EntityId, PointId, SolveOptions, System};

fn crossing() -> (
    System,
    ConstraintId,
    EntityId,
    EntityId,
    [PointId; 3],
    [PointId; 2],
) {
    let mut s = System::new();
    let ctrl = [
        s.add_point(0., 0.),
        s.add_point(12., 8.),
        s.add_point(24., 0.),
    ];
    let spline = s.add_bspline(2, &ctrl, None, None).unwrap();
    let ends = [s.add_point(-2., 1.5), s.add_point(26., 1.8)];
    let line = s.add_line(ends[0], ends[1]).unwrap();
    let id = s
        .add_constraint(Constraint::Perpendicular(line, spline))
        .unwrap();
    (s, id, spline, line, ctrl, ends)
}

fn refuse_unchanged(s: &mut System, id: ConstraintId, near: f64) {
    let before = format!("{s:?}");
    assert!(
        s.seat_perpendicular_contact(id, near).is_err(),
        "invalid pick/geometry accepted: {near}"
    );
    assert_eq!(
        format!("{s:?}"),
        before,
        "rejected pick modified hidden branch or cache"
    );
}

fn assert_retry(mut s: System, original: System, id: ConstraintId, ctrl: [PointId; 3]) {
    let mut clean = original;
    for target in [&mut s, &mut clean] {
        for p in ctrl {
            target.add_constraint(Constraint::FixPoint(p)).unwrap();
        }
        target.seat_perpendicular_contact(id, 0.85).unwrap();
        assert!(target.solve(&SolveOptions::default()).is_ok());
        assert_eq!(target.analyze().dof, 3);
    }
    for p in s.points() {
        let actual = s.point(p).unwrap();
        let expected = clean.point(p).unwrap();
        assert!((actual[0] - expected[0]).hypot(actual[1] - expected[1]) < 1e-8);
    }
}

#[test]
fn nonfinite_pick_is_not_an_endpoint_and_repaired_pick_preserves_branch() {
    let (mut s, id, _, _, ctrl, _) = crossing();
    s.seat_perpendicular_contact(id, 0.85).unwrap();
    let clean = s.clone();
    for invalid in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        refuse_unchanged(&mut s, id, invalid);
    }
    assert_retry(s, clean, id, ctrl);
}

#[test]
fn overflowed_picked_weight_is_refused_without_changing_original_contact() {
    let (mut s, id, _, _, ctrl, _) = crossing();
    s.seat_perpendicular_contact(id, 0.85).unwrap();
    s.set_point(ctrl[1], [5e153, 0.]).unwrap();
    let clean = s.clone();
    refuse_unchanged(&mut s, id, 0.3);
    let mut clean = clean;
    for target in [&mut s, &mut clean] {
        target.set_point(ctrl[1], [12., 8.]).unwrap();
    }
    assert_retry(s, clean, id, ctrl);
}

#[test]
fn unrepresentable_line_is_not_silently_treated_as_no_crossing() {
    let (mut s, id, _, _, ctrl, ends) = crossing();
    s.seat_perpendicular_contact(id, 0.85).unwrap();
    s.set_point(ends[1], [f64::MAX, 0.]).unwrap();
    let clean = s.clone();
    refuse_unchanged(&mut s, id, 0.2);
    let mut clean = clean;
    for target in [&mut s, &mut clean] {
        target.set_point(ends[1], [26., 1.8]).unwrap();
    }
    assert_retry(s, clean, id, ctrl);
}

#[test]
fn finite_out_of_range_picks_still_clamp_to_domain() {
    let (s, id, _, _, _, _) = crossing();
    for (outside, endpoint) in [(-1., 0.), (2., 1.)] {
        let (mut a, mut b) = (s.clone(), s.clone());
        a.seat_perpendicular_contact(id, outside).unwrap();
        b.seat_perpendicular_contact(id, endpoint).unwrap();
        assert_eq!(format!("{a:?}"), format!("{b:?}"));
    }
}
