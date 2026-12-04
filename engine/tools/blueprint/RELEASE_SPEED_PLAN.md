# Release workflow critical path

## Changes
- Branch validation fans out into native verification and platform packaging; publication joins both.
- Linux core workspace compiles once, runs the original demo startup, runtime/document/debugger tests and reference audit, and uploads a small archive containing the two native executables, source/media revision manifest and binary hashes.
- Three independent GUI shards download the exact same archive, restore executable mode via tar, check revisions/hashes and copy the pinned shared media using the same CMake copy behavior as the original build. Interaction (including lease), orbit/timeline and timed/curve tests retain every original command and evidence upload. No GPU or test coverage is intentionally removed.
- Compiler cache and existing release validation, platform selection, Defender checks and checksum publication remain unchanged.

## Timing and trade-offs
Previous workspace allowed 40 minutes before packaging could begin. New critical path is approximately validation + max(native core and its longest GUI shard, platform packaging) + publish, rather than validation + all native work + all packaging + publish. Aim for materially below an hour on available hosted runners; measure actual cold/warm timings on the next candidate. No guaranteed duration; parallel jobs may wait in queues. Extra runner startup, media checkout and artifact transfer can increase aggregate runner minutes, and full-platform packaging can start before an unavailable macOS runner is detected.

## Verify before promoting
- Exact same source commit across both reusable workflows and all three shards; binary/media hash check succeeds.
- Every former workspace test and evidence artifact is represented; failed GUI shard, failed package or checksum prevents publishing.
- Verify Windows-only and full matrix selection independently; no automatic release triggered here.
- Compare job start/end times, artifact transfer duration, compilation and test time; consider cache expansion or further splitting only with measurements.

Beta 8.95 remains untouched.
