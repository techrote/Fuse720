// SPDX-License-Identifier: MIT
//! Overlapping drag selections must not multiply a physical goal or choose
//! between inconsistent targets by input order.
use mitcad_solver::{Constraint, DragGoal, PointId, SolveOptions, SolveStatus, System};

fn goal(point: PointId, target: [f64; 2]) -> DragGoal {
    DragGoal::Point { point, target }
}

fn pair() -> (System, PointId, PointId, PointId) {
    let mut s = System::new();
    let a = s.add_point(0.0, 0.0);
    let b = s.add_point(10.0, 0.0);
    let independent = s.add_point(40.0, 12.0);
    let line = s.add_line(a, b).unwrap();
    s.add_constraint(Constraint::Horizontal(line)).unwrap();
    assert!(s.solve(&SolveOptions::default()).is_ok());
    (s, a, b, independent)
}

#[test]
fn repeated_goal_is_identical_to_single_selection() {
    let (mut ordinary, a, b, spare) = pair();
    let normal = [goal(a, [2.0, 2.0]), goal(b, [14.0, 8.0])];
    assert!(ordinary.drag(&normal, &SolveOptions::default()).is_ok());
    let expected = [
        ordinary.point(a).unwrap(),
        ordinary.point(b).unwrap(),
        ordinary.point(spare).unwrap(),
    ];
    assert!((expected[0][1] - expected[1][1]).abs() < 1e-6);
    for mult in [2, 4, 8] {
        let (mut repeated, a, b, spare) = pair();
        let mut goals = vec![goal(a, [2.0, 2.0]); mult];
        goals.push(goal(b, [14.0, 8.0]));
        let result = repeated.drag(&goals, &SolveOptions::default());
        let got = [
            repeated.point(a).unwrap(),
            repeated.point(b).unwrap(),
            repeated.point(spare).unwrap(),
        ];
        println!(
            "copies={mult}: normal={expected:?} repeated={got:?} status={:?}",
            result.status
        );
        assert!(result.is_ok());
        assert_eq!(
            got.map(|p| p.map(f64::to_bits)),
            expected.map(|p| p.map(f64::to_bits))
        );
    }
}

#[test]
fn contradictory_duplicate_target_refuses_atomically_and_retries() {
    for reverse in [false, true] {
        let (mut s, a, b, spare) = pair();
        let before = [
            s.point(a).unwrap(),
            s.point(b).unwrap(),
            s.point(spare).unwrap(),
        ];
        let mut duplicate = [goal(a, [2.0, 2.0]), goal(a, [2.0, 8.0])];
        if reverse {
            duplicate.reverse();
        }
        let result = s.drag(
            &[
                goal(spare, [80.0, 90.0]),
                duplicate[0].clone(),
                duplicate[1].clone(),
            ],
            &SolveOptions::default(),
        );
        println!(
            "reverse={reverse}: status={:?}, spare={:?}",
            result.status,
            s.point(spare)
        );
        assert_eq!(result.status, SolveStatus::NotConverged);
        assert_eq!(result.iterations, 0);
        assert!(result.conflicts.is_empty());
        assert_eq!(
            [
                s.point(a).unwrap(),
                s.point(b).unwrap(),
                s.point(spare).unwrap()
            ],
            before
        );
        assert!(
            s.drag(
                &[goal(spare, [80.0, 90.0]), goal(a, [2.0, 4.0])],
                &SolveOptions::default()
            )
            .is_ok()
        );
        assert_eq!(s.point(spare).unwrap(), [80.0, 90.0]);
        assert!((s.point(a).unwrap()[1] - s.point(b).unwrap()[1]).abs() < 1e-6);
    }
}

#[test]
fn repeated_free_radius_goal_is_idempotent_and_conflict_refuses() {
    let mut s = System::new();
    let c = s.add_point(0.0, 0.0);
    let circle = s.add_circle(c, 5.0).unwrap();
    let radius = |target| DragGoal::Radius {
        entity: circle,
        target,
    };
    assert!(
        s.drag(&[radius(7.0), radius(7.0)], &SolveOptions::default())
            .is_ok()
    );
    assert_eq!(s.radius(circle), Some(7.0));
    let result = s.drag(&[radius(8.0), radius(9.0)], &SolveOptions::default());
    println!(
        "contradictory radius status={:?} r={:?}",
        result.status,
        s.radius(circle)
    );
    assert_eq!(result.status, SolveStatus::NotConverged);
    assert_eq!(s.radius(circle), Some(7.0));
}
