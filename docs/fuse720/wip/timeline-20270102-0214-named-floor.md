# 02:14 timeline provenance - successful topology change must not rebind identical sibling

Exact draft #1 f3a336d4e6f520fd024ba3b01e03509ba8935209. Native canonical 31ca05078e53b0c5e843e0405e724351513823bf CLI SHA256 2602461306aeb7367e56b70de91abe69b55dfb1886cf9a579752531225fe69f4, OCCT8.0.1. Connector comparison four commits changes Browser/UI, unrelated Faceted feature and rigid solver only; no timeline/naming/cache/hole/fillet paths changed. Five relevant raw Git blobs independently matched exact live source. XeonRig DESKTOP-PI5APCH. No full build, canonical/owner/GPU actions or shared cache edits.

Distinct from prior enclosure failure: successful upstream edit removes exact downstream named edge, with identical same-diameter neighbor surviving on the same body. Synthetic 60x40x10 plate, two O8 blind holes at (20,20) and (40,20), depth4. Native F5 rounds only left F3 floor-wall junction by 0.5mm. Actual baseline 23599.186875252715 mm3, 11 faces/20 edges. Independent analytic volume: 24000 - 2*pi*4^2*4 plus restored material at concave fillet, pi*integral[4^2-(3.5+sqrt(.25-u^2))^2] du from u0..0.5 = 1.310734912205 mm3. Right floor native E{F4:hole0.tip|F4:hole0.wall}, center(40,20,6), radius4.

Edit F3 blind to through-all succeeds, F4 succeeds, F5 correctly reports named edge E{F3:hole0.tip|F3:hole0.wall} missing, suggestions only not applied. No stale shape or rebind right floor. Broken volume23296.283245595889 mm3 (24000-pi*4^2*14), 9 faces/18 edges. Failed F5 retains original exact edge definition. Actual undo/redo one history entry, all five feature UIDs; forced Recompute All no extra undo. Saved broken reopened in new native process, still failed. Explicit blind restoration recovers original F5 and BRep, undo returns broken, redo and full recompute restore healthy. No defect found, no speculative production code.

Final exact LF registered-harness direct execution exit0, 83 CLI expectations (create5, break36, repair42). Two export-script --check rounds restore identical editable bytes, 14 steps, 5 features, 8 parameters, 1 body, 11 faces; actual external first export SHA256 4116f7638f3302dfb5174a408eac022c1fdc9f99f97ae967ad8a7e4d2001839c. Fresh isolated result store persist-min-ms0:
- healthy cold0 restored/5 evaluated, F5 healthy evaluated
- broken1/4, F2 restored, F3/F4/F5 evaluated; F5 failed
- broken repeat3/2, F2-F4 restored, F5 evaluated/failed; no stale fillet
- repaired4/1, F2-F5 restored, original volume
- healthy repeat4/1, F5 restored/valid
All cached status/volume and required feature-level provenance explicitly checked; actual native persisted store, not merely same-revision cache counter. Private tiny store, no shared cache. Registered CTest source and exact direct Python test execution, no new CMake configure/CI or full-head app qualification, no graphics. Fixture/journal only, root sole FF.
