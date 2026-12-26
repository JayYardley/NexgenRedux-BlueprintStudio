# Studio development and release workflow

## Quick (automatic)
Every push to a numbered `blueprint/beta-*-development` branch starts the Quick workflow. It checks source/dependency policy, generated catalogue and legacy fixtures, deployment validation and strict native document regressions without sanitizers. Translation units are cached independently. Superseded runs on the same branch are cancelled.

## Development (automatic for native/source changes)
Windows x64 only, independent of the Quick job. Native/source or media changes trigger the Development workflow, using MSVC /W4 /WX with Ninja and sccache, focused native regressions and a headless startup. Downloads contain the two executables and exact commit/media IDs, not a release or full package. Overlay both executables on a backup of an installation with matching media; if media differs, use the local build or full package. Old runs are cancelled. First builds and cache misses can be much slower than warm runs. New workflow manual dispatch is available after the workflow files are present on the default branch.

## Release (explicit numbered beta branch)
Push a numbered release branch such as `blueprint/beta-8.6` only when ready to publish. No `-development` suffix. The existing publication gate requires full Native Blueprint verification and all Engine platform packages before publication from that exact revision. Full Linux sanitizer, desktop GUI, reference demos, Windows, macOS, console packages and checksums remain. The native verification jobs now start independently; release runs are not cancelled by development pushes. Linux native verification uses compiler caching. The release packaging generators and paths remain unchanged. Manual full Native Blueprint verification remains possible without publication.

## Local Windows incremental build
Install Visual Studio/Build Tools with Desktop development with C++ and CMake; install Git and clone the repository, including submodules. Open PowerShell or CMD in the repository root, run `"Build Studio.bat"` (PowerShell: `& '.\Build Studio.bat'`). Use `--run` to launch the successful build, or `--configure` to force CMake reconfiguration. The persistent `build-studio-local` directory retains objects, so unchanged sources are not rebuilt. The initial compile is still a full build. Shut down Studio before rebuilding to avoid locked EXEs. This does not deploy a release or change your project files.

### Apple Silicon runner availability
The desktop and Cook ARM64 packaging jobs use explicit supported macOS 15 and macOS 26 ARM64 runner images, respectively; both verify the native architecture. This avoids relying exclusively on the `macos-latest` queue, which repeatedly cancelled packages before assignment in Beta 8.7. The native verification job still uses `macos-latest`. All platform artifacts remain mandatory. For runner-only failures, prefer re-running failed jobs on the same commit to preserve successful jobs; if provisioning repeatedly fails, review runner availability before changing source or rebuilding.

### Consolidated Apple Silicon release job
Numbered beta releases acquire one native Apple Silicon runner (`macos-latest`) for full desktop build/tests/package, native process contention and crash-release verification, then Cook build/tests/package using the same checkout/build. Both ARM64 artifacts and native lease evidence retain their established names. The standalone native verification workflow still tests Apple Silicon separately. This replaces the unsuccessful separate pinned-image approach, without reducing release coverage or bypassing publication requirements.

### Prioritize Apple Silicon release provisioning
If the consolidated engine ARM64 job is not assigned, the numbered beta uses the previously successful `Native Studio (macos-arm64)` verification runner for both Apple Silicon packages. Native verification must finish before the remaining package matrix starts. Standalone native and engine workflows preserve their platform coverage. This deliberately trades some parallelism for avoiding repeated unnecessary rebuilds during runner outages; exact-commit package and checksum requirements are unchanged.

### Cache outage fallback
Linux native release verification probes sccache before configuring and retries the same targets directly if a cache infrastructure error interrupts compilation. Compiler flags, sanitizer modes and release gates remain intact. Cold builds have additional time budget; dependent GUI tests do not run against nonexistent binaries. A real compiler or test failure still blocks publication.

### Non-publishing release candidate verification
Push an exact development revision to a branch named `blueprint/beta-8.9-candidate` (or another `blueprint/beta-*-candidate`) to run the full Native Blueprint workflow without triggering numbered release publication. Confirm the commit and successful required jobs before creating the numbered branch. The numbered release still independently enforces all native and platform-package gates. Use [Beta 8.9 interactive acceptance](docs/project/BETA_8_9_ACCEPTANCE.md) to record manual results separately; never treat CI as hardware acceptance.

### Superseded upstream integration runs
New pushes to an integration branch cancel its older upstream-sync run, so corrected candidates do not wait behind obsolete builds. Standalone Native Blueprint and numbered release verification retain their existing cancellation policy and test coverage. Catalogue refresh uses non-forced pushes; promotion still requires exact-revision verification.

### Optional Xbox emulator visual evidence

See [XEMU_EVIDENCE.md](docs/project/XEMU_EVIDENCE.md). Keep this isolated from Quick/Windows development and release publication; it consumes an existing Xbox package on a separately configured trusted runner. Capture failures and suspected visual anomalies retain diagnostic evidence. No physical Xbox or guest boot acceptance is inferred. The normal workflow cadence is unchanged.

The recommended test disk is the [Copyright-Free Xbox HDD Image](https://github.com/xemu-project/xemu-hdd-image/releases), credited to the xemu project, Matt Borgerson (mborgerson) and contributors. The operator supplies MCPX/BIOS separately; keep all emulator inputs outside repository artifacts.


### In-Studio update checks
Help > Check for updates and the Project Library button query the fork's published beta releases asynchronously. The packaged Studio beta identity comes from the numbered CI branch, separately from Redux's VERSION; local builds without that identity are reported as unversioned. Choose the latest compatible desktop package numerically (Windows-only releases do not supersede macOS/Linux packages). Cancel via the same button; a 25-second UI deadline releases a stalled request. Confirm the official archive download, save projects and close both Studio and Redux before manual replacement; preserve project/media backups and check SHA256SUMS.txt on the release page. This stage does not silently install, restart or overwrite any files. Full release gates are unchanged.

### Optional trusted Windows runner for manual Development verification

The Development workflow supports an explicit `runner_target` choice: `github-hosted` (default) or `local-windows`. The local option uses `[self-hosted, Windows, X64, redux]` only for direct manual dispatch in the owning repository. Install Visual Studio C++ tools, Git, CMake, Ninja and PowerShell 7 on the machine; register the runner with the repository and the `redux` label. Use an isolated disposable runner or restrict runner access to trusted code; do not expose a persistent personal workstation to untrusted public-repository workflows. Do not select the local option until a compatible runner is registered and online. Local compiler caching does not use the GitHub Actions cache service and cold builds have a 45-minute budget. Automatic pushes, reusable integration calls and all release verification retain their existing hosted runners and gates. CTest reference-audit reporting only runs after the regression step actually executes, so failed configuration or compilation is not obscured by a missing test log. No local runner availability or native acceptance is implied by this configuration.

### Beta 9 macOS provisioning exception

User authorized omitting macOS from Beta 9 after repeated hosted runner cancellations (final candidate 39d3097, Native 48296454346: all seven non-Mac jobs passed, macOS retry 148313059368 cancelled; Quick 48296448667 passed). Scope exception to exact Beta 9 release and its candidate branch. Skip both macOS runtime and Cook architectures; retain Windows x64/ARM64, Linux x64 desktop, Xbox ZIP/XISO, UWP x64, four Windows/Linux Cook builds and VS Code (11 assets plus checksums). Native Windows and Linux document/sanitizer/workspace/GUI gates, all remaining engine builds/tests, README protection, archive checks and immutable tag gates remain mandatory. Source/platform code unchanged; future releases default to full coverage. Exact release CI and physical hardware/manual acceptance not yet confirmed.
