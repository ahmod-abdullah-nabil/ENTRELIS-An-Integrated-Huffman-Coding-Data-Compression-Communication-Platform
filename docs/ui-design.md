# Huffman Codec Station

By default the desktop opens in Compression Studio with an in-memory sample of 50 lines of ABRACADABRA. Its tables, tree, bits and archive preview come from the same byte codec and serializer as user files. Encode writes a new file. Load Sample creates a temporary source for the step-by-step workflow.

Both themes use the native Windows frame, a botanical navigation rail and a single station menu in the top right. Qt embeds the rail artwork and stylesheet in the application. The banner, tree background, icons and file tile are drawn at runtime. The zoom indicator reflects the actual tree scale. A theme change preserves the current path, manual zoom and symbol filters.

## Opening files

**Open File** and **Open Archive** share a picker in the current station theme. Use the sidebar to jump to common folders or the folder controls to navigate. **Ctrl+F** filters filenames in the current folder without hiding subfolders. The filter clears when you enter another folder. **File type** limits the list by extension. Open Archive starts with `.huf` files and still verifies the archive contents before decompression. Press Escape to cancel without changing the session.

| Open File | Open Archive |
| --- | --- |
| ![Light picker showing the example text files](images/open-file-light.png) | ![Dark picker with the filtered archive selected](images/open-archive-dark.png) |

## Station menu and help

Open the three-line button beside the theme switch to access file and codec actions, Settings, Walkthrough, About ENTRELIS, Reset and Exit. Menu commands share the toolbar's availability and customized shortcuts. **Switch page** marks the current workspace and includes the Activity Log toggle.

**About ENTRELIS** shows the application version, runtime Qt version, archive format and size limits. **Walkthrough** opens from the station menu or About. Select a topic or move with Back, Next and the left and right arrow keys. The guide covers opening a source, building the tree, encoding, decompressing and transferring an archive. **Go to** opens the corresponding workspace. Browsing the guide and closing it with Escape leave the session unchanged.

## Resize the workspace

Drag a divider anywhere along the gap marked with a short bar. Panels stop at a minimum size so the adjacent controls stay accessible. Use Tab to focus a divider, then press the arrow keys to move it in 8-pixel steps or hold Shift for 32-pixel steps. Double-click a divider or press Home while it has focus to restore the default split for that group.

- Adjust the sidebar width and the height of the open Activity Log on any page. Hiding the log keeps its chosen height.
- In Compression Studio, drag the sides of the tree to change its width. Moving the horizontal divider above either table keeps both tables aligned. The bit stream, hex view and transfer panels have their own dividers.
- In Network Center, adjust the message, sending and receiving columns and the two received previews. Bit Inspector, Analytics, Overview, Settings and the loaded Decompression view also have adjustable panels.
- Drag a heading edge in a symbol table to change a column width. Untouched columns share the remaining space. Click a heading to sort.

The station remembers sizes on this computer. **☰ → Reset panel sizes** restores the default layout and column widths across the application. It leaves the current file, preferences, connections and messages in place. **Settings → Restore defaults** also resets panel sizes along with the other preferences.

<img src="images/resized-studio.png" alt="Compression Studio with a wider Huffman tree, taller bit and hex previews, and draggable bars between panels." width="100%">

## Reading a code table

The **Prefix-free** badge appears when the canonical codes match the assignments generated from their lengths and every observed byte has a code. The Codebook includes unused entries stored in an imported archive with a count of zero. Frequency Analysis lists only observed bytes.

Bit tiles show the literal digits in transmission order. If a column is too narrow for tiles, the table uses plain digits with the full code in the tooltip. Each bar compares count × length with the largest contribution in the unfiltered codebook. The selected row shows its percentage of all payload bits, excluding padding and the header. **View in tree** selects that byte in Tree explorer.

Playground uses a separate resizable table below the tree. Counts refer to the source text. Clicking a row pauses playback and finds the first occurrence in the edited output, or highlights only the tree path if the byte is absent.

## Light theme

The light theme keeps file content on white panels. The [shared palette](../src/ui/themes/StudioStyle.hpp) feeds both the [light stylesheet](../resources/styles/light.qss) and the custom-painted tree, file icons and charts.

| Color | Hex | Main uses |
| --- | --- | --- |
| Pale Sky | `#C6E0EA` | Table headers, internal tree nodes, file tiles and incoming transfer progress |
| Tea Green | `#CFEBDA` | Selected navigation and rows, completed steps, leaf nodes and savings |
| Pine Teal | `#0A4638` | Navigation background, page headings, root node and tree toolbar |
| Moss Slate | `#5E7267` | Branch digits, file metadata, hints and other secondary text |
| Emerald | `#0C7A5C` | Primary actions, codewords, checkmarks and activity indicators |

The dark theme keeps its original deep blue-slate canvas and mint accent, unchanged by the light palette refresh.

<img src="images/studio-light.png" alt="Light Compression Studio with byte counts, six canonical codes and the 600-byte sample tree." width="100%">

Leaf nodes use rounded capsules and internal nodes use circles. The workflow shows a checkmark for completed steps, and errors include a written explanation. On short windows, the light theme reduces panel padding to make more room for the two aligned tables.

## Views

| View | Behavior |
| --- | --- |
| Overview | Compare original, payload and archive bytes on a common scale. See how much space the complete archive saves or adds. Open an archive, load the sample or reset the session. |
| Compression Studio | Drop a local file, build its tree, encode to disk and decode locally. The two tables initially align by descending count, breaking ties by byte value. Sort either table by clicking a column header. Select a row to trace its path. The report distinguishes payload savings from the full archive size. |
| Decompression | Choose or drop an archive. Review its size, payload bits, restored byte count and CRC32. Preview up to 4 KiB, open the reconstructed Codebook or tree, or save the entire restored file. Binary previews default to hex. |
| Bit Inspector | Inspect the source preview, MSB-first bits, padding count and a hexadecimal dump of the header and payload. Export the code table as a `.tbl` file. |
| Analytics | Sort byte counts, compare measured frequencies, and see entropy, average and maximum code lengths, and payload versus archive sizes. Before encoding, sizes are projections from the actual code lengths. |
| Codebook | Sort any column or filter by symbol, decimal byte, hex value or complete code. Select a row to inspect its bit contribution and trace the path in Huffman Lab. |
| Huffman Lab | Inspect the stored tree, replay the priority queue merges or experiment with text and bits in a separate playground. |
| Network Center | Start a listener, set the peer address and add an optional shared password. Exchange typed messages, or send a complete `.huf` and inspect or save a verified archive and its recovered bytes. The NRZ trace visualizes payload bits. Byte progress comes from the sockets. |
| Settings | Change appearance, startup, folder suggestions, automatic analysis, station identity, logging, peer memory and keyboard shortcuts. Preferences persist locally. |

On shorter windows the studio reduces spacing, adjusts the hex column count and prioritizes the tree and transfer controls. The separate Transmission Statistics panel appears when the studio has at least 1050 by 620 logical pixels. The receiver counts successful archive verifications. The sender counts positive acknowledgments and shows archive bytes per elapsed second in KiB/s, including verification time. Reset clears these session counters. Network Center retains transfer progress and the last outcome in compact layouts.

Open File and file drops recognize `.huf` archives by extension. Open Archive can also select an archive with a different extension. The station verifies its contents and displays the original byte counts and stored codebook. A `.huf` embeds the code lengths and original CRC32 and always pads the final byte with zeros. The optional `.tbl` inspection export is tab-separated. Reset clears the workspace and stops its listener without deleting files saved by the user. **Activity Log** opens the event panel. **Hide log** reclaims vertical space without clearing events.

## Huffman Lab

**Tree explorer** displays the current codebook. Pan, zoom, fit or select a leaf. Left and right branches encode 0 and 1. Opening the tree from Decompression always selects this view.

**Tree construction** replays the encoder using the current byte counts. The queue shows its smallest entries first. Matching highlights identify the two roots being merged. Markers travel along the dashed branches to the new parent, then the queue makes space for the sum in priority order. Leaf positions stay fixed across merges. A single symbol needs no merges and receives code 0. After the final merge, the next step shows canonical assignment. If an imported archive uses different lengths, the view explains the difference and points to the stored tree.

**Playground** accepts 512 bytes of UTF-8 text. Changing the text regenerates the codebook and bit stream. Editing the bits keeps the codebook fixed. The editor accepts up to 8,192 characters, ignores whitespace and reports invalid digits, missing branches and unfinished codes. Complete bytes remain visible. Invalid UTF-8 appears as hex. **Save .bin** writes the raw decoded bytes, even when displayed as hex. The button is disabled for unfinished or invalid bit streams. The pane divider remembers its position.

During playback the highlighted bit in the editor follows the moving tree marker. The caption shows the bit number and branch direction. Whitespace stays visible in the editor and consumes no steps. The complete code remains selected when the marker reaches a leaf.

Both players support Previous, Play, Pause, Next, Replay, scrubbing and speeds from 0.5× to 4×. A single animation clock per player keeps the views synchronized. Leaving a view pauses playback. Changing speed preserves the current fraction of the step. Editing the stream stops the old animation and rebuilds the trace.

| Tree construction | Playground |
| --- | --- |
| ![Merging counts of 150 and 200 to form a parent of 350](images/tree-construction-dark.png) | ![Tracing the last bit of the three-bit code for B](images/playground-dark.png) |

## Messages

Type in the **Message** field and press Enter or choose **Send**. The station Huffman codes the text in memory, sends it as one archive and waits for verification. Each entry in the conversation shows the decoded text, the size before and after coding, and the first bits of the payload. The text stays in the field if the transfer fails. Messages leave the open file and the last received archive unchanged. The conversation is kept in memory until Reset or exit.

The line above the connection fields shows whether transfers are encrypted. It recommends a longer password below 12 characters. The password applies to new transfers in both directions and is never saved.

## Direct decompression

**Decompress** (default **Ctrl+D**) is available when idle, including at startup. It prompts for an archive if needed, then asks where to save the output. **Open Archive** (default **Ctrl+Shift+O**) opens a preview without prompting for an output. Drops on the Decompression page are treated as archives regardless of extension. The executable accepts a positional `.huf` path or `--decompress` with an optional archive path. These launches leave the startup preference intact.

Opening an archive decodes it in temporary storage on a worker thread. Verification enforces the 256 MiB output limit and checks the header, bit stream, padding and CRC32 before exposing the result. Failed opens keep the previous selection and identify it in the warning. A newly encoded local archive is verified when first restored.

**Save restored file** suggests the original filename when available. **Save .bin** suggests a name ending in `-decoded.bin`. Both actions write the entire verified byte stream with no text conversion or extra header. These choices are also available for received archives in Network Center.

![Replacement dialog showing the selected binary file, its path and the default Cancel action](images/replace-dark.png)

When a selected path exists, the desktop shows the filename and full path in the active station theme. **Replace** has a warning outline. **Cancel** is the default. Pressing Escape also cancels and preserves the file and preview. Confirmation applies to that save only. The writer stages the result before replacing the file and checks for changes in size or modification time. An encoder cannot replace its input, and a decoder cannot replace the archive it is reading.

## Station preferences

**Language** saves an interface choice for the next launch. The labels English, 简体中文 and বাংলা remain in their own scripts in every locale. Restore defaults selects English. Already running stations retain their language and session. Native file dialogs may use the operating system language.

The desktop embeds two source-keyed translation catalogs in `resources/i18n`. English is the fallback. Preserve Qt placeholders, keyboard mnemonics and file patterns when updating translations. The station translates controls and messages without translating file names, typed text or archive contents.

UTF-8 previews stop at the last complete character if the 4 KiB boundary splits a sequence. The hex view retains every preview byte. The Playground steps through individual encoded bytes while highlighting the corresponding grapheme in the text. Pasting non-ASCII text into Codebook filters to matching UTF-8 byte values. This filter does not count whole words or change the codec.

<img src="images/settings-dark.png" alt="ENTRELIS Settings in dark mode, with appearance, startup, and station preferences." width="100%">

- Startup choices take effect on the next launch. The `--settings` flag opens Settings for one launch. Theme changes apply immediately. The Start page and Log window lists mark the saved value with a check. Press Escape to keep it or Enter to apply the highlighted choice.
- Folder choices set the initial location in file dialogs. Clear a path to use normal location suggestions. Unavailable paths fall back to those suggestions. Automatic analysis runs Build Tree after loading a source or sample. Saving always requires choosing a destination.
- The station name appears in the local title and status area. Remote peer memory is optional. Turning it off removes the saved host and port while leaving the current fields intact. Listeners always start off.
- The activity log holds up to 500 events in memory. Select how many recent matching entries to display, from 25 to 500, with 120 by default. Verbose logging includes payload bits and the original CRC32 after encoding.
- Edit a shortcut with Ctrl, Alt or a function key. Clear the field to disable it. Duplicate assignments are rejected. Restore defaults asks for confirmation and resets preferences without clearing the workspace or stopping the listener.
