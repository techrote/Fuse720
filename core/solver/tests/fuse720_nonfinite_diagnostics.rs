// SPDX-License-Identifier: MIT
//! Public residual diagnostics must not report an undefined named equation
//! as satisfied. No tolerance changes, fake conflicts, or geometry mutation.
use mitcad_solver::{Constraint, SolveOptions, SolveStatus, System};

#[test]
fn imported_nonfinite_named_residual_is_reported_and_repair_clears_it() {
    let mut s = System::new();
    let a = s.add_point(2.0, f64::NAN);
    let b = s.add_point(2.0, 5.0);
    let c = s.add_point(4.0, 5.0);
    let h = s.add_constraint(Constraint::HorizontalPoints(a, b)).unwrap();
    let vertical_ok = s.add_constraint(Constraint::VerticalPoints(a, b)).unwrap();
    let coincide = s.add_constraint(Constraint::Coincident(a, b)).unwrap();
    let distance = s.add_constraint(Constraint::Distance { a, b: c, value: 2.0 }).unwrap();
    // Independent valid and finite violated equations must stay distinct.
    let u = s.add_point(10.0, 0.0);
    let v = s.add_point(11.0, 1.0);
    let w = s.add_point(12.0, 0.0);
    let finite_bad = s.add_constraint(Constraint::HorizontalPoints(u, v)).unwrap();
    let finite_ok = s.add_constraint(Constraint::HorizontalPoints(u, w)).unwrap();
    assert!(s.residual().is_infinite());
    let result = s.solve(&SolveOptions::default());
    assert_eq!(result.status, SolveStatus::NotConverged);
    assert_eq!(result.iterations, 0);
    assert!(result.conflicts.is_empty(), "invalid numerics are not a hard contradiction");
    assert_eq!(s.point(v), Some([11.0,1.0]));
    let before=s.violated(1e-6);
    eprintln!("undefined named residuals: before={before:?}; expected={:?}", [h,coincide,distance,finite_bad]);
    // Coincident has two rows; return one exact ID, in creation order.
    assert_eq!(before, vec![h,coincide,distance,finite_bad]);
    assert!(!before.contains(&vertical_ok));
    assert!(!before.contains(&finite_ok));
    assert!(s.point(a).unwrap()[1].is_nan());
    s.set_point(a,[2.0,5.0]).unwrap();
    assert_eq!(s.violated(1e-6), vec![finite_bad]);
    s.set_point(v,[11.0,0.0]).unwrap();
    assert!(s.violated(1e-6).is_empty());
    assert!(s.residual() < 1e-8);
    assert_eq!(s.solve(&SolveOptions::default()).status,SolveStatus::Converged);
}

#[test]
fn removing_invalid_imported_geometry_does_not_leave_diagnostic_tombstones() {
    let mut s=System::new();
    let p=s.add_point(f64::NAN,0.0);
    let q=s.add_point(3.0,0.0);
    let bad=s.add_constraint(Constraint::VerticalPoints(p,q)).unwrap();
    let good=s.add_constraint(Constraint::HorizontalPoints(p,q)).unwrap();
    let actual=s.violated(1e-6);
    eprintln!("x-invalid import: {actual:?}, expected {bad:?}");
    assert_eq!(actual,vec![bad]);
    s.remove_constraint(bad).unwrap();
    s.remove_constraint(good).unwrap();
    s.remove_point(p).unwrap();
    assert!(s.violated(1e-6).is_empty());
    assert_eq!(s.residual(),0.0);
    assert_eq!(s.solve(&SolveOptions::default()).status,SolveStatus::Converged);
}

#[test]
fn finite_ordinary_residual_threshold_is_unchanged() {
    let mut s=System::new();
    let a=s.add_point(0.0,0.0);
    let b=s.add_point(1.0,0.125);
    let h=s.add_constraint(Constraint::HorizontalPoints(a,b)).unwrap();
    assert_eq!(s.violated(0.125),Vec::new());
    assert_eq!(s.violated(0.124999999),vec![h]);
    assert!(s.violated(0.126).is_empty());
    s.set_point(b,[1.0,0.0]).unwrap();
    assert!(s.violated(0.0).is_empty());
}
