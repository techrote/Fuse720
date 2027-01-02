// SPDX-License-Identifier: MIT
//! Removing an enclosure edge/fastener must not turn a stale multi-selection
//! into a partial drag of the surviving, correctly constrained geometry.
use mitcad_solver::{Constraint, DragGoal, EntityId, PointId, SolveOptions, SolveStatus, System};

struct Row {
    s: System,
    first: PointId,
    last: PointId,
    spare: PointId,
    hole: EntityId,
    other: EntityId,
}
fn row() -> Row {
    let mut s = System::new();
    let first = s.add_point(10., 8.);
    let last = s.add_point(90., 8.);
    let hole = s.add_circle(first, 3.).unwrap();
    let other = s.add_circle(last, 3.).unwrap();
    s.add_constraint(Constraint::HorizontalPoints(first, last))
        .unwrap();
    s.add_constraint(Constraint::HorizontalDistance {
        a: first,
        b: last,
        value: 80.,
        signed: true,
    })
    .unwrap();
    s.add_constraint(Constraint::Equal(hole, other)).unwrap();
    let spare = s.add_point(50., 35.);
    assert!(s.solve(&SolveOptions::default()).is_ok());
    Row {
        s,
        first,
        last,
        spare,
        hole,
        other,
    }
}
fn point(point: PointId, target: [f64; 2]) -> DragGoal {
    DragGoal::Point { point, target }
}
fn rad(entity: EntityId, target: f64) -> DragGoal {
    DragGoal::Radius { entity, target }
}
fn state(r: &Row) -> ([u64; 2], [u64; 2], [u64; 2], u64, u64) {
    (
        r.s.point(r.first).unwrap().map(f64::to_bits),
        r.s.point(r.last).unwrap().map(f64::to_bits),
        r.s.point(r.spare).unwrap().map(f64::to_bits),
        r.s.radius(r.hole).unwrap().to_bits(),
        r.s.radius(r.other).unwrap().to_bits(),
    )
}
fn valid_goals(r: &Row) -> [DragGoal; 3] {
    [
        point(r.first, [12., 14.]),
        point(r.spare, [55., 36.]),
        rad(r.hole, 4.),
    ]
}
fn assert_valid(r: &mut Row) {
    let goals = valid_goals(r);
    let result = r.s.drag(&goals, &SolveOptions::default());
    assert!(result.is_ok(), "{result:?}");
    let a = r.s.point(r.first).unwrap();
    let b = r.s.point(r.last).unwrap();
    assert!((a[0] - 12.).abs() < 1e-5 && (a[1] - 14.).abs() < 1e-5);
    assert!((b[0] - 92.).abs() < 1e-5 && (b[1] - 14.).abs() < 1e-5);
    assert_eq!(r.s.point(r.spare), Some([55., 36.]));
    assert!(
        (r.s.radius(r.hole).unwrap() - 4.).abs() < 1e-5
            && (r.s.radius(r.other).unwrap() - 4.).abs() < 1e-5
    );
    assert!(r.s.violated(1e-6).is_empty());
}
#[test]
fn stale_point_must_refuse_entire_multi_selection() {
    let mut r = row();
    let stale = r.s.add_point(20., 5.);
    r.s.remove_point(stale).unwrap();
    let replacement = r.s.add_point(20., 5.);
    assert_ne!(stale, replacement);
    let before = state(&r);
    let goals = valid_goals(&r);
    let bad = [
        goals[0].clone(),
        point(stale, [21., 6.]),
        goals[1].clone(),
        goals[2].clone(),
    ];
    let result = r.s.drag(&bad, &SolveOptions::default());
    println!(
        "stale point {:?}: {result:?}; before={before:?}, after={:?}",
        stale,
        state(&r)
    );
    assert_eq!(result.status, SolveStatus::NotConverged);
    assert_eq!(result.iterations, 0);
    assert!(result.conflicts.is_empty());
    assert_eq!(state(&r), before);
    assert_eq!(r.s.point(replacement), Some([20., 5.]));
    assert_valid(&mut r);
}
fn check_invalid_radius(deleted: bool) {
    let mut r = row();
    let a = r.s.add_point(20., 5.);
    let bad_entity = if deleted {
        let e = r.s.add_circle(a, 2.).unwrap();
        r.s.remove_entity(e).unwrap();
        e
    } else {
        let b = r.s.add_point(40., 5.);
        r.s.add_line(a, b).unwrap()
    };
    let before = state(&r);
    let goals = valid_goals(&r);
    let bad = [
        rad(bad_entity, 5.),
        goals[0].clone(),
        goals[1].clone(),
        goals[2].clone(),
    ];
    let result = r.s.drag(&bad, &SolveOptions::default());
    println!(
        "deleted={deleted}: {result:?}; before={before:?}, after={:?}",
        state(&r)
    );
    assert_eq!(result.status, SolveStatus::NotConverged);
    assert_eq!(result.iterations, 0);
    assert!(result.conflicts.is_empty());
    assert_eq!(state(&r), before);
    assert_valid(&mut r);
}
#[test]
fn wrong_kind_radius_refuses_entire_selection() {
    check_invalid_radius(false);
}
#[test]
fn deleted_radius_refuses_entire_selection() {
    check_invalid_radius(true);
}
#[test]
fn stale_single_target_is_not_success() {
    let mut r = row();
    let stale = r.s.add_point(20., 5.);
    r.s.remove_point(stale).unwrap();
    let before = state(&r);
    let result =
        r.s.drag(&[point(stale, [21., 6.])], &SolveOptions::default());
    println!("stale-only: {result:?}");
    assert_eq!(result.status, SolveStatus::NotConverged);
    assert_eq!(result.iterations, 0);
    assert!(result.conflicts.is_empty());
    assert_eq!(state(&r), before);
}
#[test]
fn ordinary_pair_and_empty_solve_remain_valid() {
    let mut r = row();
    let before = state(&r);
    assert!(r.s.drag(&[], &SolveOptions::default()).is_ok());
    assert_eq!(state(&r), before);
    assert_valid(&mut r);
    println!("normal={:?}", state(&r));
}
