# Xbox emulator visual evidence

The optional Linux runner uses the actual xemu NV2A renderer on an isolated Xvfb display, not `-display none` or a desktop screen scrape. It drives the native F12 screenshot shortcut, records frame dimensions, hashes, RGB means, near-black/flat/unchanged-frame heuristics, an emulator log and a JSON report. These are diagnostic signals, not proof of a successful title boot or physical hardware parity. No proprietary firmware is included or downloaded.

## One-time setup

Install a tested xemu binary (on PATH), Python 3.11+, Pillow, Xvfb/xauth and xdotool. Provision an independently licensed MCPX boot ROM, BIOS, EEPROM and dedicated test HDD image in a private directory as `mcpx.bin`, `bios.bin`, `eeprom.bin`, `hdd.qcow2`. Use a disposable HDD template, not a personal dashboard or save disk. The recommended [Copyright-Free Xbox HDD Image](https://github.com/xemu-project/xemu-hdd-image/releases) is provided by the xemu project, Matt Borgerson (mborgerson) and contributors ([source and build instructions](https://github.com/xemu-project/xemu-hdd-image)). Extract the QCOW2 disk and place it in the private runner directory as `hdd.qcow2`. This public image does not include the required BIOS or MCPX ROM; those must still be supplied separately by the operator. No automatic download or redistribution is performed. The harness creates a private config and EEPROM copy and passes xemu's documented `-snapshot` flag for HDD writes. Networking is disabled. Do not put firmware, HDDs or secrets in Git or artifacts. The OpenGL default must work on the private X server; actual GPU/driver compatibility requires a real run.

Local use:

```sh
python3 engine/tools/blueprint/xemu_evidence.py --iso /path/to/showcase.iso --firmware /private/xemu --output /tmp/new-evidence
```

Output must be a new directory. Default checkpoints are at approximately 25, 40 and 50 seconds after the window appears. Optional `--plan` JSON is an array of unique checkpoint names, waits (seconds after keys), and optional keyboard keys. Example: `[{"name":"menu","wait":25},{"name":"after_input","keys":["Return","a"],"wait":10}]`. Keyboard-to-controller mapping is xemu-version/config dependent; these are not verified gamepad inputs. For controlled game checkpoints validate the plan on the target first. `--ram 128` and `--renderer VULKAN` are explicit alternatives; 64 MiB OpenGL is the default. The runner does not switch guest resolution simply by changing the window.

## GitHub Actions

Use a dedicated trusted Linux x64 self-hosted runner with label `redux-xemu`, its own firmware directory set as environment variable `XEMU_FIRMWARE_DIR`, and repository variable `XEMU_RUNNER_ENABLED=true` only after setup. Avoid running untrusted branches or PRs on that runner. Dispatch **Blueprint Studio Xbox visual evidence** with the successful Engine run ID containing the `Nexgen-xbox-og` artifact. It downloads that exact package, checks the originating revision, collects diagnostic artifacts even when capture/heuristics fail, and removes the package afterward. This workflow is opt-in, independent of normal Quick/Windows/release gates; GitHub requires workflow_dispatch definitions on the default branch before they can be dispatched normally. No runner is provisioned by this change.

## Interpretation and outstanding work

A nonblack changing screenshot may still be a BIOS animation or dashboard. The report deliberately leaves `guest_boot_verified` and `hardware_verified` false. A black, flat or unchanged screen is flagged for review, not silently accepted. Capture failures include missing native screenshots or early emulator exit. The report contains exact ISO and emulator hashes. Logs may contain local paths; review before sharing externally. Only owned/authorized Redux images should be used for repository artifacts.

Next: verified game checkpoint/boot marker, repeatable controller injection, baseline visual comparisons, automatic run after eligible Xbox package creation, and native guest-renderer RenderDoc captures (use the xemu build's guest capture shortcut, not RenderDoc's host F12) with texture/render-target inventory. Validate guest draw calls before treating a capture as texture evidence. Current harness does **not** extract textures or claim guest render-target capture.

References: https://xemu.app/docs/cli/ and https://xemu.app/docs/dev/debug/graphics/ .

### Baselines and GPU inventory

Supply `--baseline /private/reviewed/report.json` to compare checkpoint dimensions and exact RGB pixel hashes with a previously reviewed successful run on the same emulator binary, renderer and RAM configuration. Changes, missing or extra checkpoints are reported rather than treated as boot failure; different revisions and ISOs are allowed. An exact match alone never sets guest_boot_verified. The private runner may set XEMU_PLAN_PATH and XEMU_BASELINE_PATH to operator-reviewed local files.

For offline GPU evidence, launch a RenderDoc-enabled xemu using RenderDoc, capture a guest frame using the shortcut documented for that xemu build (commonly F10; see https://github.com/abaire/nxdk_pgraph_tests/wiki/xemu-debugging-with-RenderDoc), then save the capture as a local .rdc. Run:

```sh
python3 engine/tools/blueprint/xemu_renderdoc_inventory.py /private/frame.rdc --output /private/inventory.json
```

Use a Python environment with compatible RenderDoc bindings and replay drivers. The tool records the capture hash, NV097 action marker count, texture sizes/formats/creation flags and aggregated usage, including render-target usages where exposed. An unmarked host/UI capture is flagged for review, not accepted as guest evidence. Marker presence is not proof of title boot or correctness. No automatic RDC acquisition, texture export, or hardware acceptance is asserted; real replay and guest capture must still be validated on the configured runner. Keep captures private unless authorized.
