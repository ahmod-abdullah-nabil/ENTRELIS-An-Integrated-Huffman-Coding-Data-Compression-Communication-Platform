# Testing strategy

The [CI workflow](../.github/workflows/ci.yml) builds the Qt-free codec and CLI on Linux and the full Qt station on Windows. Timing results are informational. Round-trip mismatches fail the job. The Windows job packages the tested build, and a version tag can stage a draft release after both test jobs pass.

Huffman Lab tests check the real queue order, including ties and all 256 byte values, compare the editable decoder with the core on packed inputs, and exercise pause, replay, Unicode highlighting, invalid edits and reset. Set `ENTRELIS_DEMO` to an existing capture directory and run `entrelis_shell_tests renderDemo` on Windows to record the UI frames used by the [demo](media/entrelis-demo.mp4). The test uses isolated preferences and bundled examples.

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

Direct decompression tests open the bundled English archive in a fresh station, start on the Decompression page, drop an archive containing all 256 byte values, and recover an empty file after canceling a save. They check the text and hex previews, byte-for-byte output, CRC failure, preservation of an existing destination and retention of a verified selection after a failed replacement.

Settings tests reopen a station to verify the startup page, folder suggestions, automatic analysis, optional peer memory and shortcut bindings. They check duplicate shortcuts, cancellation and restoration of defaults with a live loopback listener and an open sample.

The layout tests drag horizontal and vertical dividers, move them by keyboard, check paired table alignment, resize a code column and verify sorting. They reopen a station with saved sizes, hide and reopen the log, and confirm that resetting the layout preserves a verified archive and an unsent message. The screenshot run also captures a resized Studio and Network Center when the layout tests run with `ENTRELIS_SCREENSHOTS` set.

The menu tests use both themes. They check popup colors, row visibility, mouse selection, Enter and Escape, the active page checkmark and custom shortcuts. They open About and Walkthrough from the station menu, test navigation and dismissal, and jump to Decompression with the sample intact. To capture these views, set `ENTRELIS_SCREENSHOTS` to an existing directory and run `entrelis_shell_tests selectsAndCancelsSettingsChoices stationMenuTracksPageAndShortcutChanges opensStationMenuAndFollowsWalkthrough` on Windows.

The duplex suite runs with and without a password. It waits for both directions to deliver a frame before acknowledging either. One payload contains every byte value repeated across multiple socket buffers. The opposite payload is the station sample. Both are verified against the originals. Other cases use raw sockets to act as an eavesdropper: the captured bytes must not reveal the archive, a forged confirmation must fail, and replaying the capture to a real station must be refused.

The message test connects two stations, sends in both directions at once and checks both conversations. It then uses different passwords, confirms that the unsent text is kept, and sends it again after the passwords match.

The theme test switches from light to dark and back, checking code colors, tree fills and branch digits. For visual inspection, set `ENTRELIS_SCREENSHOTS` to an existing output directory and run `entrelis_shell_tests renderStudio` with the Windows Qt platform. The test captures both themes, compact layouts, secondary pages, an empty studio and the open activity log. It checks that the light theme shows the last sample row of both tables at 1040 × 690. Test preferences are isolated in temporary storage.

Format tests also verify compression reports against known frequencies, tree relationships, canonical codes, and bytes from the published archive. A publication-race fixture verifies that the final stage fails, temporary output is cleaned up, and an existing archive is preserved.
