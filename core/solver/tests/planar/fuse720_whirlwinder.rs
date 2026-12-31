// SPDX-License-Identifier: MIT
//! Original Fuse720 solver witnesses; a synthetic enclosure sketch, not a
//! private design or a kernel/native B-rep test.

use mitcad_solver::{Constraint::*, DragGoal, SolveOptions, SolveStatus, System};
use std::time::Instant;

fn near(actual: f64, expected: f64, eps: f64) {
    assert!(
        actual.is_finite() && (actual - expected).abs() <= eps,
        "expected {expected}, got {actual} (absolute tolerance {eps})"
    );
}

/// Rectangle and four fully constrained equal circular bores, attached to
/// opposite corners by signed offsets. The geometry is reconstructed from
/// public dimensions, not the solver's own residual as an oracle.
#[test]
fn enclosure_sketch_whirlwinder() {
    for (factor, origin) in [
        (0.01, [0.0, 0.0]),
        (1.0, [1000.0, -2000.0]),
        (1000.0, [1e6, -2e6]),
    ] {
        let mut s = System::new();
        let mut pts = Vec::new();
        for [x, y] in [[0.0, 0.0], [99.0, 0.2], [100.5, 59.7], [-0.3, 60.0]] {
            pts.push(s.add_point(origin[0] + x * factor, origin[1] + y * factor));
        }
        let lines: Vec<_> = (0..4)
            .map(|i| s.add_line(pts[i], pts[(i + 1) % 4]).unwrap())
            .collect();
        s.add_constraint(FixPoint(pts[0])).unwrap();
        for i in [0, 2] {
            s.add_constraint(Horizontal(lines[i])).unwrap();
        }
        for i in [1, 3] {
            s.add_constraint(Vertical(lines[i])).unwrap();
        }
        let width = s
            .add_constraint(Length {
                line: lines[0],
                value: 100.0 * factor,
            })
            .unwrap();
        let height = s
            .add_constraint(Length {
                line: lines[1],
                value: 60.0 * factor,
            })
            .unwrap();
        let mut centres = Vec::new();
        let mut circles = Vec::new();
        for i in 0..4 {
            let sign_x = if i == 0 || i == 3 { 1.0 } else { -1.0 };
            let sign_y = if i < 2 { 1.0 } else { -1.0 };
            let [x, y] = s.point(pts[i]).unwrap();
            let c = s.add_point(x + sign_x * 8.2 * factor, y + sign_y * 8.1 * factor);
            centres.push(c);
            let e = s.add_circle(c, 2.1 * factor).unwrap();
            circles.push(e);
            s.add_constraint(HorizontalDistance {
                a: pts[i],
                b: c,
                value: sign_x * 8.0 * factor,
                signed: true,
            })
            .unwrap();
            s.add_constraint(VerticalDistance {
                a: pts[i],
                b: c,
                value: sign_y * 8.0 * factor,
                signed: true,
            })
            .unwrap();
            if i > 0 {
                s.add_constraint(Equal(circles[0], e)).unwrap();
            }
        }
        let radius = s
            .add_constraint(Radius {
                entity: circles[0],
                value: 2.0 * factor,
            })
            .unwrap();
        let opts = SolveOptions::default();
        let t = Instant::now();
        let first = s.solve(&opts);
        assert!(first.is_ok(), "{first:?}");
        let cold = t.elapsed();
        let mut times = Vec::new();
        for (w, h, r) in [
            (22.0, 19.0, 0.5),
            (170.0, 130.0, 3.4),
            (24.0, 150.0, 1.1),
            (320.0, 21.0, 4.0),
            (100.0, 60.0, 2.0),
        ] {
            s.set_dimension_value(width, w * factor).unwrap();
            s.set_dimension_value(height, h * factor).unwrap();
            s.set_dimension_value(radius, r * factor).unwrap();
            let t = Instant::now();
            let got = s.solve(&opts);
            times.push(t.elapsed());
            assert!(got.is_ok() && got.residual.is_finite(), "{got:?}");
            let eps = 1e-7 * factor.max(1.0);
            let expected = [[0.0, 0.0], [w, 0.0], [w, h], [0.0, h]];
            for i in 0..4 {
                let [x, y] = s.point(pts[i]).unwrap();
                near(x, origin[0] + factor * expected[i][0], eps);
                near(y, origin[1] + factor * expected[i][1], eps);
                let [cx, cy] = s.point(centres[i]).unwrap();
                near(
                    cx,
                    x + if i == 0 || i == 3 {
                        8.0 * factor
                    } else {
                        -8.0 * factor
                    },
                    eps,
                );
                near(
                    cy,
                    y + if i < 2 { 8.0 * factor } else { -8.0 * factor },
                    eps,
                );
                near(s.radius(circles[i]).unwrap(), r * factor, eps);
            }
            let a = s.analyze();
            assert_eq!(a.dof, 0, "{a:?}");
            assert!(a.conflicts.is_empty() && a.redundant.is_empty(), "{a:?}");
        }
        // A conflicting new width must not alter the solved enclosure.
        let before: Vec<_> = pts.iter().chain(&centres).map(|p| s.point(*p)).collect();
        let bad = s
            .add_constraint(Length {
                line: lines[0],
                value: 105.0 * factor,
            })
            .unwrap();
        let result = s.solve(&opts);
        assert_eq!(result.status, SolveStatus::Conflicting, "{result:?}");
        assert!(result.conflicting().contains(&bad));
        assert_eq!(
            before,
            pts.iter()
                .chain(&centres)
                .map(|p| s.point(*p))
                .collect::<Vec<_>>()
        );
        s.remove_constraint(bad).unwrap();
        assert!(s.solve(&opts).is_ok());
        times.sort_unstable();
        eprintln!(
            "enclosure scale={factor} cold={cold:?} edits_min={:?} median={:?} max={:?}",
            times[0], times[2], times[4]
        );
    }
}

#[test]
fn nonfinite_planar_point_is_not_a_success() {
    for value in [f64::NAN, f64::INFINITY, f64::NEG_INFINITY] {
        let mut s = System::new();
        let p = s.add_point(value, 2.0);
        let result = s.solve(&SolveOptions::default());
        assert!(
            !result.is_ok() && !result.residual.is_finite(),
            "{result:?}"
        );
        assert!(!s.residual().is_finite());
        // A deleted invalid point must not poison the rest of the sketch.
        s.remove_point(p).unwrap();
        let q = s.add_point(1.0, 2.0);
        assert!(s.solve(&SolveOptions::default()).is_ok());
        assert_eq!(s.point(q), Some([1.0, 2.0]));
    }
}

#[test]
fn nonfinite_planar_drag_is_atomic_even_with_free_goals() {
    let mut s = System::new();
    let p = s.add_point(0.0, 0.0);
    let q = s.add_point(5.0, 0.0);
    let l = s.add_line(p, q).unwrap();
    s.add_constraint(FixPoint(p)).unwrap();
    s.add_constraint(Length {
        line: l,
        value: 5.0,
    })
    .unwrap();
    let free = s.add_point(1.0, 2.0);
    let free2 = s.add_point(3.0, 4.0);
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let before = [p, q, free, free2].map(|p| s.point(p).unwrap());
    for target in [[f64::NAN, 8.0], [0.0, f64::INFINITY]] {
        let r = s.drag(
            &[
                DragGoal::Point {
                    point: free2,
                    target: [40., 50.],
                },
                DragGoal::Point {
                    point: free,
                    target,
                },
            ],
            &SolveOptions::default(),
        );
        assert!(!r.is_ok() && !r.residual.is_finite(), "{r:?}");
        assert_eq!(before, [p, q, free, free2].map(|p| s.point(p).unwrap()));
    }
    let r = s.drag(
        &[DragGoal::Point {
            point: q,
            target: [0.0, 8.0],
        }],
        &SolveOptions::default(),
    );
    assert!(r.is_ok(), "{r:?}");
    let [x, y] = s.point(q).unwrap();
    near(x.hypot(y), 5.0, 1e-8);
    assert!(y > 4.99);
}

#[test]
fn invalid_setters_do_not_corrupt_geometry() {
    let mut s = System::new();
    let p = s.add_point(1.0, 2.0);
    let e = s.add_circle(p, 3.0).unwrap();
    let a = s.add_point(6.0, 2.0);
    let ell = s.add_ellipse(p, a, 2.0).unwrap();
    assert!(s.set_point(p, [f64::NAN, 0.0]).is_err());
    assert!(s.set_radius(e, f64::INFINITY).is_err());
    assert!(s.set_minor_radius(ell, f64::NAN).is_err());
    assert_eq!(s.point(p), Some([1.0, 2.0]));
    assert_eq!(s.radius(e), Some(3.0));
    assert_eq!(s.minor_radius(ell), Some(2.0));
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let r = s.drag(
        &[DragGoal::Radius {
            entity: e,
            target: f64::NAN,
        }],
        &SolveOptions::default(),
    );
    assert!(!r.is_ok() && !r.residual.is_finite());
    assert_eq!(s.radius(e), Some(3.0));
}

#[test]
fn infinite_tolerance_cannot_certify_an_unsatisfied_dimension() {
    let mut s = System::new();
    let p = s.add_point(0.0, 0.0);
    let q = s.add_point(3.0, 0.0);
    let l = s.add_line(p, q).unwrap();
    s.add_constraint(FixPoint(p)).unwrap();
    s.add_constraint(Length {
        line: l,
        value: 5.0,
    })
    .unwrap();
    let before = s.point(q);
    for tolerance in [f64::INFINITY, f64::NAN, f64::MAX, -1.0, 0.0] {
        let r = s.solve(&SolveOptions {
            tolerance,
            ..SolveOptions::default()
        });
        assert!(!r.is_ok(), "{r:?}");
        assert_eq!(before, s.point(q));
    }
    assert!(s.solve(&SolveOptions::default()).is_ok());
    let [x, y] = s.point(q).unwrap();
    near(x.hypot(y), 5.0, 1e-8);
}

#[test]
fn overflowed_extent_cannot_certify_unsolved_sketch() {
    let mut s = System::new();
    let p = s.add_point(-1e200, 0.0);
    let q = s.add_point(1e200, 0.0);
    let line = s.add_line(p, q).unwrap();
    s.add_constraint(FixPoint(p)).unwrap();
    s.add_constraint(Length { line, value: 2.0 }).unwrap();
    let result = s.solve(&SolveOptions::default());
    assert!(
        !result.is_ok() && !result.residual.is_finite(),
        "{result:?}"
    );
    assert_eq!(s.point(q), Some([1e200, 0.0]));
}

#[test]
fn nonfinite_constrained_point_can_be_repaired_in_place() {
    let mut s = System::new();
    let p = s.add_point(f64::NAN, 0.0);
    s.add_constraint(FixPoint(p)).unwrap();
    let result = s.solve(&SolveOptions::default());
    assert!(
        !result.is_ok() && !result.residual.is_finite(),
        "{result:?}"
    );
    s.set_point(p, [2.0, 4.0]).unwrap();
    let result = s.solve(&SolveOptions::default());
    assert!(result.is_ok(), "{result:?}");
    assert_eq!(s.point(p), Some([2.0, 4.0]));
    assert_eq!(s.analyze().dof, 0);
}
