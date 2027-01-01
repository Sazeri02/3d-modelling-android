# Release checklist

The release output here is unsigned. Keep signing material external. A green build alone does not authorize publication.

## 1. Qualify one commit

1. Record the Git commit, version name and version code, branch, tool versions and intended channel. Check the current Play target policy and reserve a code above the highest uploaded version. Never reuse an uploaded code.
2. Run the four gates in the [README](../README.md). Require the two host jobs and Android job in repository rules before merging. Review lint, sanitizer output, rejected modeling cases, release metadata, all template validation messages and both cold-start captures. Retain the exact test files and steps for every new failure.
3. Compare the output of `./gradlew releaseInventory` with [the checked inventory](release-dependencies.tsv). Investigate every changed version and hash. Review the transitive license terms, retained notices, NDK runtime, and the version and hash recorded in the Manifold source directory. Confirm rights to the app, assets and product name with the owner. A dependency inventory grants no distribution rights.
4. The release APK must have its debug flag clear. Verify 16 KB ZIP alignment and every native LOAD segment in both the APK and AAB. Keep the native debug archive for **both** ABIs. Run the validator and loader on the artifacts from the same build.

The Android gate writes `app/build/reports/runtime.cdx.json` and `app/build/reports/unsigned-build.json`. Archive both with the unsigned binaries. The inventory lists resolved JVM artifacts plus native inputs. Compare its entries with notices and review licenses separately. The build record binds the unsigned outputs to SHA-256 hashes and per-ABI ELF build IDs. Signing changes package hashes, so record new hashes for the signed files as well. The negative checks in `tools/test_release_manifest.py` reject swapped architectures and a bundle from a different build.

### Check the release inputs

The Linux release check compares every packaged native library in both archives. The engine must match its symbols. The AndroidX graphics binaries and stripped NDK C++ runtimes must match [the recorded inputs](release-provenance.json) for their own ABI. New native files, duplicate library entries, bundled font files and notice changes require review. The inventory records Maven license declarations, including the inherited ListenableFuture declaration, and the LLVM exception for libc++. Review actual distribution terms separately. No app license is inferred from dependencies.

To refresh after an intentional dependency change, review the Gradle inventory and obtain the Manifold source archive identified in its [source record](../engine/third_party/manifold/README.md). Use the same Linux NDK and Gradle cache as the build. Keep the original record for comparison.

```sh
python3 tools/release_provenance.py /path/to/manifold.tar.gz > app/build/reports/proposed-inputs.json
diff -u docs/release-provenance.json app/build/reports/proposed-inputs.json
```

The generator verifies the upstream archive digest, compares each vendored source file with the archive, checks the Maven artifacts and POMs, and derives the shipping library hashes from the AAR and NDK. It checks the packaged source notices against Manifold and the LLVM toolchain. Review changed declarations, archive contents and any new attribution requirements before replacing the record. A new license or inherited POM needs explicit handling in the generator. Keep the accepted record with the build inventory. The ordinary release check uses this record offline.

### Rehearse the optimized install

After the Android build, run `ANDROID_SERIAL=emulator-5554 bash tools/device_gate.sh --with-release` on a fresh disposable emulator. GitHub runs this on API 28 and on API 35 with 16 KB pages. The script signs temporary copies of the debug APK, its test runner and the unsigned release APK with one disposable identity. It checks every named instrumented test against the Kotlin sources and checks cold start and restart in both builds. It installs the optimized APK over the debug app and verifies the installed file hash and package flags. The runner exercises the 2.0 migration fixture in both builds. Inspect the release results under `app/build/reports/device/release` and `device-api28/release` in the GitHub artifact.

The device gate requires Android to report a successful launch and the app's own Select control to appear in the UI tree. The main process ID must stay the same through the screenshot and change after the forced restart. Check the launch timings and process IDs in each build's `*-start.txt` and `*-process.txt` files.

On a fresh API 30 or newer emulator, `--with-release` also captures Android exit history after each suite and each launch. A recorded Java crash, native crash, ANR or initialization failure in ThumbMesh or its child processes fails the run. Inspect `suite-exits.txt`, `cold-exits.txt` and `reopened-exits.txt` even if a later launch succeeded. Force-stops and package replacements are expected. History can be delayed or evicted and the package update can remove older entries. This check cannot measure fleet rates or detect every hang. Debug-only runs skip history to avoid attributing previous sessions to this test.

For each build the graphics test exports four generated GLB templates in two separate GL contexts. Each pass uses new files. The two passes must agree byte for byte. The runner returns only these small fixtures to the host when the device gate requests them. Debug and optimized files must also match each other. Inspect both sets alongside the test logs. Missing or duplicate results fail the run even if a previous test left files in the reports directory.

The Khronos validator must report zero errors and warnings. A separate [fixture check](../tools/device_exports.py) matches the generator label to the packaged version, counts triangles and measures the world bounds of referenced vertices from the binary data. The tolerance is 0.01 mm per axis. A 1 mm displacement can pass format validation and still fail the bounds check. These four models use packed positions, identity rotation and unit scale. Review any intentional changes to topology, placement, units, layout or materials before updating expected values. This test does not certify arbitrary models.

Discard the emulator after the run. The test key is deleted at exit and cannot sign later updates. Omit `--with-release` for a debug-only run on a development emulator. A same-code update checks release behavior. The previous-version upgrade and Play delivery checks below still apply.

### Release bytecode

The release build uses R8 to remove unused generated Material icons. Name obfuscation and method optimization remain off. Keep the JNI and DTO rules even if the general keep rule changes. The dependency inventory still lists the icon library because it is a build input.

The Android gate compares each DEX file in the APK and bundle byte for byte. It checks the public native methods of `NativeEngine` against the Kotlin declarations. Archive the matching R8 reports from `app/build/outputs/mapping/release/` with the build. Investigate any app code in `usage.txt` or changed bridge names before release.

Use the candidate AAB for delivery checks. Generate APKs for the intended device or use the internal testing track. Record which language, density and ABI splits actually installed. Check the non-debuggable package, native loading, model opening, editor controls and a process restart. Test switching languages on a device that initially received only one language. Preserve the original projects and compare the exported files after an update. Local emulator certificates are suitable only for isolated tests.

## 2. Verify upgrades and devices

Work on copies. Keep an untouched, readable original and record the baseline object counts, bounding boxes, materials and undo cursor. Include a legacy project with a sidecar, a stale sidecar, a truncated document, a long Unicode title, multiple equal titles and a large stack. Test a clean install and an in-place upgrade with the same application ID and signing lineage. Reopen, edit, undo, redo, save, restart, export and restore a portable backup. Do not use uninstall to simulate an upgrade.

For a 2.0 Array project with valid history, verify that Undo changes 36 triangles to 12. Save twice, then restore the previous generation as a copy. It should contain 36 triangles, undo to 12 and redo to 36. The edited project should still open at 12 with Redo available. Save after Redo and restore again. This second copy should open at 12 and redo to 36, even if the old history file is still present.

| Environment | Required observations |
| --- | --- |
| Android 8 / API 26 and API 28 | Launch, create, import companions, GL context recreation, save and share. |
| API 35 and API 36 | Edge-to-edge insets, gesture Back, storage providers, backgrounding, large screens and split window. |
| Physical arm64 devices with 4 KB and 16 KB pages | Record `adb shell getconf PAGE_SIZE`, GPU, RAM and build. Test Play-generated splits, shader compilation, cold start, sustained editing, heat, peak memory, GLB load and STL scale. |
| Accessibility and input | Check TalkBack and switch access, keyboard traversal, stylus precision, mouse wheel, comma decimals, RTL, 1.5× and 2× fonts and short landscape windows. |
| Failure recovery | Interrupt a write at temporary write, sync, rename and directory sync. Simulate low storage, provider cancellation, process kill during preview and a failed cold load. An earlier committed version or the new one must reopen. Never silently replace a failed file. |

Record cold and warm pick timings separately. Trace previews and saves on representative low- and high-memory hardware. Compare the same assets, devices and build type. Keep blocked operations visible and check that a failed operation leaves the previous document editable. Validate exports with an independent reader, a slicer for STL and the intended target engine for GLB.

### Diagnostics and rollout evidence

In the editor, choose **File and viewport → Diagnostic report**. Read the preview, save to a test document and verify that it contains exactly the reviewed text. Check cancellation and failed writes. Use a separate report after a controlled failed save, load or export. The counters restart with the app process and include refused requests and skipped duplicate saves. Do not infer fleet reliability, file quality or crash rates from this report.

Before expanding a cohort, record its build IDs, device coverage, observation window and the owner reviewing Android vitals. Compare crash and ANR rates to the last stable cohort. Investigate new clusters and hold expansion for reproducible regressions. Reopen every saved calibration document and validate exported assets independently. Stop expansion on confirmed lost edits, unreadable saves or failed export validation. Record the incident, affected build and recovery outcome in the release log.

## 3. Sign and stage

* Archive the commit, dependency inventory, QA records, APK, AAB and `app/build/outputs/native-debug-symbols/release/native-debug-symbols.zip` under the immutable version code. Record their SHA-256 hashes. Keep a durable copy outside expiring CI storage.
* Use the owner's established upload signing workflow or isolated signing service. Sign the bundle with the upload key. Verify using `jarsigner -verify -verbose -certs` and compare the certificate to the approved upload identity. Use `apksigner verify --verbose --print-certs` for a signed APK. Confirm bundle validation and Play App Signing settings before internal testing.
* Verify the store listing, privacy disclosures, Data safety form and support contact. Upload native symbols and confirm that a controlled test stack resolves to source. Check for missing symbols in Android vitals.
* Start on an internal track, then use a small production cohort with an owner monitoring crashes, ANRs, save recovery reports, GPU failures and export regressions. Increase exposure only after reviewing each cohort. Keep prior binaries, symbols and compatibility fixtures.

## 4. Stop and recover

Halt rollout immediately for confirmed document loss, an unreadable upgrade, a reproducible launch failure on supported hardware or a serious regression in crash or ANR rates. Preserve originals. Advise affected users to keep app data, back up readable projects and restore to a separate copy. Collect build, device, page size, free space, exact steps and an optional sanitized sample with consent. Do not request keys or private project data by default.

To investigate native failures, match the binary build ID and ABI to the archived symbols. Use NDK symbolization tools with that exact build. Reproduce on a disposable installation before changing production data. Publish a higher-code corrective build that reads every format already shipped. An older reader can fail on upgraded files. Rerun migration, save and restore tests against the affected version before resuming rollout.
