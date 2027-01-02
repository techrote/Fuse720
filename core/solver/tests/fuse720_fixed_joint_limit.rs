// SPDX-License-Identifier: MIT
//! A joint limited to a single exact value is not a physical degree of freedom.
use mitcad_solver::{
    BodyId, Freedom, JointId, JointMotion, Pose, Relation, RigidCoupling, RigidJoint, RigidOptions,
    RigidSystem,
};

fn opts() -> RigidOptions {
    RigidOptions::default()
}
fn motion(freedom: Freedom, min: Option<f64>, max: Option<f64>) -> JointMotion {
    JointMotion {
        freedom,
        min,
        max,
        target: None,
    }
}
fn joint(s: &mut RigidSystem, body: BodyId, motions: Vec<JointMotion>) -> JointId {
    s.add_joint(RigidJoint {
        a: Some(body),
        frame_a: Pose::IDENTITY,
        b: None,
        frame_b: Pose::IDENTITY,
        motions,
        alignment: Pose::IDENTITY,
    })
    .unwrap()
}
#[test]
fn exact_single_value_slider_is_held_but_independent_body_moves() {
    let mut s = RigidSystem::new();
    let slide = s.add_body(false);
    let spare = s.add_body(false);
    let j = joint(&mut s, slide, vec![motion(Freedom::Tz, Some(4.), Some(4.))]);
    assert!(s.solve(&opts()).is_ok());
    assert!((s.joint_values(j)[0] - 4.).abs() < 1e-9);
    let before = s.body_pose(slide);
    let r = s.drag(slide, [0., 0., 4.], [0., 0., 12.], &opts());
    assert!(r.is_ok(), "{r:?}");
    assert!(r.at_limits.contains(&(j, Freedom::Tz)));
    assert_eq!(s.body_pose(slide), before);
    assert_eq!(s.body_pose(spare), Pose::IDENTITY);
    let a = s.analyze();
    println!("locked slider {a:?}");
    assert_eq!(a.dof, 6);
    assert_eq!(a.body_dof, vec![0, 6]);
    assert_eq!(a.body_mobile, vec![false, true]);
}
#[test]
fn exact_rotation_limit_in_cylindrical_joint_preserves_the_unlocked_slide() {
    let mut s = RigidSystem::new();
    let body = s.add_body(false);
    let j = joint(
        &mut s,
        body,
        vec![
            motion(Freedom::Rz, Some(0.3), Some(0.3)),
            JointMotion::free(Freedom::Tz),
        ],
    );
    assert!(s.solve(&opts()).is_ok());
    assert!((s.joint_values(j)[0] - 0.3).abs() < 1e-9);
    let r = s.drag(body, [0., 0., 0.], [0., 0., 8.], &opts());
    assert!(r.is_ok(), "{r:?}");
    assert!((s.joint_values(j)[0] - 0.3).abs() < 1e-9);
    assert!((s.joint_values(j)[1] - 8.).abs() < 1e-6);
    let a = s.analyze();
    println!("locked rotation {a:?}");
    assert_eq!(a.dof, 1);
    assert_eq!(a.body_dof, vec![1]);
    assert_eq!(a.body_mobile, vec![true]);
}
#[test]
fn a_locked_driver_also_holds_its_coupled_follower() {
    let mut s = RigidSystem::new();
    let driver = s.add_body(false);
    let follower = s.add_body(false);
    let j = joint(
        &mut s,
        driver,
        vec![motion(Freedom::Tz, Some(0.), Some(0.))],
    );
    let k = joint(&mut s, follower, vec![JointMotion::free(Freedom::Tz)]);
    s.add_coupling(RigidCoupling {
        driver: (j, Freedom::Tz),
        follower: (k, Freedom::Tz),
        relation: Relation::Linear {
            ratio: 2.,
            offset: 0.,
        },
    })
    .unwrap();
    assert!(s.solve(&opts()).is_ok());
    let a = s.analyze();
    println!("locked coupled {a:?}");
    assert_eq!(a.dof, 0);
    assert_eq!(a.body_dof, vec![0, 0]);
    assert_eq!(a.body_mobile, vec![false, false]);
}
#[test]
fn positive_width_one_sided_and_driven_joints_keep_their_motion() {
    for (min, max) in [
        (Some(0.), Some(10.)),
        (Some(0.), None),
        (None, Some(0.)),
        (None, None),
    ] {
        let mut s = RigidSystem::new();
        let body = s.add_body(false);
        let mut m = motion(Freedom::Tz, min, max);
        m.target = Some(0.);
        let j = joint(&mut s, body, vec![m]);
        assert!(s.solve(&opts()).is_ok());
        assert_eq!(s.joint_values(j), &[0.]);
        let a = s.analyze();
        assert_eq!(a.dof, 1, "{min:?} {max:?} {a:?}");
        assert_eq!(a.body_dof, vec![1]);
        assert_eq!(a.body_mobile, vec![true]);
    }
}
// An ordinary limit edit can lock, then release the physical axis without
// changing the joint definition or retaining a stale rank result.
#[test]
fn opening_the_limit_restores_mobility_and_original_diagnostics() {
    let mut s = RigidSystem::new();
    let slide = s.add_body(false);
    let j = joint(
        &mut s,
        slide,
        vec![motion(Freedom::Tz, Some(0.), Some(10.))],
    );
    assert!(s.solve(&opts()).is_ok());
    let open = s.analyze();
    assert_eq!(open.dof, 1);
    s.set_motion(j, motion(Freedom::Tz, Some(0.), Some(0.)))
        .unwrap();
    assert!(s.solve(&opts()).is_ok());
    let locked = s.analyze();
    assert_eq!(locked.dof, 0);
    assert_eq!(locked.body_mobile, vec![false]);
    assert_eq!(locked.redundant, open.redundant);
    assert_eq!(locked.conflicts, open.conflicts);
    s.set_motion(j, motion(Freedom::Tz, Some(0.), Some(1e-9)))
        .unwrap();
    assert!(s.solve(&opts()).is_ok());
    // Even a very narrow positive interval is not an equality.
    assert_eq!(s.analyze(), open);
    s.set_motion(j, motion(Freedom::Tz, Some(0.), Some(10.)))
        .unwrap();
    assert!(s.solve(&opts()).is_ok());
    let r = s.drag(slide, [0., 0., 0.], [0., 0., 3.], &opts());
    assert!(r.is_ok());
    assert!((s.joint_values(j)[0] - 3.).abs() < 1e-6);
    assert_eq!(s.analyze(), open);
}
#[test]
fn exact_face_offset_range_is_a_held_assembly_constraint() {
    use mitcad_solver::{Amount, ConstraintPart, RigidConstraint, Sense};
    let mut s = RigidSystem::new();
    let body = s.add_body(false);
    let c = s
        .add_constraint(RigidConstraint {
            a: Some(body),
            frame_a: Pose::IDENTITY,
            b: None,
            frame_b: Pose::IDENTITY,
            parts: vec![
                ConstraintPart::OriginZ(Amount::Value),
                ConstraintPart::Parallel(Sense::Same),
            ],
            value: Some(motion(Freedom::Tz, Some(4.), Some(4.))),
        })
        .unwrap();
    assert!(s.solve(&opts()).is_ok());
    assert!((s.joint_values(c)[0] - 4.).abs() < 1e-9);
    let (length, angle) = s.joint_error(c);
    assert!(length < 1e-8 && angle.abs() < 1e-8);
    let a = s.analyze();
    println!("locked face offset {a:?}");
    assert_eq!(a.dof, 3);
    assert_eq!(a.body_dof, vec![3]);
    assert_eq!(a.body_mobile, vec![true]);
}
