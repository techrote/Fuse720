# Browser selection sets: preserve different placed occurrences (2027-01-01 20:48 lane)

Exact live #1 37674ddd7dadb8325b669aa3216861903c97f8c2. Browser row normalization removes a feature's generated body rows when the feature is selected as well: this preserves a single feature member rather than duplicate geometry selection. But the old suppression compares only the feature UID. Reused component definitions share that UID in different placed occurrences. Selecting a feature in O1/O4 and its independently selected body in O2/O4 (or root) incorrectly drops the second member, including when dragging into an existing selection set.

Use the pair of feature UID and exact occurrence path as the suppression key. This retains unrelated placements, root/selected occurrence distinctions, order, existing exact member deduplication and same-occurrence feature/body collapse. No model/timeline/solver/geometry changes or persisted-format changes. The existing selection set API already writes occurrence paths for members.

Native Windows XeonRig Qt6.12/MSVC14.44, isolated two-job CMake/Ninja test executable using actual production SelectionSets.cpp and registered new app.unit test. All 26 local source/header dependencies were checked against exact GitHub blobs at base; retained OpenCASCADE headers used read-only. Baseline compiled and ran, 3 of 7 checks pass / 4 fail (different nested placement, root+unrelated output, root-vs-placed, drag-into-set); exit1. SHA256 aea70206f2e3756b97a195c930e904c8ba7aa8484b0e2c6a65637d28c98f7d68.

Final candidate compiled and passed all 7 checks, exit0; exact LF test rerun (only normalized final newline from baseline fixture). SHA256 281585a3b7d01cc79ecb11f8008572433aa53c05c9a0bc10f2487ed66b5df629. New test registration uses the existing app.unit CMake glob, production SelectionSets.cpp already registered by browser_selection_sets.cmake. The optional Qt Vulkan header warning is not relevant to this CPU Qt Core/Widgets fixture.

Scope: actual production command-member construction, not full BrowserPanel, full app, interactive viewport or native geometry validation. No shared build/cache changes, no GPU/foreground, no app launch or merge.
