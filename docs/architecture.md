# Architecture

The desktop composes a Qt Widgets station with file services and a TCP link. The CLI calls the same file format library directly. A build with `ENTRELIS_BUILD_GUI=OFF` includes the core, format library, CLI and benchmark.

| CMake target | Source | Responsibility |
| --- | --- | --- |
| `entrelis_core` | [src/core](../src/core) | Byte frequencies, construction trees, canonical codes, bit streams, and compression statistics. Standard C++20 only. |
| `entrelis_format` | [src/format](../src/format) | Stream files through the codec, read and validate headers and stored filenames, check CRC32, and publish completed files. Depends on the core. |
| `entrelis_cli` | [app/cli.cpp](../app/cli.cpp) | Parse Unicode command arguments, run file operations, and print reports and comparisons. Links to the format library. |
| `entrelis_benchmark` | [app/benchmark.cpp](../app/benchmark.cpp) | Measure and verify repeated in-memory round trips using only the core. |
| `entrelis_station` | [src/application/services](../src/application/services) | Prepare samples, encode typed messages, inspect canonical codes, manage temporary recovery files, and expose verified results. Uses Qt Core and the format library. |
| `entrelis_transfer` | [src/networking](../src/networking) | Handle TCP framing, socket progress, acknowledgments, and deadlines with Qt Network. Encrypt transfers with Windows CNG when a password is set. The transport treats archive contents as opaque bytes. |
| `entrelis_ui` | [src/ui](../src/ui) | Coordinate the session, dispatch work with Qt Concurrent, and render the station, previews, tables, and tree with Qt Widgets. |
| `entrelis` | [app/main.cpp](../app/main.cpp) | Configure the application, create the main window, and run the Qt event loop. |

## Data flow

- **Replay construction.** [CompressionReport](../src/format/CompressionReport.cpp) records leaves in byte order followed by parents in merge order. The root is the final node of a nonempty tree. [Huffman Lab](../src/application/services/HuffmanLab.cpp) reuses the file report and reconstructs the priority queue from the order in which children were removed. For samples and imported archives it builds a separate tree from the observed counts, preserving the stored codes.
- **Analyze and encode.** The station asks the application service for a compression report. Analysis leaves the destination unset. Encoding streams the source into a new archive. Studio and the analysis views share an immutable report and draw the canonical tree that matches the emitted codes.
- **Open and restore.** The application service decodes the archive into private temporary storage. Successful verification makes the recovered bytes and codebook available to the station. Both restore actions copy the full verified result. The preview is limited to 4 KiB.
- **Save.** The desktop asks before replacing a file. It passes the approved path, size and modification time through the application service to the staged writer. New destinations retain the exclusive publication behavior used by the CLI.
- **Receive.** The TCP link hands the station a complete frame. The station requests verification on a worker thread and acknowledges the result through the link. A verified receipt can be inspected or saved independently of the outgoing transfer.

Only the UI thread updates widgets. Local preferences use [QSettings options](../src/persistence/settings/Preferences.hpp). Each process maintains its own active session and writes only the preferences the user changes.

## Presentation

[PanelSplitter](../src/ui/widgets/PanelSplitter.cpp) provides draggable, keyboard-accessible dividers. Paired Studio and Settings dividers share one size preference. The station stores each group separately under `layout/` when the user adjusts it. The symbol tables use interactive headers with independent width preferences. Resizing the window or switching pages does not save a new layout.

[MainWindow.cpp](../src/ui/MainWindow.cpp) composes the navigation and shared actions. [Pages](../src/ui/pages) provide Compression Studio, Decompression, and Settings. The [shared widgets](../src/ui/widgets) draw the same tables and tree in Studio and the dedicated analysis views. [StudioStyle.cpp](../src/ui/themes/StudioStyle.cpp) applies the palette and [station stylesheet](../resources/styles/station.qss), adding [light theme rules](../resources/styles/light.qss) when selected. CMake embeds both stylesheets, the control icons and the foliage artwork in `entrelis_ui`.
