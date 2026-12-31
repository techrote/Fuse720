# CAD feature parity ledger — seed

Status taxonomy: documented inherited / source-confirmed / rebuilt and validated / partial / missing / unknown / experimental. Each row needs reference capability, owner lane, exact source/command/model boundary, representative input and negative case, actual evidence, blocker, next milestone. Upstream README/user guide establish documented capabilities, not current-head run verification. No unchecked row may be treated as complete. Scope CAD/3D only.

| Area | Inherited documented foundation | Priority gap / candidate | Lane |
|---|---|---|---|
| Sketching | 2D/3D, lines/arcs/ellipses/splines, constraints, dimensions, projection, dragging, DOF | difficult and large systems; branch stability, diagnostics, snapping/constraint UX | Solver / UI |
| Parametric history | timeline, parameters/expressions/configurations, topological naming, cached recompute, undo | multicached transaction-safe recovery, cross-component dependency, persistent refs | Timeline |
| Solid create | extrude/thin, revolve, sweep, loft, hole, thread, patterns, helix, ribs/webs | complex loft/sweep combinations, real robust positive and failure cases | Geometry |
| Solid modify | Press Pull, Move Face, Move/Copy, Align, fillet/chamfer/shell and more | direct without history documented gap; robust hybrid base feature, variable/chain/corner blends, bore/counterbore | Geometry |
| Surface/freeform | surface tab and curve tools | audit continuity, trim/stitch/patch, sculpt/subdivision/native conversion; no unsupported claim | Geometry |
| Mesh | mesh tab, multiple mesh imports/exports | cleanup, plane/analytic recognition, solid conversion, editable coexistence | Geometry |
| Sheet parts | sheet parts tab and rule/export capabilities | true sheet-metal bends/rules/unfold/refold, feature references, level of parity needs audit | Geometry |
| Assembly | components/occurrences, rigid/jointed motion, controls | constrained multi-body assemblies, limits/links, external refs and failure recovery | Solver / Timeline |
| UI A/B | Qt toolbar/browser/timeline/view cube, live cards/search, existing navigation | Fusion-equivalent workflow B, same commands underneath, task equivalence not screenshot-only | UI |
| CAD inspection/drawings | inspection/outputs and drawing annotation/UI | dimension accuracy, sections, measure/interference, associative drawings/BOM | UI / Geometry |
| Import | editable F3D/IPT/FreeCAD history, STEP/IGES/BRep, STL/3MF and others | truthful history/persistent naming, import failure evidence, roundtrips | Timeline / Geometry |
| Offline and 3D-print export | CLI/model API, local document, printer/slicer integration | robust versioning, provenance and real STEP/STL/3MF output | UI / Timeline |
| Out of scope | inherited CAM, CAE, electronics/other functions | preserve existing behavior; do not expand under this epic | All |

Public functional references to use independently: [Fusion Workspaces](https://help.autodesk.com/cloudhelp/ENU/Fusion-GetStarted/files/GS-WORKSPACES.htm), [Modeling modes](https://help.autodesk.com/cloudhelp/ENU/Fusion-Designs/files/ASM-DESIGN-MODELING-MODES.htm), [Sketch constraints](https://help.autodesk.com/cloudhelp/ENU/Fusion-Sketch/files/SKT-CONSTRAINTS.htm), [Assembly constraints](https://help.autodesk.com/cloudhelp/ENU/Fusion-Assemble/files/ASM-CONSTRAIN-COMPONENTS.htm), [Mesh conversion](https://help.autodesk.com/cloudhelp/ENU/Fusion-Mesh/files/MESH-CONVERT-TO-SOLID.htm). Research current official documentation and licensed input examples, not proprietary binaries/code/assets. Identify comparison version/date. Fusion behavior is a target; use independent code and UI artwork, no affiliation, no access-control evasion.

Expand the ledger based on current app command definitions, core/model API, actual kernel/model coverage and focused test receipts. Prioritize features required by genuine model-building sequences; trace gaps and exact ownership.
