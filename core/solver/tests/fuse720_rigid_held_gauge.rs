// SPDX-License-Identifier: MIT
//! Satisfied Euler-coordinate gauge versus physical held-body mobility.
use mitcad_solver::{BodyId, Freedom, JointMotion, Pose, RigidJoint, RigidSystem, motion_pose};
use std::f64::consts::{FRAC_PI_2, FRAC_PI_4};

fn weld(s: &mut RigidSystem, body: BodyId) {
    s.add_joint(RigidJoint {
        a: Some(body),
        frame_a: Pose::IDENTITY,
        b: None,
        frame_b: Pose::IDENTITY,
        motions: vec![],
        alignment: Pose::IDENTITY,
    })
    .unwrap();
}
fn satisfied(alpha: f64, beta: f64, lock: bool) -> RigidSystem {
    satisfied_with_body(alpha, beta, lock, false)
}
fn satisfied_with_body(alpha: f64, beta: f64, lock: bool, fixed: bool) -> RigidSystem {
    let mut s = RigidSystem::new();
    let euler = s.add_body(fixed);
    let other = s.add_body(false);
    let axes = [Freedom::Rz, Freedom::Ry, Freedom::Rx];
    let values = [alpha, beta, 0.0];
    let joint = s
        .add_joint(RigidJoint {
            a: Some(euler),
            frame_a: Pose::IDENTITY,
            b: None,
            frame_b: Pose::IDENTITY,
            motions: axes
                .into_iter()
                .zip(values)
                .map(|(freedom, value)| JointMotion {
                    freedom,
                    min: None,
                    max: None,
                    target: Some(value),
                })
                .collect(),
            alignment: motion_pose(&axes, &values).inverse(),
        })
        .unwrap();
    for axis in axes {
        s.set_motion(joint, JointMotion::free(axis)).unwrap();
    }
    assert_eq!(s.joint_values(joint), &values);
    if lock {
        weld(&mut s, euler);
    }
    weld(&mut s, other);
    let (length, angle) = s.joint_error(joint);
    assert!(
        length < 1e-12 && angle.abs() < 1e-12,
        "unsatisfied fixture: {length}, {angle}"
    );
    assert_eq!(s.body_pose(euler), Pose::IDENTITY);
    assert_eq!(s.body_pose(other), Pose::IDENTITY);
    s
}
#[test]
fn held_euler_regular_controls() {
    for alpha in [0.0, FRAC_PI_4, FRAC_PI_2] {
        for beta in [0.0, 0.8, FRAC_PI_2 - 0.001, -FRAC_PI_2 + 0.001] {
            let open = satisfied(alpha, beta, false).analyze();
            assert_eq!(open.dof, 3, "open {alpha} {beta}: {open:?}");
            assert_eq!(open.body_dof, vec![3, 0]);
            assert_eq!(open.body_mobile, vec![true, false]);
            let locked = satisfied(alpha, beta, true).analyze();
            assert_eq!(locked.dof, 0, "locked {alpha} {beta}: {locked:?}");
            assert_eq!(locked.body_dof, vec![0, 0]);
            assert_eq!(locked.body_mobile, vec![false, false]);
        }
    }
}
#[test]
fn held_euler_gauge_does_not_move_either_welded_body() {
    let mut failures = Vec::new();
    for alpha in [0.0, FRAC_PI_4, FRAC_PI_2] {
        for beta in [FRAC_PI_2, -FRAC_PI_2] {
            let a = satisfied(alpha, beta, true).analyze();
            if a.dof != 0 || a.body_dof != vec![0, 0] || a.body_mobile != vec![false, false] {
                failures.push(format!("alpha={alpha}, beta={beta}: {a:?}"));
            }
        }
    }
    assert!(failures.is_empty(), "{}", failures.join("\n"));
}

#[test]
fn singular_euler_gauge_is_not_an_independent_free_body_motion() {
    for alpha in [0.0, FRAC_PI_4, FRAC_PI_2] {
        for beta in [FRAC_PI_2, -FRAC_PI_2] {
            // The instantaneous projection at the singular chart has two
            // physical angular directions; its internal gauge is not a third.
            let open = satisfied(alpha, beta, false).analyze();
            assert_eq!(open.dof, 2, "open {alpha} {beta}: {open:?}");
            assert_eq!(open.body_dof, vec![2, 0]);
            assert_eq!(open.body_mobile, vec![true, false]);

            // A genuinely unattached body retains its full six freedoms;
            // a coordinate gauge in a different linkage cannot inflate them.
            let mut mixed = satisfied(alpha, beta, true);
            let before = mixed.analyze();
            mixed.add_body(false);
            let a = mixed.analyze();
            assert_eq!(a.dof, 6, "mixed {alpha} {beta}: {a:?}");
            assert_eq!(a.body_dof, vec![0, 0, 6]);
            assert_eq!(a.body_mobile, vec![false, false, true]);
            assert_eq!(a.redundant, before.redundant);
            assert_eq!(a.conflicts, before.conflicts);
        }
    }
}

#[test]
fn fixed_joint_gauge_does_not_remove_an_unrelated_free_bodys_motion() {
    for alpha in [0.0, FRAC_PI_4, FRAC_PI_2] {
        for beta in [FRAC_PI_2, -FRAC_PI_2] {
            let mut s = satisfied_with_body(alpha, beta, false, true);
            s.add_body(false);
            let a = s.analyze();
            assert_eq!(a.dof, 6, "fixed {alpha} {beta}: {a:?}");
            assert_eq!(a.body_dof, vec![0, 0, 6]);
            assert_eq!(a.body_mobile, vec![false, false, true]);
        }
    }
}
