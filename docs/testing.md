# Testing strategy

## Assignment checklist

| Requirement | How to verify it |
| --- | --- |
| Count each character | Open an English text file and select **Build Tree**. Character Frequency lists every byte, including spaces and line breaks. ASCII characters use one byte each. |
| Construct the tree and assign binary codes | **Huffman Lab → Tree construction** replays the two smallest counts merging. **Codebook** lists the canonical codes whose lengths come from that tree. |
| Write a binary file | **Encode** writes a self-contained [archive](binary-format.md). The test below checks the two actual payload bytes including padding. |
| Restore the original file | **Decompression** needs only the archive. The [English integration test](../tests/integration/EnglishRoundTrip.cmake) invokes a separate decoder process and compares every restored file byte for byte. |
| Send and receive in both directions | The [two-window test](../tests/gui/StationTest.cpp) opens different English files, builds both trees, encodes both files and starts both TCP sends before waiting. Each window saves and checks the other station's original bytes. |

### Check the binary representation by hand

For `BANANA` with no trailing newline, A occurs three times, B once and N twice. Merge B and N to get 3, then combine that subtree with A to get 6. The canonical codes are A = `0`, B = `10` and N = `11`.

The six codes `10 0 11 0 11 0` give nine bits. The first eight form `10011011`. The ninth bit and seven zero padding bits form `00000000`. The [file test](../tests/format/FileCompressorTests.cpp) checks the payload bytes `9B 00` after the header, removes its temporary source and restores the six original bytes from the archive.

### Demonstrate full duplex

Follow the [two-station setup](../README.md#connect-two-stations). Encode [the letter](../examples/input/station-letter.txt) at A and [the chapter](../examples/input/alice-chapter-1.txt) at B. Send both archives, then save each incoming decoded payload to a fresh folder. A should recover 11,778 bytes and B should recover 1,372 bytes. Each window should show one verified send and one verified receipt.

The [transport test](../tests/networking/DuplexTest.cpp) holds back both acknowledgments until both payloads have arrived. It exercises simultaneous delivery over real TCP sockets on loopback, including encrypted transfers on Windows. The two stations can run on one computer for this demonstration.

## Automated suites

The [CI workflow](../.github/workflows/ci.yml) builds the Qt-free codec and CLI on Linux and the full Qt station on Windows. Timing results are informational. Round-trip mismatches fail the job. The Windows job packages the tested build, and a version tag can stage a draft release after both test jobs pass.

Huffman Lab tests check the real queue order, including ties and all 256 byte values, compare the editable decoder with the core on packed inputs, and exercise pause, replay, Unicode highlighting, invalid edits and reset. The [demo](media/entrelis-demo.mp4) uses the same controls and the bundled examples.

| Suite | Coverage |
| --- | --- |
| `unit` | Frequency counts, deterministic lengths, canonical tables, bit boundaries, and statistics |
| `integration` | The CLI restores every English sample byte for byte, reproduces the bundled archive and results table exactly, and reads a version 1 archive |
| `networking` | Simultaneous plain and encrypted transfers, acknowledgments, mismatched passwords, replayed or forged data, and oversized frame rejection |
| `format` | Golden `.huf` fixtures for both versions, malformed headers, unsafe filenames, invalid lengths or padding, and CRC mismatches |
| `gui` | Navigation, keyboard access, loading states, progress, and error handling |

Include empty input, one repeated symbol, all 256 byte values, and reproducible binary fixtures. Use isolated temporary directories and deterministic simulations; ordinary tests should not depend on external network access or user files.

GoogleTest covers the core and file format and registers individual cases with CTest. CMake uses FetchContent when `BUILD_TESTING` is enabled; the first configure may need network access to obtain GoogleTest, but the tests run locally. The core tests check byte-exact round trips, deterministic construction, 255-bit codewords, malformed inputs, and reproducible random data up to 1 MiB. Format tests use independent header and CRC fixtures, round-trip reproducible files over 2 MiB, and check that failed decoding leaves no output. Use `ENTRELIS_BUILD_GUI=OFF` to run the core, format and CLI integration tests without Qt.

The shell uses Qt Test to verify nine views, log visibility, persisted preferences, tree selection and filters across theme changes, archive reopening, exact payload bits and local binary recovery. A TCP round trip between two stations checks the received archive and verified transfer counters. The receiver binds an ephemeral loopback port. A malformed archive is rejected both when opened locally and when received over TCP. The workflow uses Qt's non-native dialogs for automation. Run `ctest --preset windows-x64-dev` from a Windows desktop session with the Qt kit's `bin` directory on `PATH`.

Direct decompression tests open the bundled English archive in a fresh station, start on the Decompression page and recover an empty file after canceling a save. The binary fixture repeats all 256 byte values 300 times. Both save actions must reproduce all 76,800 bytes, including data beyond the 4 KiB preview. Tests check CRC failure, both choices in the replacement prompt, archive and code table replacement, protection of the active archive, and binary exports from Playground and both receiving stations.

On Windows, building `entrelis_shell_tests` also copies the matching offscreen plugin beside the test executable when the shared Qt kit provides it. Set `QT_QPA_PLATFORM=offscreen` in the test process to reproduce headless behavior without configuring a separate plugin path. The shell test writes Qt Test assertions to standard output so CTest can include them in failure logs. Use the Windows platform for screenshot capture and desktop layout checks.

Settings tests reopen a station to verify the startup page, folder suggestions, automatic analysis, optional peer memory and shortcut bindings. They check duplicate shortcuts, cancellation and restoration of defaults with a live loopback listener and an open sample.

The layout tests drag horizontal and vertical dividers, move them by keyboard, check paired table alignment, resize a code column and verify sorting. They reopen a station with saved sizes, hide and reopen the log, and confirm that resetting the layout preserves a verified archive and an unsent message. The screenshot run also captures a resized Studio and Network Center when the layout tests run with `ENTRELIS_SCREENSHOTS` set.

The menu tests use both themes. They check popup colors, row visibility, mouse selection, Enter and Escape, the active page checkmark and custom shortcuts. They open About and Walkthrough from the station menu, test navigation and dismissal, and jump to Decompression with the sample intact. To capture these views, set `ENTRELIS_SCREENSHOTS` to an existing directory and run `entrelis_shell_tests selectsAndCancelsSettingsChoices stationMenuTracksPageAndShortcutChanges opensStationMenuAndFollowsWalkthrough` on Windows.

The duplex suite runs with and without a password. It waits for both directions to deliver a frame before acknowledging either. One payload contains every byte value repeated across multiple socket buffers. The opposite payload is the station sample. Both are verified against the originals. Other cases use raw sockets to act as an eavesdropper: the captured bytes must not reveal the archive, a forged confirmation must fail, and replaying the capture to a real station must be refused.

The message test connects two stations, sends in both directions at once and checks both conversations. It then uses different passwords, confirms that the unsent text is kept, and sends it again after the passwords match.

The theme test switches from light to dark and back, checking code colors, tree fills and branch digits. For visual inspection, set `ENTRELIS_SCREENSHOTS` to an existing output directory and run `entrelis_shell_tests renderStudio` with the Windows Qt platform. The test captures both themes, compact layouts, secondary pages, an empty studio and the open activity log. It checks that the light theme shows the last sample row of both tables at 1040 × 690. Test preferences are isolated in temporary storage.

The Lab test `animatesMergesAndTracesIndividualBits` checks intermediate merge frames, pause and resume, changing speed during a merge, theme changes mid-trace, whitespace in edited bits, scrubbing, and playback of a single byte. Set `ENTRELIS_SCREENSHOTS` to an existing folder to capture both branch directions and the formation of a parent.

Format tests also verify compression reports against known frequencies, tree relationships, canonical codes, and bytes from the published archive. A publication-race fixture verifies that the final stage fails, temporary output is cleaned up, and an existing archive is preserved.

## Refresh the screenshots and demo

Use the Windows desktop build with Qt Test, a display at 100% scale and PowerShell 7. The optional video step needs FFmpeg with libass and libx264. Run from the repository root. Use a temporary folder with a neutral name if you plan to publish the captures, since file dialogs show the path.

```powershell
$capture = (New-Item -ItemType Directory -Force out/showcase).FullName
$env:ENTRELIS_SCREENSHOTS = (New-Item -ItemType Directory -Force "$capture/screens").FullName
$env:ENTRELIS_DEMO = (New-Item -ItemType Directory -Force "$capture/frames").FullName
$env:QT_QPA_PLATFORM = 'windows'
$tests = '.\out\build\windows-x64-dev\entrelis_shell_tests.exe'
& $tests renderStudio resizesStudioAndRestoresOnlyTheLayout renderDemo
if ($LASTEXITCODE) { throw 'Capture failed.' }
$script = (Resolve-Path docs/media/BuildDemo.ps1).Path
Push-Location $capture
try { & $script } finally { Pop-Location }
```

`renderDemo` samples the Qt animations at 25 frames per second. It opens the example letter, encodes an 830-byte archive and compares the restored binary copy with the original. `renderStudio` captures both themes and sends a real archive over loopback. Review the files under `out/showcase` before copying any media into `docs`. The script leaves the checked-in files alone.
