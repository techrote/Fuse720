// SPDX-License-Identifier: MIT
//! Timeline, body state, recompute cache, undo and redo, with the mock kernel.

use serde_json::json;

use crate::features::{FeatureDef, SketchPlane, ValueInput};
use crate::ids::{BodyUid, EntityUid, FeatureUid};
use crate::test_support::{block, corner, def, extrude, num, side, top_edge};
use crate::testing::MockKernel;
use crate::topo::{EdgeName, FaceName};
use crate::{Document, FeatureStatus, ModelError};

#[test]
fn commands_create_features_parameters_and_bodies() {
    let b = block();
    let params = b.doc.parameters();
    let rows: Vec<_> = params
        .iter()
        .map(|p| {
            (
                p.name(),
                p.expression(),
                p.comment(),
                p.value(),
                params.owner(p.id()),
            )
        })
        .collect();
    assert_eq!(
        rows,
        vec![
            ("d1", "60 mm", "Sketch1 width", 60.0, Some(b.sketch)),
            ("d2", "40 mm", "Sketch1 height", 40.0, Some(b.sketch)),
            ("d3", "20 mm", "Extrude1 distance", 20.0, Some(b.extrude)),
        ]
    );
    let names: Vec<_> = b
        .doc
        .features()
        .map(|f| (f.uid.to_string(), f.name.clone()))
        .collect();
    assert_eq!(
        names,
        vec![
            ("F1".to_owned(), "Sketch1".to_owned()),
            ("F2".to_owned(), "Extrude1".to_owned())
        ]
    );
    assert_eq!(
        b.region.to_string(),
        "r{c1[c4,c2],c2[c1,c3],c3[c2,c4],c4[c3,c1]}"
    );
    let bodies = b.doc.bodies();
    assert_eq!(bodies.len(), 1);
    assert_eq!((bodies[0].uid, bodies[0].name.as_str()), (b.body, "Body1"));
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    assert_eq!(b.status(b.extrude), FeatureStatus::Ok);
    // Each command recomputed what it changed; nothing is left to do.
    assert_eq!(b.evaluated(), vec![b.extrude]);
    let mut doc = b.doc;
    assert!(doc.recompute().evaluated.is_empty());
}

#[test]
fn a_value_change_recomputes_only_what_uses_it() {
    let mut b = block();
    let other = b.circle_extrude("new_body", &[]); // Sketch2 (F3) with d4, Extrude2 (F4) with d5
    b.doc.set_parameter("d3", 35.0).unwrap();
    assert_eq!(b.evaluated(), vec![b.extrude]);
    assert_eq!(b.history(b.body), "prism(F2:0..35)");
    b.doc.set_parameter("d1", 80.0).unwrap();
    assert_eq!(b.evaluated(), vec![b.sketch, b.extrude]);
    b.doc.set_parameter("d5", 8.0).unwrap();
    assert_eq!(b.evaluated(), vec![other]);
    // An unchanged value is no command at all.
    let undo = b.doc.undo_label().map(str::to_owned);
    b.doc.set_parameter("d5", 8.0).unwrap();
    assert_eq!(b.doc.undo_label().map(str::to_owned), undo);
}

#[test]
fn undo_redo_and_restored_values_reuse_the_cache() {
    let mut b = block();
    b.doc.set_parameter("d3", 35.0).unwrap();
    let extrusions = b.doc.kernel().count("extrude");
    assert_eq!(b.doc.undo().as_deref(), Some("Change d3"));
    assert!(b.evaluated().is_empty());
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    assert_eq!(b.doc.redo().as_deref(), Some("Change d3"));
    assert!(b.evaluated().is_empty());
    assert_eq!(b.history(b.body), "prism(F2:0..35)");
    b.doc.set_parameter("d3", 20.0).unwrap();
    assert!(b.evaluated().is_empty());
    assert_eq!(b.doc.kernel().count("extrude"), extrusions);

    // Undo goes back through every command, redo forward again.
    let mut labels = Vec::new();
    while let Some(label) = b.doc.undo() {
        labels.push(label);
    }
    assert_eq!(
        labels,
        vec![
            "Change d3",
            "Change d3",
            "Add Extrude1",
            "Add Rectangle to Sketch1",
            "Add Sketch1"
        ]
    );
    assert_eq!(b.doc.features().count(), 0);
    assert!(b.doc.parameters().is_empty() && b.doc.bodies().is_empty());
    while b.doc.redo().is_some() {}
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    assert_eq!(b.doc.kernel().count("extrude"), extrusions);
    // A new command drops the redo steps.
    b.doc.undo();
    b.doc.set_parameter("d1", 1.0).unwrap();
    assert!(b.doc.redo().is_none());
}

#[test]
fn a_failed_feature_is_skipped_and_reported() {
    let mut b = block();
    b.doc.kernel().fail.borrow_mut().insert("fillet");
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 50.0);
    assert_eq!(b.status(fillet), FeatureStatus::failed("fillet failed"));
    assert_eq!(
        b.doc.stats().error.unwrap().to_string(),
        "Fillet1: fillet failed"
    );
    // The body passes the failed fillet by, and later features build on it.
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    let cut = b.circle_extrude("cut", &[b.body]);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    assert_eq!(b.history(b.body), "cut(prism(F2:0..20),prism(F5:0..30))");

    // Once the fillet works (its radius changes), the chain rebuilds on it.
    b.doc.kernel().fail.borrow_mut().clear();
    b.doc.set_parameter("d4", 2.0).unwrap();
    assert_eq!(b.evaluated(), vec![fillet, cut]);
    assert!(b.doc.stats().error.is_none());
    assert_eq!(
        b.history(b.body),
        "cut(fillet(prism(F2:0..20),2),prism(F5:0..30))"
    );
}

#[test]
fn a_lost_edge_names_the_feature_that_removed_it() {
    let mut b = block();
    let (_, _, join) = b.join_boss();
    let corner1 = corner(b.extrude, 1, 1);
    b.doc.kernel().lose.borrow_mut().push(side(b.extrude, 1, 1));
    // The lost face changes nothing the cache knows of; edit the join.
    b.doc.set_parameter("d6", 31.0).unwrap();
    let fillet = b.fillet(&[&corner1], 2.0);
    let FeatureStatus::Failed(message) = b.status(fillet) else {
        panic!("the fillet did not fail");
    };
    let (head, suggestions) = message.split_once("; ").expect("suggestions");
    assert_eq!(
        head,
        format!("edge {corner1} no longer exists after Extrude2")
    );
    // The person reads one whole message, the edge painted (mitcad#1626).
    assert_eq!(message.message, "an edge no longer exists after Extrude2");
    // The face left suggests its other edges (mitcad#1187), none taken.
    let (kept, lost) = (side(b.extrude, 1, 0), side(b.extrude, 1, 1));
    let others = [
        side(b.extrude, 1, 3),
        FaceName::start(b.extrude, b.region.clone()),
        FaceName::end(b.extrude, b.region.clone()),
    ];
    for other in others {
        let edge = EdgeName::new(kept.clone(), other.clone());
        let item = format!("{edge} ({other} instead of {lost})");
        assert!(suggestions.contains(&item), "{item} in {suggestions}");
    }
    assert!(!suggestions.contains(" more"), "{suggestions}");
    assert_eq!(b.doc.kernel().count("fillet"), 0);
    assert!(b.history(b.body).starts_with("join("));
    let _ = join;

    // An edge that never existed: four edges of each face, five shown.
    let mut b = block();
    let nowhere = EdgeName::new(side(b.extrude, 1, 0), side(b.extrude, 1, 2));
    let fillet = b.fillet(&[&nowhere], 2.0);
    let FeatureStatus::Failed(message) = b.status(fillet) else {
        panic!("the fillet did not fail");
    };
    let head = format!(
        "the body has no edge {nowhere}; existing edges of body F2.b0 that share a face \
         with it (suggestions only, not applied): "
    );
    assert!(message.starts_with(&head), "{message}");
    assert!(message.ends_with(" and 3 more"), "{message}");
    assert_eq!(message.message, "the body has no such edge");
}

#[test]
fn join_cut_and_intersect_change_their_participants() {
    let mut b = block();
    let (_, boss_region, join) = b.join_boss();
    assert_eq!(b.doc.bodies().len(), 1);
    assert_eq!(b.history(b.body), "join(prism(F2:0..20),prism(F4:0..30))");
    // A boss edge where it meets the block can be rounded.
    let fillet = b.fillet(&[&top_edge(join, 1, &boss_region, 1)], 1.0);
    assert_eq!(b.status(fillet), FeatureStatus::Ok);

    // A cut that splits the body: the first piece keeps it, the second is a
    // new body named after the next free number.
    b.doc.kernel().split.set(Some(2));
    let cut = b.circle_extrude("cut", &[b.body]);
    let bodies = b.doc.bodies();
    let ids: Vec<_> = bodies
        .iter()
        .map(|b| (b.uid.to_string(), b.name.clone()))
        .collect();
    assert_eq!(
        ids,
        vec![
            ("F2.b0".to_owned(), "Body1".to_owned()),
            (format!("{cut}.b0"), "Body2".to_owned())
        ]
    );
    assert!(b.history(b.body).ends_with("#0"));
    assert!(b.history(BodyUid::new(cut, 0)).ends_with("#1"));

    // A cut through all of a body removes it; all bodies take part.
    b.doc.kernel().split.set(Some(0));
    let remove = b.circle_extrude("cut", &[]);
    assert_eq!(b.status(remove), FeatureStatus::Ok);
    assert!(b.doc.bodies().is_empty());
    b.doc.undo();
    b.doc.undo();
    b.doc.undo();

    // An intersection keeps the common part.
    b.doc.kernel().split.set(None);
    let common = b.circle_extrude("intersect", &[b.body]);
    assert_eq!(b.status(common), FeatureStatus::Ok);
    assert!(b.history(b.body).starts_with("common("));

    // A tool that touches nothing fails, and the bodies stay as they were.
    b.doc.kernel().touch.replace(Some(vec![false, false]));
    let miss = b.circle_extrude("cut", &[]);
    assert_eq!(
        b.status(miss),
        FeatureStatus::failed("the extrusion does not cut into any participant body")
    );
}

#[test]
fn a_cut_keeps_a_body_of_several_lumps_together() {
    // Body1 joined with a second block apart: one body of two lumps.
    let mut b = block();
    let second = b
        .doc
        .add_feature(&extrude(b.sketch, &[&b.region], 3.0, "new_body", &[]), None)
        .unwrap()
        .uid;
    let combine = b
        .doc
        .add_feature(
            &def(json!({"type": "combine", "target": b.body,
                        "tools": [BodyUid::new(second, 0)], "operation": "join"})),
            None,
        )
        .unwrap()
        .uid;
    assert_eq!(b.status(combine), FeatureStatus::Ok);
    assert_eq!(b.doc.bodies().len(), 1);
    // A cut through both lumps: each lump is cut on its own and the body
    // keeps both (mitcad#658); before, the body was cut as one shape.
    let cut = b.circle_extrude("cut", &[b.body]);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    assert_eq!(b.doc.bodies().len(), 1);
    let history = b.history(b.body);
    assert!(history.starts_with("compound(cut("), "{history}");
    assert_eq!(history.matches("cut(").count(), 2, "{history}");
    b.doc.undo();
    // A cut that splits each lump in two: the first piece of each stays in
    // the body, the second pieces are new bodies.
    b.doc.kernel().split.set(Some(2));
    let split = b.circle_extrude("cut", &[b.body]);
    assert_eq!(b.status(split), FeatureStatus::Ok);
    let bodies = b.doc.bodies();
    assert_eq!(bodies.len(), 3);
    let history = b.history(b.body);
    assert_eq!(history.matches("#0").count(), 2, "{history}");
    assert!(!history.contains("#1"), "{history}");
    b.doc.undo();
    // An intersection that reaches one lump: the body keeps only what it
    // left of that lump.
    b.doc.kernel().split.set(None);
    b.doc.kernel().touch.replace(Some(vec![true, false]));
    let common = b.circle_extrude("intersect", &[b.body]);
    assert_eq!(b.status(common), FeatureStatus::Ok);
    let history = b.history(b.body);
    assert!(history.starts_with("common("), "{history}");
    assert!(!history.starts_with("compound("), "{history}");
}

/// Body1 combined with a second block apart (Extrude3, F3): one body of
/// two solids.
fn two_solid_body() -> crate::test_support::Block {
    let mut b = block();
    let second = b
        .doc
        .add_feature(&extrude(b.sketch, &[&b.region], 3.0, "new_body", &[]), None)
        .unwrap()
        .uid;
    let combine = b
        .doc
        .add_feature(
            &def(json!({"type": "combine", "target": b.body,
                        "tools": [BodyUid::new(second, 0)], "operation": "join"})),
            None,
        )
        .unwrap()
        .uid;
    assert_eq!(b.status(combine), FeatureStatus::Ok);
    assert_eq!(b.doc.bodies().len(), 1);
    assert_eq!(b.doc.body_shape(b.body).unwrap().parts.len(), 2);
    b
}

/// The histories of a body's solids.
fn solids(b: &crate::test_support::Block) -> Vec<String> {
    let shape = b.doc.body_shape(b.body).expect("the body");
    if shape.parts.is_empty() {
        vec![shape.history.clone()]
    } else {
        shape.parts.iter().map(|s| s.history.clone()).collect()
    }
}

#[test]
fn a_join_keeps_every_solid_of_a_body_of_several() {
    let mut b = two_solid_body();
    // The tool reaches the first solid only. Joined as one target, the
    // kernel gives the second solid as a piece of its own beside the
    // joined one, and the body kept only the last piece (mitcad#1003).
    b.doc.kernel().touch.replace(Some(vec![true, false]));
    b.doc.kernel().join_parts.replace(Some(vec![true, false]));
    let join = b.circle_extrude("join", &[b.body]);
    assert_eq!(b.status(join), FeatureStatus::Ok);
    assert_eq!(b.doc.bodies().len(), 1);
    let kept = solids(&b);
    assert_eq!(kept.len(), 2, "{kept:?}");
    assert!(kept[0].starts_with("join(prism(F2:0..20),"), "{kept:?}");
    assert_eq!(kept[1], "prism(F3:0..3)");
    b.doc.undo();
    // A join that reaches both solids fuses them with the tool into one.
    b.doc.kernel().touch.replace(None);
    b.doc.kernel().join_parts.replace(None);
    let bridge = b.circle_extrude("join", &[b.body]);
    assert_eq!(b.status(bridge), FeatureStatus::Ok);
    let fused = solids(&b);
    assert_eq!(fused.len(), 1, "{fused:?}");
    assert!(
        fused[0].starts_with("join(prism(F2:0..20),prism(F3:0..3),"),
        "{fused:?}"
    );
}

#[test]
fn a_primitive_join_keeps_every_solid_of_a_body_of_several() {
    // The features that combine their tool with bodies one step after
    // another (primitives, patterns, mirrors) keep the solids a join does
    // not reach too (mitcad#1003).
    let mut b = two_solid_body();
    b.doc.kernel().touch.replace(Some(vec![true, false]));
    b.doc.kernel().join_parts.replace(Some(vec![true, false]));
    let boss = b
        .doc
        .add_feature(
            &def(json!({"type": "box", "plane": "xy", "corner": [20, 10],
                        "length": 20, "width": 20, "height": 30,
                        "operation": "join", "participants": [b.body]})),
            None,
        )
        .unwrap()
        .uid;
    assert_eq!(b.status(boss), FeatureStatus::Ok);
    assert_eq!(b.doc.bodies().len(), 1);
    let kept = solids(&b);
    assert_eq!(kept.len(), 2, "{kept:?}");
    assert!(kept[0].starts_with("join(prism(F2:0..20),"), "{kept:?}");
    assert_eq!(kept[1], "prism(F3:0..3)");
}

#[test]
fn extents_set_the_start_and_end_of_the_extrusion() {
    let cases = [
        (
            json!({"type": "symmetric", "distance": 10.0}),
            "prism(F2:-10..10)",
        ),
        (
            json!({"type": "symmetric", "distance": 10.0, "full_length": true}),
            "prism(F2:-5..5)",
        ),
        (
            // Two sides run against the direction, so that the far cap of
            // side one is the start.
            json!({"type": "two_sides", "side1": {"type": "distance", "distance": 20.0},
                   "side2": {"type": "distance", "distance": 5.0}}),
            "prism(F2:-20..5)",
        ),
        (
            json!({"type": "distance", "distance": -7.0}),
            "prism(F2:0..7)",
        ),
    ];
    for (extent, expected) in cases {
        let mut doc = Document::new(MockKernel::default());
        let sketch = doc.add_sketch(SketchPlane::Xy).unwrap().uid;
        let region = doc
            .add_rectangle(sketch, [0.0, 0.0], &num(10.0), &num(10.0))
            .unwrap()
            .region;
        let extrude = def(
            json!({"type": "extrude", "profiles": [{"sketch": sketch, "region": region}],
                                 "extent": extent, "operation": "new_body"}),
        );
        let uid = doc.add_feature(&extrude, None).unwrap().uid;
        let shape = doc.body_shape(BodyUid::new(uid, 0)).unwrap();
        assert_eq!(shape.history, expected);
        if expected == "prism(F2:0..7)" {
            // A negative distance goes down from the sketch plane.
            let bounds = shape.bounds.unwrap();
            assert_eq!((bounds.min[2], bounds.max[2]), (-7.0, 0.0));
        }
    }

    // Through all: past the far side of every body, either way.
    let mut b = block();
    let sketch = b.doc.add_sketch(SketchPlane::Xy).unwrap().uid;
    let region = b
        .doc
        .add_circle(sketch, [30.0, 20.0], &num(10.0))
        .unwrap()
        .region;
    for (both_sides, expected) in [(false, "prism(F4:0..26)"), (true, "prism(F4:-26..26)")] {
        let cut = def(
            json!({"type": "extrude", "profiles": [{"sketch": sketch, "region": region}],
                             "extent": {"type": "through_all", "both_sides": both_sides},
                             "operation": "cut"}),
        );
        let uid = b.doc.add_feature(&cut, None).unwrap().uid;
        assert_eq!(b.status(uid), FeatureStatus::Ok);
        assert_eq!(
            b.history(b.body),
            format!("cut(prism(F2:0..20),{expected})")
        );
        b.doc.undo();
    }
    // Flipped, nothing lies in the way.
    let flipped = def(
        json!({"type": "extrude", "profiles": [{"sketch": sketch, "region": region}],
                             "extent": {"type": "through_all"}, "flip": true, "operation": "cut"}),
    );
    let uid = b.doc.add_feature(&flipped, None).unwrap().uid;
    assert_eq!(
        b.status(uid),
        FeatureStatus::failed("there are no bodies in the extrude direction")
    );
}

#[test]
fn suppressed_and_rolled_back_features_are_skipped() {
    let mut b = block();
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 2.0);
    b.doc.set_suppressed(fillet, true).unwrap();
    assert_eq!(b.status(fillet), FeatureStatus::Suppressed);
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    assert_eq!(b.doc.undo_label(), Some("Suppress Fillet1"));
    b.doc.set_suppressed(fillet, false).unwrap();
    assert!(b.evaluated().is_empty());
    assert_eq!(b.history(b.body), "fillet(prism(F2:0..20),2)");

    // The marker rolls back the fillet; a new feature goes in at the marker.
    b.doc.set_marker(2).unwrap();
    assert_eq!(b.status(fillet), FeatureStatus::RolledBack);
    assert_eq!(b.history(b.body), "prism(F2:0..20)");
    let cut = b.circle_extrude("cut", &[b.body]);
    let order: Vec<_> = b.doc.features().map(|f| f.name.clone()).collect();
    assert_eq!(
        order,
        vec!["Sketch1", "Extrude1", "Sketch2", "Extrude2", "Fillet1"]
    );
    assert_eq!(b.doc.marker(), 4);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    b.doc.set_marker(5).unwrap();
    assert_eq!(
        b.history(b.body),
        "fillet(cut(prism(F2:0..20),prism(F5:0..30)),2)"
    );
    assert!(b.doc.set_marker(6).is_err());
}

#[test]
fn editing_a_feature_keeps_its_parameters_and_recomputes_after_it() {
    let mut b = block();
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 2.0);
    let count = b.doc.parameters().len();
    // A number in the slot of an owned parameter changes that parameter.
    let edited = extrude(b.sketch, &[&b.region], 30.0, "new_body", &[]);
    assert!(b.doc.edit_feature(b.extrude, &edited).unwrap().is_empty());
    assert_eq!(b.doc.parameters().len(), count);
    assert_eq!(b.evaluated(), vec![b.extrude, fillet]);
    assert_eq!(b.history(b.body), "fillet(prism(F2:0..30),2)");
    assert_eq!(b.doc.undo_label(), Some("Edit Extrude1"));

    // Referring to another parameter releases the old one.
    let mut by_name = extrude(b.sketch, &[&b.region], 0.0, "new_body", &[]);
    if let FeatureDef::Extrude(e) = &mut by_name {
        e.extent = crate::features::Extent::Distance {
            distance: ValueInput::Name("d1".to_owned()),
            taper: None,
        };
    }
    b.doc.edit_feature(b.extrude, &by_name).unwrap();
    assert!(b.doc.parameters().find("d3").is_none());
    assert_eq!(b.history(b.body), "fillet(prism(F2:0..60),2)");
    // An edit without profiles is refused.
    let mut empty = by_name.clone();
    if let FeatureDef::Extrude(e) = &mut empty {
        e.profiles.clear();
    }
    let error = b.doc.edit_feature(b.extrude, &empty).unwrap_err();
    assert!(
        error.to_string().contains("no profiles selected"),
        "{error}"
    );
    let wrong_type = def(
        json!({"type": "fillet", "body": "F2.b0", "edges": [corner(b.extrude, 1, 0)], "radius": 1.0}),
    );
    assert_eq!(
        b.doc
            .edit_feature(b.extrude, &wrong_type)
            .unwrap_err()
            .to_string(),
        "cannot change Extrude1 (extrude) into a fillet"
    );
}

#[test]
fn deleting_refuses_dependents_unless_asked() {
    let mut b = block();
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 2.0);
    let error = b.doc.delete_feature(b.extrude, false).unwrap_err();
    assert_eq!(
        error,
        ModelError::Dependents {
            feature: "Extrude1".to_owned(),
            dependents: vec!["Fillet1".to_owned()]
        }
    );
    assert_eq!(
        error.to_string(),
        "Extrude1 is used by Fillet1; delete them too, or change them first"
    );
    assert_eq!(
        b.doc.delete_feature(b.extrude, true).unwrap(),
        vec![b.extrude, fillet]
    );
    let names: Vec<_> = b.doc.parameters().iter().map(|p| p.name()).collect();
    assert_eq!(names, vec!["d1", "d2"]);
    assert!(b.doc.bodies().is_empty());
    assert_eq!(b.doc.marker(), 1);
    b.doc.undo();
    assert_eq!(b.doc.features().count(), 3);
    assert_eq!(b.doc.bodies()[0].name, "Body1");
    // A feature without dependents just goes.
    assert_eq!(b.doc.delete_feature(fillet, false).unwrap(), vec![fillet]);
    assert!(b.doc.delete_feature(FeatureUid(42), false).is_err());
}

#[test]
fn reordering_keeps_references_pointing_back() {
    let mut b = block();
    let sketch2 = b.doc.add_sketch(SketchPlane::Xy).unwrap().uid;
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 2.0);
    let error = b.doc.move_feature(fillet, 1).unwrap_err().to_string();
    assert_eq!(
        error,
        "Fillet1 cannot move there: Fillet1: Extrude1 (F2) does not come before this feature in the timeline"
    );
    assert!(b.doc.move_feature(b.sketch, 2).is_err());
    b.doc.move_feature(sketch2, 0).unwrap();
    let order: Vec<_> = b.doc.features().map(|f| f.name.clone()).collect();
    assert_eq!(order, vec!["Sketch2", "Sketch1", "Extrude1", "Fillet1"]);
    assert_eq!(b.doc.undo_label(), Some("Move Sketch2"));
    assert!(b.evaluated().is_empty());
    assert!(b.doc.move_feature(sketch2, 9).is_err());
}

#[test]
fn rejected_commands_change_nothing() {
    let mut b = block();
    let features = b.doc.features().count();
    let params = b.doc.parameters().len();
    let undo = b.doc.undo_label().map(str::to_owned);
    let sketch = b.sketch;
    let body = b.body;
    let region = b.region.clone();
    let rejected: Vec<(FeatureDef<ValueInput>, &str)> = vec![
        (
            extrude(sketch, &[&"r{c9}".parse().unwrap()], 5.0, "new_body", &[]),
            "Sketch1 has no profile r{c9}",
        ),
        (
            extrude(b.extrude, &[&region], 5.0, "new_body", &[]),
            "Extrude1 (F2) is not a sketch",
        ),
        (
            extrude(FeatureUid(9), &[&region], 5.0, "new_body", &[]),
            "feature F9 does not exist",
        ),
        (
            extrude(sketch, &[&region], 0.0, "new_body", &[]),
            "extrude distance must not be zero",
        ),
        (
            extrude(sketch, &[&region], 5.0, "new_body", &[body]),
            "a new body has no participant bodies",
        ),
        // A profile listed twice is no error: the profiles are a set
        // (mitcad#199, profile_selection_tests.rs).
        (
            def(
                json!({"type": "extrude", "profiles": [{"sketch": sketch, "region": region}],
                       "extent": {"type": "distance", "distance": "d99"}, "operation": "cut"}),
            ),
            "extent.distance: parameter d99 does not exist",
        ),
        (
            def(json!({"type": "fillet", "body": body, "edges": [], "radius": 1.0})),
            "no edges selected",
        ),
        (
            def(
                json!({"type": "fillet", "body": "F1.b0", "edges": [corner(b.extrude, 1, 0)], "radius": 1.0}),
            ),
            "Sketch1 (F1) does not create bodies",
        ),
        (
            def(
                json!({"type": "fillet", "body": body, "edges": [corner(FeatureUid(9), 1, 0)], "radius": 1.0}),
            ),
            "feature F9 does not exist",
        ),
        (
            def(
                json!({"type": "fillet", "body": body, "edges": [corner(b.extrude, 1, 0)], "radius": -1.0}),
            ),
            "fillet radius must be greater than zero, got -1",
        ),
        (
            def(
                json!({"type": "chamfer", "body": body, "edges": [corner(b.extrude, 1, 0)],
                       "size": {"type": "distance_angle", "distance": 1.0, "angle": 2.0}}),
            ),
            "the chamfer angle must be between 0 and 90 degrees",
        ),
    ];
    for (definition, expected) in rejected {
        let error = b
            .doc
            .add_feature(&definition, None)
            .unwrap_err()
            .to_string();
        assert!(error.contains(expected), "'{expected}' not in '{error}'");
    }
    // An empty name (a name in use is allowed, mitcad#1107).
    assert!(b
        .doc
        .add_feature(
            &extrude(sketch, &[&region], 1.0, "new_body", &[]),
            Some(" ")
        )
        .is_err());
    let error = b
        .doc
        .add_rectangle(sketch, [0.0, 0.0], &num(0.0), &num(5.0))
        .unwrap_err();
    // In plain words, without the dimension's kind as a value; the id in
    // the agents' detail (mitcad#5071).
    let error = error.to_string();
    assert!(
        error.starts_with("a dimension's value must be greater than zero, got 0"),
        "{error}"
    );
    assert!(!error.contains("length must"), "{error}");
    assert!(b
        .doc
        .add_circle(sketch, [f64::NAN, 0.0], &num(5.0))
        .is_err());
    assert!(b.doc.add_circle(b.extrude, [0.0, 0.0], &num(5.0)).is_err());
    assert!(b.doc.set_parameter("nope", 1.0).is_err());
    assert!(b.doc.set_parameter("d1", f64::INFINITY).is_err());
    assert!(b.doc.add_parameter("d1", 1.0, "").is_err());
    assert_eq!(
        b.doc.delete_parameter("d1").unwrap_err().to_string(),
        "parameter d1 is used by Sketch1"
    );

    assert_eq!(b.doc.features().count(), features);
    assert_eq!(b.doc.parameters().len(), params);
    assert_eq!(b.doc.undo_label().map(str::to_owned), undo);
}

#[test]
fn parameters_and_features_can_be_renamed() {
    let mut b = block();
    b.doc.add_parameter("wall", 2.5, "user").unwrap();
    b.doc.rename_parameter("d3", "height").unwrap();
    // Features refer to parameters by id, so they follow the rename.
    b.doc.set_parameter("height", 25.0).unwrap();
    assert_eq!(b.history(b.body), "prism(F2:0..25)");
    b.doc.rename_feature(b.extrude, "Base").unwrap();
    assert_eq!(b.doc.feature(b.extrude).unwrap().name, "Base");
    // Features may share a name (mitcad#1107): an extrude takes its
    // sketch's; an empty name is refused.
    b.doc.rename_feature(b.extrude, "Sketch1").unwrap();
    assert_eq!(b.doc.feature(b.extrude).unwrap().name, "Sketch1");
    assert_eq!(b.doc.feature(b.sketch).unwrap().name, "Sketch1");
    assert!(b.doc.rename_feature(b.extrude, "").is_err());
    b.doc.delete_parameter("wall").unwrap();
    assert!(b.doc.parameters().find("wall").is_none());
    // Default names count per type and skip used ones.
    let sketch = b.doc.add_sketch(SketchPlane::Xy).unwrap();
    assert_eq!(sketch.name, "Sketch2");
}

#[test]
fn expressions_drive_features_and_recompute_only_on_value_changes() {
    let mut b = block();
    // The extrude distance follows the sketch width.
    let changed = b
        .doc
        .set_parameter_expression("d3", "d1 / 3 + 5 mm", None)
        .unwrap();
    assert_eq!(changed, vec!["d3"]);
    assert_eq!(b.history(b.body), "prism(F2:0..25)");
    assert_eq!(b.evaluated(), vec![b.extrude]);
    b.doc.set_parameter("d1", 90.0).unwrap();
    assert_eq!(b.evaluated(), vec![b.sketch, b.extrude]);
    assert_eq!(b.history(b.body), "prism(F2:0..35)");
    // The same value in another form changes the definition, not the
    // geometry: nothing recomputes.
    let recomputes = b.doc.recompute_count();
    assert!(b
        .doc
        .set_parameter_expression("d3", "(d1 / 3 + 5 mm)", None)
        .unwrap()
        .is_empty());
    assert_eq!(b.doc.recompute_count(), recomputes);
    assert_eq!(b.doc.undo_label(), Some("Change d3"));
    // Renames rewrite references; features follow by id.
    b.doc.rename_parameter("d1", "width").unwrap();
    assert_eq!(b.doc.recompute_count(), recomputes);
    let params = b.doc.parameters();
    let d3 = params.get(params.find("d3").unwrap()).unwrap();
    assert_eq!(d3.expression(), "(width / 3 + 5 mm)");
    // A parameter another one uses cannot go; cycles and unit mismatches
    // are refused and change nothing.
    b.doc
        .add_parameter_expression("wall", "2 mm", None, "")
        .unwrap();
    b.doc
        .add_parameter_expression("rim", "wall * 2", None, "")
        .unwrap();
    assert_eq!(
        b.doc.delete_parameter("wall").unwrap_err().to_string(),
        "parameter wall is used by rim"
    );
    assert_eq!(
        b.doc
            .set_parameter_expression("wall", "rim / 2", None)
            .unwrap_err()
            .to_string(),
        "circular reference: wall -> rim -> wall"
    );
    assert!(b
        .doc
        .set_parameter_expression("width", "30 deg", None)
        .unwrap_err()
        .to_string()
        .contains("expected length, found angle"),);
    assert!(b
        .doc
        .set_parameter_expression("width", "60", Some(crate::expr::Unit::DEG))
        .unwrap_err()
        .to_string()
        .contains("Sketch1 uses it as a length"));
    // An angle parameter has degrees; a unitless one has no unit.
    b.doc
        .add_parameter_expression("tilt", "PI / 4 * 1 rad", None, "")
        .unwrap();
    b.doc
        .add_parameter_expression("count", "3", None, "")
        .unwrap();
    let params = b.doc.parameters();
    let unit = |name: &str| params.get(params.find(name).unwrap()).unwrap().unit();
    assert_eq!(unit("tilt"), crate::expr::Unit::DEG);
    assert_eq!(unit("count"), crate::expr::Unit::NONE);
    // A length slot cannot take an angle parameter.
    let error = b
        .doc
        .add_feature(&extrude(b.sketch, &[&b.region], 1.0, "new_body", &[]), None)
        .map(|_| ());
    assert!(error.is_ok());
    let tilted = def(
        json!({"type": "extrude", "profiles": [{"sketch": b.sketch, "region": b.region}],
                            "extent": {"type": "distance", "distance": "tilt"}, "operation": "new_body"}),
    );
    assert_eq!(
        b.doc.add_feature(&tilted, None).unwrap_err().to_string(),
        "extent.distance: parameter tilt is an angle, not a length"
    );
}

#[test]
fn previews_do_not_commit_and_the_commit_reuses_them() {
    let mut b = block();
    let sketch = b.doc.add_sketch(SketchPlane::Xy).unwrap().uid;
    let region = b
        .doc
        .add_circle(sketch, [30.0, 20.0], &num(10.0))
        .unwrap()
        .region;
    let cut = extrude(sketch, &[&region], 30.0, "cut", &[b.body]);
    let features = b.doc.features().count();
    let params = b.doc.parameters().len();
    let report = b.doc.preview_add(&cut, None).unwrap();
    assert_eq!(report.name, "Extrude2");
    assert_eq!(report.status, FeatureStatus::Ok);
    assert!(report.tool);
    assert_eq!(report.bodies, vec![(b.body, "Body1".to_owned(), true)]);
    assert_eq!(
        b.doc.preview_body(b.body).unwrap().history,
        "cut(prism(F2:0..20),prism(F4:0..30))"
    );
    assert_eq!(b.doc.preview_tool().unwrap().history, "prism(F4:0..30)");
    // Nothing changed.
    assert_eq!(b.doc.features().count(), features);
    assert_eq!(b.doc.parameters().len(), params);
    assert_eq!(b.history(b.body), "prism(F2:0..20)");

    let booleans = b.doc.kernel().count("cut");
    b.doc.add_feature(&cut, None).unwrap();
    assert!(b.evaluated().is_empty());
    assert_eq!(b.doc.kernel().count("cut"), booleans);
    assert!(b.doc.preview_body(b.body).is_none());

    // A failing preview reports the error.
    b.doc.kernel().fail.borrow_mut().insert("fillet");
    let fillet = def(
        json!({"type": "fillet", "body": b.body, "edges": [corner(b.extrude, 1, 0)], "radius": 1.0}),
    );
    let report = b.doc.preview_add(&fillet, None).unwrap();
    assert_eq!(report.status, FeatureStatus::failed("fillet failed"));
    // An invalid one is rejected like the command.
    let bad = def(json!({"type": "fillet", "body": b.body, "edges": [], "radius": 1.0}));
    assert!(b.doc.preview_add(&bad, None).is_err());
}

#[test]
fn fuse720_preview_preflight_refusals_discard_previous_result() {
    for attempt in 0..8 {
        let mut b = block();
        let witness_sketch = b.doc.add_sketch(SketchPlane::Xy).unwrap().uid;
        let witness_region = b
            .doc
            .add_rectangle(witness_sketch, [100.0, 100.0], &num(10.0), &num(12.0))
            .unwrap()
            .region;
        let witness_feature = b
            .doc
            .add_feature(
                &extrude(witness_sketch, &[&witness_region], 8.0, "new_body", &[]),
                None,
            )
            .unwrap()
            .uid;
        let witness_body = BodyUid::new(witness_feature, 0);
        let witness_history = b.history(witness_body);
        b.doc.mark_saved();
        b.doc.set_parameter("d3", 35.0).unwrap();
        b.doc.undo().unwrap();
        let before = b.doc.to_json();
        let revision = b.doc.revision();
        let depth = b.doc.undo_depth();
        let undo = b.doc.undo_label().map(str::to_owned);
        let redo = b.doc.redo_label().map(str::to_owned);
        let committed = b.history(b.body);
        let good = extrude(b.sketch, &[&b.region], 25.0, "new_body", &[]);
        let bad = extrude(
            b.sketch,
            &[&"r{c9}".parse().unwrap()],
            30.0,
            "new_body",
            &[],
        );
        let mut cold = Document::from_json(&before, MockKernel::default()).unwrap();
        assert_eq!(
            b.doc.preview_edit(b.extrude, &good).unwrap().status,
            FeatureStatus::Ok
        );
        assert_ne!(b.doc.preview_body(b.body).unwrap().history, committed);
        assert!(b.doc.preview_feature().is_some());

        let rejected = match attempt {
            0 => b.doc.preview_add(&bad, None).is_err(),
            1 => b.doc.preview_edit(b.extrude, &bad).is_err(),
            2 => b.doc.preview_add_batch(&good, &[bad], None, None).is_err(),
            3 => b
                .doc
                .preview_add_to(&good, None, Some(crate::ids::ComponentUid(u32::MAX)))
                .is_err(),
            4 => b.doc.preview_add(&good, Some(" ")).is_err(),
            5 => b
                .doc
                .preview_add_batch(&good, &[], None, Some(crate::ids::ComponentUid(u32::MAX)))
                .is_err(),
            6 => b
                .doc
                .preview_add_batch(&good, &[], Some(" "), None)
                .is_err(),
            _ => b.doc.preview_edit(FeatureUid(u64::MAX), &good).is_err(),
        };
        assert!(rejected, "preflight case {attempt}");
        assert!(
            b.doc.preview_feature().is_none(),
            "stale definition for case {attempt}"
        );
        assert!(
            b.doc.preview_body(b.body).is_none(),
            "stale shape for case {attempt}"
        );
        assert!(
            b.doc.preview_tool().is_none(),
            "stale tool for case {attempt}"
        );
        assert_eq!(
            (b.doc.to_json(), b.doc.revision(), b.doc.undo_depth()),
            (before, revision, depth)
        );
        assert_eq!(b.doc.undo_label(), undo.as_deref());
        assert_eq!(b.doc.redo_label(), redo.as_deref());
        assert!(!b.doc.is_modified());
        assert_eq!(b.history(b.body), committed);
        assert_eq!(b.status(b.extrude), FeatureStatus::Ok);
        assert_eq!(b.history(witness_body), witness_history);
        assert_eq!(b.status(witness_feature), FeatureStatus::Ok);

        // A new valid preview and commit must recover exactly as on a freshly
        // reopened document, without requiring a cache reset or guessed rebind.
        let fresh = b.doc.preview_edit(b.extrude, &good).unwrap();
        assert_eq!(fresh.status, FeatureStatus::Ok);
        b.doc.edit_feature(b.extrude, &good).unwrap();
        cold.edit_feature(b.extrude, &good).unwrap();
        assert_eq!(b.doc.to_json(), cold.to_json());
        assert_eq!(b.history(b.body), cold.body_shape(b.body).unwrap().history);
        assert_eq!(b.doc.undo_depth(), depth + 1);
        assert_eq!(b.doc.redo_label(), None);
        assert_eq!(b.history(witness_body), witness_history);
        b.doc.undo().unwrap();
        assert_eq!(b.history(b.body), committed);
        assert_eq!(b.doc.revision(), revision);
        b.doc.redo().unwrap();
        assert_eq!(b.history(witness_body), witness_history);
        assert_eq!(b.history(b.body), cold.body_shape(b.body).unwrap().history);
    }
}

#[test]
fn fuse720_preview_temporary_marker_is_not_revision_freshness() {
    let mut b = block();
    b.doc.mark_saved();
    b.doc.set_parameter("d3", 35.0).unwrap();
    b.doc.undo().unwrap();
    let before = b.doc.to_json();
    let revision = b.doc.revision();
    let depth = b.doc.undo_depth();
    let committed = b.history(b.body);
    let good = extrude(b.sketch, &[&b.region], 25.0, "new_body", &[]);
    let original_marker = b.doc.marker();
    assert_eq!(
        b.doc.preview_edit(b.extrude, &good).unwrap().status,
        FeatureStatus::Ok
    );
    assert!(b.doc.preview_feature().is_some());
    b.doc.set_temporary_marker(original_marker - 1).unwrap();
    assert_eq!(b.doc.revision(), revision);
    assert_eq!(b.doc.undo_depth(), depth);
    assert!(b.doc.preview_feature().is_none());
    assert!(b.doc.preview_body(b.body).is_none());
    assert_eq!(b.doc.marker(), original_marker - 1);
    assert!(b.doc.body_shape(b.body).is_none());
    assert_eq!(b.doc.redo_label(), Some("Change d3"));
    b.doc.set_temporary_marker(original_marker).unwrap();
    assert_eq!(b.doc.revision(), revision);
    assert_eq!(b.doc.undo_depth(), depth);
    assert_eq!(b.doc.to_json(), before);
    assert_eq!(b.history(b.body), committed);
    assert!(b.doc.preview_feature().is_none());
    assert_eq!(b.doc.redo_label(), Some("Change d3"));
    assert_eq!(
        b.doc.preview_edit(b.extrude, &good).unwrap().status,
        FeatureStatus::Ok
    );
    assert!(b.doc.preview_feature().is_some());
}
#[test]
fn fuse720_checkpoint_preserves_held_marker_side() {
    for transaction in [false, true] {
        for held in [false, true] {
            let mut b = block();
            let end = b.doc.marker();
            for name in ["Left", "Right"] {
                b.doc
                    .create_component(Some(name), crate::Transform::IDENTITY, false)
                    .unwrap();
            }
            if held {
                b.doc.set_marker_among_entries(end, 1).unwrap();
            }
            b.doc.set_temporary_marker(end - 1).unwrap();
            let original = b.doc.to_json();
            let original_end = b.doc.to_json_with_marker(end);
            let original_recovery = b.doc.recovery_state(Some(end)).to_json();
            let revision = b.doc.revision();
            let depth = b.doc.undo_depth();
            let undo = b.doc.undo_label().map(str::to_owned);
            let redo = b.doc.redo_label().map(str::to_owned);
            let disturb = |doc: &mut Document<MockKernel>| {
                doc.set_temporary_marker(end).unwrap();
                doc.set_marker_among_entries(end, if held { 2 } else { 1 })
                    .unwrap();
                doc.set_temporary_marker(end - 1).unwrap();
            };
            if transaction {
                let error = b.doc.all_or_nothing(|doc| -> Result<(), ModelError> {
                    disturb(doc);
                    Err(ModelError::Cancelled)
                });
                assert_eq!(error, Err(ModelError::Cancelled));
            } else {
                let token = b.doc.begin_command().unwrap();
                disturb(&mut b.doc);
                b.doc.restore_command(&token).unwrap();
                b.doc.discard_command(&token).unwrap();
            }
            assert_eq!(b.doc.to_json(), original);
            assert_eq!((b.doc.revision(), b.doc.undo_depth()), (revision, depth));
            assert_eq!(b.doc.undo_label(), undo.as_deref());
            assert_eq!(b.doc.redo_label(), redo.as_deref());
            assert_eq!(
                b.doc.to_json_with_marker(end),
                original_end,
                "transaction={transaction} held={held}: wrong marker save side"
            );
            assert_eq!(b.doc.recovery_state(Some(end)).to_json(), original_recovery);
            b.doc.set_temporary_marker(end).unwrap();
            assert_eq!(b.doc.marker_entries(), if held { 1 } else { 2 });
            assert_eq!(b.doc.revision(), revision);
            assert_eq!(b.doc.to_json(), original_end);
            assert_eq!(b.history(b.body), "prism(F2:0..20)");
        }
    }
}

#[test]
fn fuse720_checkpoint_restores_ongoing_undo_grouping() {
    for transaction in [false, true] {
        for grouped in [false, true] {
            let mut b = block();
            let mut control = block();
            for doc in [&mut b.doc, &mut control.doc] {
                if grouped {
                    doc.merge_undo_as_made(Some((doc.undo_depth(), "Keep working")));
                }
                doc.set_parameter("d1", 60.0).unwrap();
                doc.set_parameter("d2", 45.0).unwrap();
            }
            let before = b.doc.to_json();
            let revision = b.doc.revision();
            let depth = b.doc.undo_depth();
            let disturb = |doc: &mut Document<MockKernel>| {
                if grouped {
                    doc.merge_undo_as_made(None);
                } else {
                    doc.merge_undo_as_made(Some((doc.undo_depth(), "Discarded work")));
                }
                doc.set_parameter("d1", 100.0).unwrap();
                doc.set_parameter("d3", 30.0).unwrap();
            };
            if transaction {
                let result = b.doc.all_or_nothing(|doc| -> Result<(), ModelError> {
                    disturb(doc);
                    Err(ModelError::Cancelled)
                });
                assert_eq!(result, Err(ModelError::Cancelled));
            } else {
                let token = b.doc.begin_command().unwrap();
                disturb(&mut b.doc);
                b.doc.restore_command(&token).unwrap();
                b.doc.discard_command(&token).unwrap();
            }
            assert_eq!(b.doc.to_json(), before);
            assert_eq!((b.doc.revision(), b.doc.undo_depth()), (revision, depth));
            assert_eq!(b.doc.undo_label(), control.doc.undo_label());
            for doc in [&mut b.doc, &mut control.doc] {
                doc.set_parameter("d1", 80.0).unwrap();
                doc.set_parameter("d2", 55.0).unwrap();
                doc.set_parameter("d3", 37.0).unwrap();
                doc.merge_undo_as_made(None);
            }
            assert_eq!(b.doc.to_json(), control.doc.to_json());
            assert_eq!(
                b.doc.undo_depth(),
                control.doc.undo_depth(),
                "transaction={transaction} grouped={grouped}: leaked history grouping"
            );
            assert_eq!(b.history(b.body), control.history(control.body));
            let final_state = b.doc.to_json();
            let final_depth = b.doc.undo_depth();
            // Compare every history step, not simply the last label or count.
            for _ in 0..final_depth {
                assert_eq!(b.doc.undo(), control.doc.undo());
                assert_eq!(b.doc.to_json(), control.doc.to_json());
                assert_eq!(b.doc.redo_label(), control.doc.redo_label());
            }
            for _ in 0..final_depth {
                assert_eq!(b.doc.redo(), control.doc.redo());
                assert_eq!(b.doc.to_json(), control.doc.to_json());
            }
            assert_eq!(b.doc.to_json(), final_state);
            assert_eq!(b.history(b.body), control.history(control.body));
        }
    }
}

#[test]
fn fuse720_abandoned_history_keeps_pending_deleted_parameter_ownership() {
    // Deletion is split into separate commands but the UI merges the run as
    // one. An unrelated empty redo or speculative undo must not lose the
    // evidence that an orphaned parameter belonged to the deleted feature.
    for interrupt in ["none", "empty redo", "checkpoint", "transaction"] {
        for keep_user in [false, true] {
            let mut b = block();
            let other = b.circle_extrude("new_body", &[]);
            b.doc
                .set_parameter_expression("d5", "d3 / 4", None)
                .unwrap();
            if keep_user {
                b.doc
                    .add_parameter_expression("keeper", "d3 * 2", None, "")
                    .unwrap();
            }
            let before = b.doc.to_json();
            let depth = b.doc.undo_depth();
            let count = b.doc.parameters().len();
            b.doc.delete_feature(b.extrude, false).unwrap();
            let orphan = b.doc.parameters().find("d3").unwrap();
            assert_eq!(b.doc.parameters().owner(orphan), None);
            assert_eq!(b.doc.parameters().get(orphan).unwrap().value(), 20.0);
            let intermediate = b.doc.to_json();
            let revision = b.doc.revision();
            let intermediate_depth = b.doc.undo_depth();
            let undo = b.doc.undo_label().map(str::to_owned);

            match interrupt {
                "none" => (),
                "empty redo" => assert_eq!(b.doc.try_redo().unwrap(), None),
                "checkpoint" => {
                    let token = b.doc.begin_command().unwrap();
                    assert!(b.doc.try_undo().unwrap().is_some());
                    assert!(b
                        .doc
                        .parameters()
                        .owner(b.doc.parameters().find("d3").unwrap())
                        .is_some());
                    b.doc.restore_command(&token).unwrap();
                    b.doc.discard_command(&token).unwrap();
                }
                "transaction" => {
                    let result = b.doc.all_or_nothing(|doc| -> Result<(), ModelError> {
                        assert!(doc.try_undo().unwrap().is_some());
                        Err(ModelError::Cancelled)
                    });
                    assert_eq!(result, Err(ModelError::Cancelled));
                }
                _ => unreachable!(),
            }
            assert_eq!(b.doc.to_json(), intermediate, "{interrupt}");
            assert_eq!(
                (b.doc.revision(), b.doc.undo_depth()),
                (revision, intermediate_depth)
            );
            assert_eq!(b.doc.undo_label(), undo.as_deref());
            assert_eq!(b.doc.redo_label(), None);
            b.doc.delete_feature(other, false).unwrap();
            b.doc.merge_undo(depth, "Delete both");
            assert_eq!(
                b.doc.parameters().find("d3").is_some(),
                keep_user,
                "{interrupt}"
            );
            assert!(b.doc.parameters().find("d5").is_none());
            if keep_user {
                assert_eq!(
                    b.doc
                        .parameters()
                        .get(b.doc.parameters().find("keeper").unwrap())
                        .unwrap()
                        .value(),
                    40.0
                );
                assert_eq!(
                    b.doc
                        .parameters()
                        .get(b.doc.parameters().find("d3").unwrap())
                        .unwrap()
                        .value(),
                    20.0
                );
            }
            assert_eq!(
                b.doc.parameters().len(),
                count - if keep_user { 1 } else { 2 }
            );
            assert_eq!(b.doc.undo_depth(), depth + 1);
            let after = b.doc.to_json();
            assert_eq!(b.doc.try_undo().unwrap().as_deref(), Some("Delete both"));
            assert_eq!(b.doc.to_json(), before);
            assert_eq!(b.doc.try_redo().unwrap().as_deref(), Some("Delete both"));
            assert_eq!(b.doc.to_json(), after);
        }
    }
}
// Revisions and the saved state (P8).
#[test]
fn revisions_tell_the_saved_state_through_undo_and_redo() {
    // An empty document has nothing to save.
    assert!(!Document::new(MockKernel::default()).is_modified());

    let mut b = block();
    assert!(b.doc.is_modified());
    b.doc.mark_saved();
    assert!(!b.doc.is_modified());
    let saved = b.doc.revision();

    // A command gives a new revision; undo takes the saved one back and
    // redo the command's.
    b.doc.set_parameter("d3", 35.0).unwrap();
    let changed = b.doc.revision();
    assert_ne!(changed, saved);
    assert!(b.doc.is_modified());
    b.doc.undo();
    assert_eq!(b.doc.revision(), saved);
    assert!(!b.doc.is_modified());
    b.doc.redo();
    assert_eq!(b.doc.revision(), changed);
    assert!(b.doc.is_modified());

    // Saved after the change: undo now leaves the saved state.
    b.doc.mark_saved();
    assert!(!b.doc.is_modified());
    b.doc.undo();
    assert!(b.doc.is_modified());
    // A new command gets a revision no state had, even for the same
    // definition: only undo and redo restore a state.
    b.doc.set_parameter("d3", 35.0).unwrap();
    assert!(![saved, changed].contains(&b.doc.revision()));
    assert!(b.doc.is_modified());
}

#[test]
fn only_a_changed_definition_is_a_new_revision() {
    let mut b = block();
    b.doc.mark_saved();
    let revision = b.doc.revision();
    // Rejected commands and commands that change nothing.
    assert!(b.doc.set_parameter("d99", 1.0).is_err());
    assert!(b.doc.set_marker(99).is_err());
    let rejected = extrude(b.sketch, &[&"r{c9}".parse().unwrap()], 5.0, "new_body", &[]);
    assert!(b.doc.add_feature(&rejected, None).is_err());
    b.doc.set_parameter("d3", 20.0).unwrap();
    b.doc.set_marker(b.doc.marker()).unwrap();
    // Recompute and previews.
    b.doc.recompute();
    let fillet = def(
        json!({"type": "fillet", "body": b.body, "edges": [corner(b.extrude, 1, 0)], "radius": 1.0}),
    );
    b.doc.preview_add(&fillet, None).unwrap();
    assert_eq!(b.doc.revision(), revision);
    b.doc.clear_preview();
    // Saving again, and the design file.
    b.doc.mark_saved();
    let _ = b.doc.to_json();
    assert_eq!(b.doc.revision(), revision);
    assert!(!b.doc.is_modified());

    // Steps merged into one: the state before them keeps its revision, the
    // state after them its own.
    let depth = b.doc.undo_depth();
    b.doc.set_parameter("d1", 70.0).unwrap();
    b.doc.set_parameter("d2", 50.0).unwrap();
    let merged = b.doc.revision();
    b.doc.merge_undo(depth, "Change Size");
    assert_eq!(b.doc.revision(), merged);
    assert!(b.doc.is_modified());
    assert_eq!(b.doc.undo().as_deref(), Some("Change Size"));
    assert_eq!(b.doc.revision(), revision);
    assert!(!b.doc.is_modified());
    b.doc.redo();
    assert_eq!(b.doc.revision(), merged);

    // Commands that recompute nothing are changes too.
    b.doc.undo();
    b.doc.rename_parameter("d1", "width").unwrap();
    assert!(b.doc.is_modified());
    b.doc.undo();
    assert!(!b.doc.is_modified());
}

#[test]
fn a_loaded_document_is_modified_until_marked_saved() {
    let b = block();
    let mut loaded = Document::from_json(&b.doc.to_json(), MockKernel::default()).unwrap();
    // It may be an imported design or recovered work rather than the file
    // it is saved to.
    assert!(loaded.is_modified());
    loaded.recompute();
    loaded.mark_saved();
    assert!(!loaded.is_modified());
    loaded.set_parameter("d3", 35.0).unwrap();
    assert!(loaded.is_modified());
    loaded.undo();
    assert!(!loaded.is_modified());
}

/// A single `=` inside the expression is a comparison, not the split of
/// `name = expression` (mitcad#231; moved from the expression tests when
/// they became the crate mitcad-expr, mitcad#777).
#[test]
fn split_named_keeps_comparisons_in_the_expression() {
    assert_eq!(
        crate::document::split_named("w = if(a = 1; 2; 3)"),
        Some(("w", "if(a = 1; 2; 3)"))
    );
    assert_eq!(crate::document::split_named("if(a = 1; 2; 3)"), None);
}

#[test]
fn a_profile_deleted_from_its_sketch_is_told_and_replaced() {
    // mitcad#1264: a circle extruded, another drawn and the first deleted
    // (in this order: deleted first, the new circle would take its free
    // number and so its profile); the extrusion's old profile is missing, and
    // an edit to the new one is not refused beside it.
    let mut doc = Document::new(MockKernel::default());
    let sketch = doc.add_sketch(SketchPlane::Xy).unwrap().uid;
    let old = doc
        .add_circle(sketch, [0.0, 0.0], &num(10.0))
        .unwrap()
        .region;
    let uid = doc
        .add_feature(&extrude(sketch, &[&old], 5.0, "new_body", &[]), None)
        .unwrap()
        .uid;
    assert!(doc.missing_profiles(uid).is_empty());
    let new = doc
        .add_circle(sketch, [20.0, 0.0], &num(8.0))
        .unwrap()
        .region;
    let first: EntityUid = old.segments().find_map(|s| s.curve.entity()).unwrap();
    doc.edit_sketch(sketch, "Delete", |edit| {
        edit.remove(&[format!("c{}", first.0).parse().unwrap()])
    })
    .unwrap();
    assert!(matches!(doc.status(uid), Some(FeatureStatus::Failed(_))));
    let missing = doc.missing_profiles(uid);
    assert_eq!(missing.len(), 1);
    assert_eq!((missing[0].sketch, &missing[0].region), (sketch, &old));
    // Beside the missing one the new pick is refused; alone it builds.
    let both = extrude(sketch, &[&old, &new], 5.0, "new_body", &[]);
    assert!(doc.edit_feature(uid, &both).is_err());
    doc.edit_feature(uid, &extrude(sketch, &[&new], 5.0, "new_body", &[]))
        .unwrap();
    assert!(doc.missing_profiles(uid).is_empty());
    assert_eq!(doc.bodies().len(), 1);
}

/// Several features suppressed and unsuppressed in one undo step and one
/// recompute (mitcad#4532: the import's runs of items suppressed in the
/// file); nothing changes where every feature already is so, and an
/// unknown feature changes none.
#[test]
fn several_features_are_suppressed_in_one_step() {
    let mut b = block();
    let plain = b.history(b.body);
    let fillet = b.fillet(&[&corner(b.extrude, 1, 0)], 2.0);
    let cut = b.circle_extrude("cut", &[b.body]);
    let full = b.history(b.body);
    assert_ne!(full, plain);
    let added = b.doc.undo_label().map(str::to_owned);
    b.doc.set_suppressed_many(&[fillet, cut], true).unwrap();
    assert_eq!(b.status(fillet), FeatureStatus::Suppressed);
    assert_eq!(b.status(cut), FeatureStatus::Suppressed);
    assert_eq!(b.history(b.body), plain);
    assert_eq!(b.doc.undo_label(), Some("Suppress 2 features"));
    let depth = b.doc.undo_depth();
    b.doc.set_suppressed_many(&[cut, fillet], true).unwrap();
    assert_eq!(b.doc.undo_depth(), depth);
    // One undo takes both back.
    b.doc.undo();
    assert_eq!(b.history(b.body), full);
    assert_eq!(b.doc.undo_label().map(str::to_owned), added);
    // Unsuppressed together; one alone is named.
    b.doc.set_suppressed_many(&[fillet, cut], true).unwrap();
    b.doc.set_suppressed_many(&[cut, fillet], false).unwrap();
    assert_eq!(b.status(fillet), FeatureStatus::Ok);
    assert_eq!(b.history(b.body), full);
    assert_eq!(b.doc.undo_label(), Some("Unsuppress 2 features"));
    b.doc.set_suppressed_many(&[cut], true).unwrap();
    assert_eq!(b.doc.undo_label(), Some("Suppress Extrude2"));
    assert!(b
        .doc
        .set_suppressed_many(&[fillet, FeatureUid(99)], true)
        .is_err());
    assert_eq!(b.status(fillet), FeatureStatus::Ok);
}

/// A recompute whose monitor names the features that must build stops at
/// the first of them that fails (mitcad#4795: the `.f3d` import's retry of
/// a suppressed item with a fillet suppressed long before it built again
/// rebuilt every feature after it for minutes, though the fillet after it
/// on the same edge failed at once): the command is refused, the document
/// stays as it was, and the features after the one that failed are not
/// gone through.
#[test]
fn a_recompute_stops_where_a_feature_that_must_build_fails() {
    use std::sync::Arc;

    use crate::monitor::MUST_BUILD_FAILED;
    use crate::RecomputeMonitor;

    let mut b = block();
    let corner1 = corner(b.extrude, 1, 1);
    let first = b.fillet(&[&corner1], 3.0);
    b.doc.set_suppressed(first, true).unwrap();
    // A fillet of the same edge, and a cut after it.
    let second = b.fillet(&[&corner1], 2.0);
    let cut = b.circle_extrude("cut", &[b.body]);
    assert_eq!(b.status(second), FeatureStatus::Ok);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    // Without a monitor: the first fillet takes the second one's edge.
    b.doc.set_suppressed_many(&[first], false).unwrap();
    assert!(matches!(b.status(second), FeatureStatus::Failed(_)));
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    b.doc.undo();
    assert_eq!(b.status(second), FeatureStatus::Ok);
    let depth = b.doc.undo_depth();
    let history = b.history(b.body);
    // With a monitor that wants the second fillet and the cut built.
    let monitor = Arc::new(RecomputeMonitor::new());
    monitor.stop_at_failure_of([second, cut]);
    b.doc.set_monitor(Some(Arc::clone(&monitor)));
    let refused = b.doc.set_suppressed_many(&[first], false);
    b.doc.set_monitor(None);
    assert!(matches!(refused, Err(ModelError::Cancelled)), "{refused:?}");
    assert_eq!(monitor.cancel_reason().as_deref(), Some(MUST_BUILD_FAILED));
    assert_eq!(monitor.failed_must_build(), Some(second));
    let at = b.doc.features().position(|f| f.uid == second).unwrap();
    assert_eq!(monitor.progress().position, at);
    assert_eq!(b.doc.undo_depth(), depth);
    assert_eq!(b.status(first), FeatureStatus::Suppressed);
    assert_eq!(b.status(second), FeatureStatus::Ok);
    assert_eq!(b.history(b.body), history);
    // A monitor that wants only the cut built lets the change through.
    let monitor = Arc::new(RecomputeMonitor::new());
    monitor.stop_at_failure_of([cut]);
    b.doc.set_monitor(Some(monitor));
    b.doc.set_suppressed_many(&[first], false).unwrap();
    b.doc.set_monitor(None);
    assert_eq!(b.status(first), FeatureStatus::Ok);
    assert!(matches!(b.status(second), FeatureStatus::Failed(_)));
}

/// A recompute whose monitor gives a feature a time stops inside that
/// feature's evaluation once it runs longer (mitcad#4929: in the `.f3d`
/// import's retry of a suppressed item with features suppressed before it
/// built again, one chamfer that had built went through over a hundred
/// tries in one evaluation, for minutes, and the stop at a failure of
/// mitcad#4795 looks at a feature only once its evaluation returns): the
/// command is refused, the monitor says why, and the document stays as it
/// was.
#[test]
fn a_recompute_stops_where_an_evaluation_runs_past_its_time() {
    use std::sync::Arc;
    use std::time::{Duration, Instant};

    use crate::monitor::EVALUATION_TOO_LONG;
    use crate::RecomputeMonitor;

    let mut b = block();
    let corner1 = corner(b.extrude, 1, 1);
    let fillet = b.fillet(&[&corner1], 3.0);
    b.doc.set_suppressed(fillet, true).unwrap();
    // A cut after the suppressed fillet, which builds it again.
    let cut = b.circle_extrude("cut", &[b.body]);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    let depth = b.doc.undo_depth();
    let history = b.history(b.body);
    // Every evaluation takes a minute longer (the delay ends early on a
    // cancel); the cut may take 50 ms.
    let monitor = Arc::new(RecomputeMonitor::new());
    monitor.set_test_delay(60_000);
    monitor.limit_evaluations([(cut, Duration::from_millis(50))]);
    b.doc.set_monitor(Some(Arc::clone(&monitor)));
    let started = Instant::now();
    let refused = b.doc.set_suppressed_many(&[fillet], false);
    let took = started.elapsed();
    b.doc.set_monitor(None);
    assert!(matches!(refused, Err(ModelError::Cancelled)), "{refused:?}");
    assert_eq!(
        monitor.cancel_reason().as_deref(),
        Some(EVALUATION_TOO_LONG)
    );
    let at = b.doc.features().position(|f| f.uid == cut).unwrap();
    assert_eq!(monitor.progress().position, at);
    // (The cut's evaluation was stopped inside, not held for its minute;
    // the fillet comes from the cache, without an evaluation.)
    // Not times MITCAD_TEST_TIME_SCALE (mitcad#2683): below the test delay of 60 s.
    assert!(took < Duration::from_secs(30), "{took:?}");
    assert_eq!(b.doc.undo_depth(), depth);
    assert_eq!(b.status(fillet), FeatureStatus::Suppressed);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
    assert_eq!(b.history(b.body), history);
    // A time longer than the evaluation lets the change through.
    let monitor = Arc::new(RecomputeMonitor::new());
    monitor.set_test_delay(20);
    monitor.limit_evaluations([(cut, Duration::from_secs(60))]);
    b.doc.set_monitor(Some(Arc::clone(&monitor)));
    b.doc.set_suppressed_many(&[fillet], false).unwrap();
    b.doc.set_monitor(None);
    assert_eq!(monitor.cancel_reason(), None);
    assert_eq!(b.status(fillet), FeatureStatus::Ok);
    assert_eq!(b.status(cut), FeatureStatus::Ok);
}

#[test]
fn fuse720_full_rebuild_invalidates_preview_without_editing_history() {
    use crate::RecomputeMonitor;
    use std::sync::Arc;

    let mut b = block();
    b.doc.mark_saved();
    b.doc.set_parameter("d3", 35.0).unwrap();
    b.doc.undo().unwrap();
    let original = b.doc.to_json();
    let revision = b.doc.revision();
    let depth = b.doc.undo_depth();
    let undo = b.doc.undo_label().map(str::to_owned);
    let redo = b.doc.redo_label().map(str::to_owned);
    let committed = b.history(b.body);
    let good = extrude(b.sketch, &[&b.region], 25.0, "new_body", &[]);
    assert_eq!(
        b.doc.preview_edit(b.extrude, &good).unwrap().status,
        FeatureStatus::Ok
    );
    assert_eq!(
        b.doc.preview_body(b.body).unwrap().history,
        "prism(F2:0..25)"
    );

    // A stopped rebuild never replaced the committed geometry or its preview.
    let monitor = Arc::new(RecomputeMonitor::new());
    monitor.cancel();
    b.doc.set_monitor(Some(monitor));
    assert!(matches!(
        b.doc.try_recompute_all(),
        Err(ModelError::Cancelled)
    ));
    b.doc.set_monitor(None);
    assert_eq!(
        b.doc.preview_body(b.body).unwrap().history,
        "prism(F2:0..25)"
    );
    assert_eq!(b.doc.to_json(), original);
    assert_eq!(b.doc.revision(), revision);
    assert_eq!(b.doc.undo_depth(), depth);

    let (stats, changed) = b.doc.try_recompute_all().unwrap();
    assert!(
        !changed,
        "a cache rebuild need not allocate a definition revision"
    );
    assert!(stats.evaluated.contains(&b.extrude));
    assert_eq!(b.doc.to_json(), original);
    assert_eq!(b.doc.revision(), revision);
    assert_eq!(b.doc.undo_depth(), depth);
    assert_eq!(b.doc.undo_label(), undo.as_deref());
    assert_eq!(b.doc.redo_label(), redo.as_deref());
    assert_eq!(b.history(b.body), committed);
    assert!(
        b.doc.preview_feature().is_none(),
        "discard pre-rebuild definition"
    );
    assert!(
        b.doc.preview_body(b.body).is_none(),
        "discard pre-rebuild shape"
    );
    assert!(b.doc.preview_tool().is_none(), "discard pre-rebuild tool");

    // The same authored edit can be explicitly previewed and committed again.
    assert_eq!(
        b.doc.preview_edit(b.extrude, &good).unwrap().status,
        FeatureStatus::Ok
    );
    assert_eq!(
        b.doc.preview_body(b.body).unwrap().history,
        "prism(F2:0..25)"
    );
    b.doc.edit_feature(b.extrude, &good).unwrap();
    assert_eq!(b.history(b.body), "prism(F2:0..25)");
    assert!(b.doc.preview_feature().is_none());
}

#[test]
fn fuse720_full_rebuild_failure_retires_old_successful_preview() {
    let mut b = block();
    let edge = corner(b.extrude, 1, 1);
    let fillet = b.fillet(&[&edge], 2.0);
    let edit = def(json!({"type": "fillet", "body": b.body, "edges": [edge], "radius": 3.0}));
    assert_eq!(
        b.doc.preview_edit(fillet, &edit).unwrap().status,
        FeatureStatus::Ok
    );
    assert!(b.doc.preview_body(b.body).is_some());

    // A forced fresh evaluation discovers a failed kernel operation that
    // the warm preview had evaluated successfully before the rebuild.
    b.doc.kernel().fail.borrow_mut().insert("fillet");
    b.doc.try_recompute_all().unwrap();
    assert!(matches!(b.status(fillet), FeatureStatus::Failed(_)));
    assert!(
        b.doc.preview_feature().is_none(),
        "cannot advertise prior success after upstream failure"
    );
    assert!(b.doc.preview_body(b.body).is_none());
    assert!(b.doc.preview_tool().is_none());

    b.doc.kernel().fail.borrow_mut().remove("fillet");
    b.doc.try_recompute_all().unwrap();
    assert_eq!(b.status(fillet), FeatureStatus::Ok);
    assert_eq!(
        b.doc.preview_edit(fillet, &edit).unwrap().status,
        FeatureStatus::Ok
    );
}

#[test]
fn fuse720_rollback_keeps_saved_feature_and_parameter_ids_after_reopen() {
    use crate::file::FileFormat;
    let mut b = block();
    let root = crate::testing::unique_temp_dir("fuse720-rollback-saved-ids");
    let intermediate = root.join("intermediate.mitcad");
    let recovered = root.join("recovered.mitcad");
    b.doc.set_parameter("d3", 25.0).unwrap();
    b.doc.set_parameter("d3", 30.0).unwrap();
    b.doc.undo().unwrap();
    let start_revision = b.doc.revision();
    let start_depth = b.doc.undo_depth();
    let start_redo = b.doc.redo_label().map(str::to_owned);
    let start = b.doc.command_start();
    let old_feature = b.doc.add_sketch(SketchPlane::Xy).unwrap().uid;
    b.doc.add_parameter("exported", 2.0, "").unwrap();
    let old_parameter = b.doc.parameters().find("exported").unwrap();
    b.doc.save_file(&intermediate, FileFormat::Single).unwrap();
    b.doc.mark_saved();
    let published = Document::load_design(&intermediate, MockKernel::default()).unwrap();
    assert!(published.feature(old_feature).is_some());
    assert_eq!(published.parameters().find("exported"), Some(old_parameter));
    b.doc.back_to_start(start).unwrap();
    assert_eq!(b.doc.revision(), start_revision);
    assert_eq!(b.doc.undo_depth(), start_depth);
    assert_eq!(b.doc.redo_label(), start_redo.as_deref());
    assert!(b.doc.is_modified());
    assert_eq!(b.history(b.body), "prism(F2:0..25)");
    assert!(b.doc.feature(old_feature).is_none());
    assert!(b.doc.parameters().find("exported").is_none());
    b.doc.save_file(&recovered, FileFormat::Single).unwrap();
    let mut reopened = Document::load_design(&recovered, MockKernel::default()).unwrap();
    let new_feature = reopened.add_sketch(SketchPlane::Xy).unwrap().uid;
    reopened.add_parameter("replacement", 3.0, "").unwrap();
    let new_parameter = reopened.parameters().find("replacement").unwrap();
    println!(
        "feature {:?} -> {:?}; parameter {:?} -> {:?}",
        old_feature, new_feature, old_parameter, new_parameter
    );
    let _ = std::fs::remove_file(intermediate);
    let _ = std::fs::remove_file(recovered);
    let _ = std::fs::remove_dir(root);
    assert!(
        new_feature.0 > old_feature.0,
        "reused a published feature identity"
    );
    assert!(
        new_parameter.raw() > old_parameter.raw(),
        "reused a published parameter identity"
    );
}

#[test]
fn fuse720_saved_observation_rollback_keeps_real_intermediate_save() {
    use crate::file::FileFormat;
    // Cover the detached ordinary command start and the retained frontend
    // checkpoint separately: neither can undo an already completed file save.
    for frontend in [false, true] {
        let mut b = block();
        let root = crate::testing::unique_temp_dir("fuse720-save-observation-intermediate");
        let path = root.join("design.mitcad");
        b.doc.save_file(&path, FileFormat::Single).unwrap();
        b.doc.mark_saved();
        let start_revision = b.doc.revision();
        let start_depth = b.doc.undo_depth();
        let start = (!frontend).then(|| b.doc.command_start());
        let token = frontend.then(|| b.doc.begin_command().unwrap());

        b.doc.set_parameter("d3", 35.0).unwrap();
        let published_revision = b.doc.revision();
        b.doc.save_file(&path, FileFormat::Single).unwrap();
        b.doc.mark_saved();
        assert!(!b.doc.is_modified());
        let disk = Document::load_design(&path, MockKernel::default()).unwrap();
        assert_eq!(
            disk.parameters()
                .get(disk.parameters().find("d3").unwrap())
                .unwrap()
                .value(),
            35.0
        );

        if let Some(token) = token.as_deref() {
            b.doc.restore_command(token).unwrap();
        } else {
            b.doc.back_to_start(start.unwrap()).unwrap();
        }
        assert_eq!(b.doc.revision(), start_revision);
        assert_eq!(b.doc.undo_depth(), start_depth);
        assert_eq!(b.history(b.body), "prism(F2:0..20)");
        assert_ne!(b.doc.revision(), published_revision);
        let dirty = b.doc.is_modified();
        // Restoring the command does not change the already-written file.
        let disk = Document::load_design(&path, MockKernel::default()).unwrap();
        assert_eq!(
            disk.parameters()
                .get(disk.parameters().find("d3").unwrap())
                .unwrap()
                .value(),
            35.0
        );
        b.doc.save_file(&path, FileFormat::Single).unwrap();
        b.doc.mark_saved();
        assert!(!b.doc.is_modified());
        let disk = Document::load_design(&path, MockKernel::default()).unwrap();
        assert_eq!(
            disk.parameters()
                .get(disk.parameters().find("d3").unwrap())
                .unwrap()
                .value(),
            20.0
        );
        if let Some(token) = token.as_deref() {
            b.doc.set_parameter("d3", 40.0).unwrap();
            b.doc.restore_command(token).unwrap();
            assert!(
                !b.doc.is_modified(),
                "repeated restore of the newly saved state must be clean"
            );
            b.doc.discard_command(token).unwrap();
        }
        let _ = std::fs::remove_file(path);
        let _ = std::fs::remove_dir(root);
        println!("frontend={frontend}; earlier state dirty after intermediate save: {dirty}");
        assert!(dirty, "restored clean status even though disk is newer");
    }
}

#[test]
fn fuse720_saved_observation_rollback_recognizes_checkpoint_saved_later() {
    use crate::file::FileFormat;
    for frontend in [false, true] {
        let mut b = block();
        assert!(b.doc.is_modified());
        let root = crate::testing::unique_temp_dir("fuse720-save-observation-checkpoint");
        let path = root.join("design.mitcad");
        let start = (!frontend).then(|| b.doc.command_start());
        let token = frontend.then(|| b.doc.begin_command().unwrap());
        let revision = b.doc.revision();
        b.doc.save_file(&path, FileFormat::Single).unwrap();
        b.doc.mark_saved();
        b.doc.set_parameter("d3", 45.0).unwrap();
        if let Some(token) = token.as_deref() {
            b.doc.restore_command(token).unwrap();
            b.doc.discard_command(token).unwrap();
        } else {
            b.doc.back_to_start(start.unwrap()).unwrap();
        }
        assert_eq!(b.doc.revision(), revision);
        assert_eq!(b.history(b.body), "prism(F2:0..20)");
        let disk = Document::load_design(&path, MockKernel::default()).unwrap();
        assert_eq!(
            disk.parameters()
                .get(disk.parameters().find("d3").unwrap())
                .unwrap()
                .value(),
            20.0
        );
        let _ = std::fs::remove_file(path);
        let _ = std::fs::remove_dir(root);
        assert!(
            !b.doc.is_modified(),
            "checkpoint was actually saved after it was taken"
        );

        // No explicit save during an ordinary command: retain the original
        // saved status, both clean and dirty, as before.
        for initially_clean in [false, true] {
            let mut control = block();
            if initially_clean {
                control.doc.mark_saved();
            }
            let start = control.doc.command_start();
            control.doc.set_parameter("d3", 45.0).unwrap();
            control.doc.back_to_start(start).unwrap();
            assert_eq!(control.doc.is_modified(), !initially_clean);
        }
    }
}

#[test]
fn fuse720_retained_command_token_cannot_target_another_document() {
    // Exercise all three wrong-target paths independently: an unsuccessful
    // abandon must not consume an unrelated retained checkpoint either.
    for action in ["restore", "discard", "abandon"] {
        let mut left = block();
        let mut right = block();
        left.doc.set_parameter("d3", 25.0).unwrap();
        right.doc.set_parameter("d3", 30.0).unwrap();
        left.doc.mark_saved();
        right.doc.mark_saved();
        let left_token = left.doc.begin_command().unwrap();
        let right_token = right.doc.begin_command().unwrap();
        left.doc.set_parameter("d3", 40.0).unwrap();
        right.doc.set_parameter("d3", 45.0).unwrap();
        let revision = right.doc.revision();
        let depth = right.doc.undo_depth();
        let recomputes = right.doc.recomputes;
        let result = match action {
            "restore" => right.doc.restore_command(&left_token),
            "discard" => right.doc.discard_command(&left_token),
            "abandon" => right.doc.abandon_command(&left_token),
            _ => unreachable!(),
        };
        assert!(result.is_err(), "wrong-document {action} was accepted");
        assert_ne!(left_token, right_token);
        assert_eq!(right.doc.revision(), revision);
        assert_eq!(right.doc.undo_depth(), depth);
        assert_eq!(right.doc.recomputes, recomputes);
        assert!(right.doc.is_modified());
        assert_eq!(right.history(right.body), "prism(F2:0..45)");
        right.doc.restore_command(&right_token).unwrap();
        right.doc.discard_command(&right_token).unwrap();
        assert_eq!(right.history(right.body), "prism(F2:0..30)");
        assert!(!right.doc.is_modified());
        left.doc.restore_command(&left_token).unwrap();
        left.doc.discard_command(&left_token).unwrap();
        assert_eq!(left.history(left.body), "prism(F2:0..25)");
    }
}

#[test]
fn fuse720_value_checkpoint_cannot_transplant_another_document() {
    let mut left = block();
    let mut right = block();
    left.doc.set_parameter("d3", 25.0).unwrap();
    right.doc.set_parameter("d3", 35.0).unwrap();
    right.doc.set_parameter("d3", 45.0).unwrap();
    right.doc.undo().unwrap();
    right.doc.mark_saved();
    let legal = right.doc.command_start();
    let foreign = left.doc.command_start();
    let revision = right.doc.revision();
    let depth = right.doc.undo_depth();
    let redo = right.doc.redo_label().map(str::to_owned);
    let recomputes = right.doc.recomputes;
    assert!(right.doc.back_to_start(foreign).is_err());
    assert_eq!(right.doc.revision(), revision);
    assert_eq!(right.doc.undo_depth(), depth);
    assert_eq!(right.doc.redo_label(), redo.as_deref());
    assert_eq!(right.doc.recomputes, recomputes);
    assert!(!right.doc.is_modified());
    assert_eq!(right.history(right.body), "prism(F2:0..35)");
    right.doc.set_parameter("d3", 60.0).unwrap();
    right.doc.back_to_start(legal).unwrap();
    assert_eq!(right.history(right.body), "prism(F2:0..35)");
    assert_eq!(right.doc.redo_label(), redo.as_deref());
    assert!(!right.doc.is_modified());
}

#[test]
fn fuse720_checkpoint_ownership_is_not_shared_with_a_fork() {
    let mut original = block();
    let original_start = original.doc.command_start();
    let original_token = original.doc.begin_command().unwrap();
    let mut fork = original.doc.fork().unwrap();
    let fork_token = fork.begin_command().unwrap();
    let fork_start = fork.command_start();
    fork.set_parameter("d3", 70.0).unwrap();
    let fork_revision = fork.revision();
    assert!(fork.back_to_start(original_start).is_err());
    assert!(fork.restore_command(&original_token).is_err());
    assert!(original.doc.back_to_start(fork_start).is_err());
    assert_eq!(fork.revision(), fork_revision);
    assert_ne!(original_token, fork_token);
    let distance = fork.parameters().find("d3").unwrap();
    assert_eq!(fork.parameters().get(distance).unwrap().value(), 70.0);
    fork.restore_command(&fork_token).unwrap();
    fork.discard_command(&fork_token).unwrap();
    assert_eq!(fork.parameters().get(distance).unwrap().value(), 20.0);
    original.doc.restore_command(&original_token).unwrap();
    original.doc.discard_command(&original_token).unwrap();
    assert_eq!(original.history(original.body), "prism(F2:0..20)");
}
