# Fuse720 first exact integrated Windows build - XeonRig, 2027-01-01

Exact source 155aa8578be95518291ca40cf28f69284ca40fc4; tree 437d27a9634dcf480c1db8329027fc5397c3736f. No production source or user configuration change. Pinned MSVC19.44 Windows SDK 10.0.26100, Rust1.99, Qt6.12, CEF156.0.27, patched OCCT8.0.1, CPU Cycles5.2.0/OIDN2.5.1. Existing pinned shared vcpkg prefix reused after checking all manifest packages/input identities. See associated configure recipe and source/package SHA manifest.

Configure succeeded 268.282s, CMake configure247.6s/generate16.2s, after correcting process-local Rust PATH. Windows release preset (RelWithDebInfo), internal suffix -xeon-qualification, CPU-only rendering, CEF enabled. Native application mitcad target built 2341 numbered Ninja actions, exit0, 7046.403s (117m26s), ten C++ jobs and four Cargo jobs. Rust static FFI cold 85m56s. Native renderer and CEF component linked. Ccache 1915 misses/0 hits, 215 uncacheable calls, 1.9/5GiB at first build completion; 1,483 app C++ objects 7.878GiB at finish, no PCH. Native CLI separate target built 43 actions, 66.678s, warm Rust reused in 2.23s.

## Native runtime

Explicit independent A and B launch environments ran actual source-built app's own offscreen app.default_shortcuts and app.layout_coverage: PASS 4/4; test processes opened actual Qt document/window, command registry and actual ribbon and closed normally. Both profiles 821 placed commands /168 on no toolbar. A actual CREATE buttons sketch.create, solid.extrude, solid.revolve, solid.hole; MODIFY solid.press_pull, solid.fillet, solid.chamfer, solid.shell, solid.knurl. B actual CREATE sketch.create, solid.extrude, solid.sweep, solid.loft, solid.hole; MODIFY solid.press_pull, solid.fillet, solid.chamfer, solid.shell, solid.combine, solid.split_body. The six presentation-only differences are visible in production ribbon diagnostics. Runtime wall21.638s, A first startup15.55s and layout1.76s, warm B1.77s/1.68s. No GL viewport rendered (0 frames; Qt offscreen unsupported QOpenGLWidget), no foreground interaction or user settings, cloud disabled, no MCP or recovery. This is full app process runtime, not physical desktop UI or 3D rendering certification.

Native CLI CTest: cli.f1_hole PASS12.79s (15 timeline features/4 bodies, native blind/through/counterbore/countersink); cli.f2_shell_draft PASS0.52s (6 native bodies, shell semantics); cli.f2_fillet_chamfer PASS3.20s (14 bodies, actual native fillet/chamfer). cli.fillet_counterbore_seam_reported SKIPPED (external reported fixture unavailable), explicitly not a pass. Actual dedicated shared synthetic enclosure/lost-edge workflow still unqualified; existing tests are regression witnesses only. No feature-parity/solver-superiority/merge claim.

Native SHA256:
- mitcad.exe 1057001472 bytes: 426cf2a679d058e192e992c80f0a040ba314a630125580e80c120ba18dcbb4e5
- mitcad-cli.exe 905277952 bytes: 3279f9688c0520903907b722c2ae37534009b6268deaf19620702197b61aa0fe
- mitcad_ffi.lib 2539963930 bytes: 278548c01fe11d1d7b3dce54c5bd4a649177fd6a1aa09d7d1671cd2f31b5fcfd
- mitcad-render.exe: fae739a80c84cbc48c950acac5d727663e220d0a6e1e1dddbd82aedf6ab64ce0
- mitcad-webbrowser.dll: bfab84f0a01f7ed8c3f5ca84575ad2de3d083cba247c82fdd179b547e97d8b48
- build log: 140c2fa76d8553369a8ebecb5265b179fb8a7ab5a963e9c1a28fe55c5fa95a05
- app test log: 15614c54f49460e3c59ee5dce9bdd0bcb6c403e483a5f9423ae810b0bbd9c5a6
- CLI build log: 52e5df2f88589ce75a5ba1bd09d7f877c7ab22dcc017071e6636cc01d908af6c
- CLI two-pass/one-skip log: cd31c50d0a3e540a9ca5e9f4431463ea75d161a39bc85c4dd6c081d51619b14f
- CLI fillet log: af5847302fdbb10ca7b13b3ad41126923c4b3072ca217d3aafc4a0bf7d979ce1

Build completion disk free148.66GiB. One normal performance counter sample during long Rust codegen: available101.75/127.91GiB RAM, commit29.6-29.8/144.91GiB, CPU18.19-23.58%, total disk busy0.07-1.05%, four rustc processes WS10.57GiB. This indicates the observed phase is CPU/codegen-limited rather than storage-saturated. Increase parallel jobs only in a future measured trial; keep persistent cache, no RAM disk or OS changes were performed.

Reproduce from the exact source and pinned completed dependency roots using the associated configure recipe:

    cmake --preset windows-release -DVCPKG_MANIFEST_INSTALL=OFF -DVCPKG_INSTALLED_DIR="<completed render root>/vcpkg_installed" -DMITCAD_CARGO_TARGET_DIR="<persistent cargo target root>" -DMITCAD_BROWSER_COMPONENT=ON -DMITCAD_VERSION_SUFFIX=-xeon-qualification
    cmake --build --preset windows-release --target mitcad --parallel 10
    cmake --build --preset windows-release --target mitcad-cli --parallel 10

For native test launches, use pinned Qt and installed runtime DLLs on local process PATH, set QT_QPA_PLATFORM=offscreen, MITCAD_CLOUD_AVAILABLE=0, MITCAD_START_PAGE=0, MITCAD_RESULT_STORE=off, FUSE720_UI_PROFILE=A then B, and run:
    ctest --test-dir build/windows-release -R "^(app[.]layout_coverage|app[.]default_shortcuts)$" --output-on-failure
    ctest --test-dir build/windows-release -R "^(cli[.]f1_hole|cli[.]f2_shell_draft|cli[.]f2_fillet_chamfer)$" --output-on-failure

Preserve actual source identity and completed cache metadata before warm updating to a later draft. Raw logs stay local; this is a sanitized receipt.
