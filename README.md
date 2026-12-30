# ENTRELIS

**Lossless Huffman compression, one bit at a time.** ENTRELIS is a C++20 desktop app and command-line codec. Watch a tree form, inspect the packed bytes, and recover the original file from a single `.huf` archive. Two desktop stations can send and receive files and messages simultaneously over TCP.

[**Watch the 66-second demo**](docs/media/entrelis-demo.mp4) · [Download MP4](docs/media/entrelis-demo.mp4?raw=1) · [Install](#install-or-update-on-windows) · [Build](#build-from-source) · [CLI](#command-line) · [Connect two stations](#connect-two-stations) · [Assignment checklist](docs/testing.md#assignment-checklist)

<img src="docs/images/studio-dark.png" alt="Compression Studio in dark mode showing the 600-byte sample, its Huffman tree, code tiles, contribution bars and packed archive bytes." width="100%">

| In the demo | Try it yourself |
| --- | --- |
| 0:00 · Studio and Codebook | [Trace the first byte](#try-the-sample) and compare each symbol’s share of the payload. |
| 0:08 · Huffman Lab | [Watch five merges](#huffman-lab), then edit the bits to change the decoded text. |
| 0:31 · Open and encode | [Compress the sample letter](#compress-your-own-file) from 1,372 bytes to 830 bytes, including its header. |
| 0:48 · Decompression | [Open the archive directly](#restore-a-file-directly), check the CRC32 and save the decoded bytes. |
| 1:01 · Network Center | [Exchange files and messages](#connect-two-stations) between two local windows. |

**[Full-size Studio screenshot](docs/images/studio-dark.png) · [Compression results](docs/results.md) · [Benchmarks](docs/benchmarks.md) · [Technical guides](#technical-guides)**

## Install or update on Windows

The [Windows package](website/product/ENTRELIS-Windows-x64.zip) runs without installation. Extract the whole `ENTRELIS-Windows` folder and open `bin\entrelis.exe`. Keep `bin` and `plugins` together. You can also [build a release](#package-a-windows-release) from source.

<details>
<summary>Install for your Windows account and add shortcuts</summary>

To install it for your account with desktop and Start menu shortcuts, close ENTRELIS and run these commands in PowerShell from the folder that contains `ENTRELIS-Windows`. Updates keep the previous installation in a dated backup folder. Your settings are kept.

```powershell
$app = "$env:LOCALAPPDATA\Programs\ENTRELIS"
$package = Resolve-Path .\ENTRELIS-Windows -ErrorAction Stop
if (!(Test-Path -LiteralPath "$package\bin\entrelis.exe")) { throw 'Check the extracted package.' }
if (Test-Path -LiteralPath $app) {
    Move-Item -LiteralPath $app -Destination "$app-$(Get-Date -Format yyyyMMdd-HHmmss)" -ErrorAction Stop
}
Copy-Item -LiteralPath $package -Destination $app -Recurse -ErrorAction Stop

$shell = New-Object -ComObject WScript.Shell
foreach ($place in 'Desktop', 'Programs') {
    $link = $shell.CreateShortcut((Join-Path ([Environment]::GetFolderPath($place)) 'ENTRELIS.lnk'))
    $link.TargetPath = "$app\bin\entrelis.exe"
    $link.WorkingDirectory = $app
    $link.IconLocation = "$app\ENTRELIS.ico"
    $link.Description = 'ENTRELIS Huffman Codec Station'
    $link.Save()
}
```

</details>

Update both stations before exchanging files. Version 2 archives require a version 2 reader. ENTRELIS also reads version 1 archives.

## Languages and Unicode

Choose **Settings → Appearance and startup → Language**, select **English**, **简体中文** or **বাংলা**, then reopen ENTRELIS. The choice is saved locally. The CLI stays in English.

The interface language is independent of the file or message language. Try `Hello · 你好 · বাংলা 🌍` in **Huffman Lab → Playground**. The tree counts UTF-8 bytes, so one visible character can occupy several leaves. **Codebook** can find the individual byte values of pasted multilingual text.

Compression preserves the original bytes in any encoding. Use UTF-8 for text previews and messages. Binary and invalid UTF-8 previews use hexadecimal. The preview limit never changes the saved file.

## Try the sample

ENTRELIS opens in dark mode with an empty Compression Studio by default. Switching to light mode affects this window only. Settings still lets you opt into a different start page or a sample preview.

Choose **Load Sample**, then **Build Tree** if automatic analysis is off. The sample contains 50 lines of `ABRACADABRA`. Follow the first four letters down the tree, taking `0` to the left and `1` to the right. The codes for `ABRA` are `0`, `100`, `110`, and `0`. Together they fill the first payload byte, **`01001100`**. Compare it with the first eight digits in **Encoded Bit Stream**.

For an in-app guide, open **☰ → Walkthrough** and choose **Go to**. Drag a divider to [make room for the tree](docs/images/resized-studio.png) or a column edge to widen a table. ENTRELIS remembers your layout. Double-click a divider to reset its group or use **☰ → Reset panel sizes**.

### Read the Codebook

Open **Codebook** and sort by **Bits contributed**. In the sample, `B` appears 100 times and uses three bits each time. Its 300 bits take more space than the 250 one-bit occurrences of `A`. Bars compare each row with the largest contribution. Select a row to see its share of the entire payload, then choose **View in tree** to follow the code from root to leaf.

Search by symbol, byte number, hex value such as `0x42`, or complete code. After opening a `.huf` file, use **Decompression → Codebook** to inspect the codes reconstructed from its header.

### Huffman Lab

Open **Tree construction** and press **Play**. Follow the two smallest counts as the branches meet. Their sum slides into its sorted position in the queue. The final merge gives the code lengths. Advance once more to see the canonical tree that assigns the actual bits.

<picture>
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/tree-construction-dark.png">
  <img src="docs/media/tree-construction.gif" alt="Five merges combine the six sample symbols into a root of 600, followed by the canonical tree." width="100%">
</picture>

In **Playground**, press **Play** to trace the sample. The gold highlight marks the bit currently being read. Watch the tree marker turn left for `0` or right for `1` until it reaches a byte. Select a code row to replay its first occurrence. Try typing `ABBA`, then replace its bits `0110` with `101` to decode `BAB`. **Reset bits** restores the original stream.

In either view, **Pause** freezes the animation mid-step. Resume with **Play**, drag the slider to revisit a step or click the speed button to cycle through ½×, 1×, 2× and 4×.

<img src="docs/images/playground-dark.png" alt="The second byte in ABRACADABRA is B. Its highlighted path goes right, right, left to encode 110." width="100%">

Select **Save .bin** after the `ABBA` edit to write the three decoded bytes `42 41 42` in hex (`BAB`). Playground edits leave your open file unchanged.
Choose **Save bits** to see those same decoded bytes as `01000010 01000001 01000010` in a text editor.

### Compress your own file

1. Choose **Open File** (`Ctrl+O`) and select [station-letter.txt](examples/input/station-letter.txt), or drag a text file into the window. Review the path and click **Load File** to read it locally. **Cancel** keeps the current session. Binary sources use the same steps. Automatic tree building starts only after confirmation. Sending requires a separate action.
2. Choose **Build Tree**, or use **Edit Text** in **File Info** to revise the complete UTF-8 document (up to 1 MiB). **Apply and Build Tree** rebuilds the tables from a temporary copy and clears any previous archive selection. The original file stays unchanged. **Cancel** discards the latest edits. Reopen the original to start over. Click a row in either table to trace the code for that byte.
3. Choose **Encode** and save `station-letter.huf`. Open [Bit Inspector](docs/images/bit-inspector-light.png) to see the source, packed bits, padding and header bytes side by side.

| Open File · light theme | Open Archive · dark theme |
| --- | --- |
| [![Open File listing the four English examples](docs/images/open-file-light.png)](docs/images/open-file-light.png) | [![Open Archive filtered to station-letter.huf](docs/images/open-archive-dark.png)](docs/images/open-archive-dark.png) |

Both pickers follow the station theme. The search field filters filenames inside the current folder. Folders stay visible, and navigating into one clears the search. Use **File type** to narrow the list by extension.

**How much did the file shrink?** The bundled English letter has 35 distinct byte values. Its 5,872 encoded bits fit in 734 bytes. The header adds 96 bytes for the code table, checksum and filename.

| Original | Packed payload | Header | Complete archive | Space saved |
| ---: | ---: | ---: | ---: | ---: |
| 1,372 B | 734 B | 96 B | **830 B** | **542 B (39.5%)** |

In the letter’s Codebook, the space character (`SP`) appears 224 times. Its three-bit code contributes **672 bits** or **11.4%** of the payload.

<img src="docs/images/codebook-light.png" alt="Codebook sorted by bits contributed. Space leads with 672 bits, followed by e with 507 bits." width="100%">

Use **Overview** to compare the complete archive with the input. Short or already compressed files can grow. [See measurements for all four English examples](docs/results.md), including the full book, which shrinks by 41.1%.

### Restore a file directly

1. Press **Ctrl+Shift+O** or drop the [sample archive](examples/output/station-letter.huf) into ENTRELIS. The archive carries the code lengths, original filename and CRC32, so you can restore it on another computer.
2. Check for **Decompressed and verified**. Switch between **Text** and **Hex** to inspect the first 4 KiB.
3. Choose **Save restored file** for the original filename or **Save .bin** for a raw binary copy. Both actions save all verified bytes, even when the preview is shorter. Compare the result with the [original letter](examples/input/station-letter.txt).
4. For visible zeros and ones, select **Bits** in the preview and **Save bits** to export the complete decoded file as `-bits.txt`. Each byte uses eight digits, most significant bit first, with spaces between bytes and eight bytes per line. The text file takes roughly nine times the original space. For received archives, choose **Inspect** first.

<img src="docs/images/decompression-dark.png" alt="The 830-byte archive passes CRC32 verification. The preview shows all 1,372 original bytes with Save .bin and Save restored file available." width="100%">

If the destination already exists, [check the filename and path](docs/images/replace-dark.png). **Cancel** is the default and keeps both your existing file and the preview. **Replace** overwrites the destination.

### Keyboard shortcuts

| Default | Action |
| --- | --- |
| `Ctrl+O` | Open a source file or an ENTRELIS archive |
| `Ctrl+F` in the picker | Filter filenames in the current folder |
| `Ctrl+B` | Count frequencies and build the tree |
| `Ctrl+E` | Encode to a new binary archive |
| `Ctrl+Shift+O` | Choose another archive and preview it |
| `Ctrl+D` | Restore the selected archive, or choose one if none is open |

[**Settings**](docs/ui-design.md#station-preferences) lets you change shortcuts, themes, startup behavior, folders, and station preferences. Launch `entrelis.exe --decompress "letter.huf"` to preview an archive directly, or `entrelis.exe --settings` to open Settings for one session.

## Build from source

The codec and CLI use standard C++20. The desktop app adds Qt 6 Widgets, Network, and Concurrent. Run the commands below from the repository root.

### Windows desktop

In VS Code with CMake Tools, select a Windows x64 configure preset that points to your Qt kit. Choose **CMake: Build** and build the `entrelis` target. After linking, CMake deploys the shared Qt libraries and plugins beside `entrelis.exe`. Open the executable manually in the preset's build directory. Keep the DLLs and plugin folders with it. Use **CMake: Clean Rebuild** for a full compilation or to restore missing runtime files.

Use **Developer PowerShell for Visual Studio** with the x64 MSVC toolchain, Windows SDK, CMake 3.25+, Ninja, and a matching Qt 6.12.1 or newer Qt 6 MSVC kit. The development preset also needs Qt Test. Adjust the Qt path to your installation.

```powershell
$qt = 'C:\Qt\6.12.1\msvc2022_64'
$env:CMAKE_PREFIX_PATH = $qt
$env:Path = "$qt\bin;$env:Path"

cmake --preset windows-x64-dev
cmake --build --preset windows-x64-dev
ctest --preset windows-x64-dev
.\out\build\windows-x64-dev\entrelis.exe
```

### CLI without Qt

A C++20 compiler, CMake 3.25+, and Ninja are sufficient for this build. The following commands also work with a single-configuration Ninja toolchain outside Windows.

```sh
cmake -S . -B out/build/cli -G Ninja -DCMAKE_BUILD_TYPE=Release -DENTRELIS_BUILD_GUI=OFF
cmake --build out/build/cli
```

### Measure codec performance

Run `./out/build/cli/entrelis_benchmark` from the repository root after a Release build. The [benchmark report](docs/benchmarks.md) gives the hardware, timings and verification method. On the reference machine, the full Alice text encoded at 44.49 MiB/s and decoded at 46.08 MiB/s. The [complete archive](docs/results.md) saved 41.1% including the header.

### Tests and offline builds

The Windows development preset enables tests. For the CLI build, add `-DBUILD_TESTING=ON` to its configure command, rebuild, then run `ctest --test-dir out/build/cli --output-on-failure`.

Test builds fetch GoogleTest v1.17.0 using Git on the first configure. To build offline, pass `-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="C:/path/to/googletest"` with a local copy of that version, or pass `-DBUILD_TESTING=OFF` to skip tests. The application itself runs offline.

### Package a Windows release

The [GitHub Actions workflow](.github/workflows/ci.yml) tests the Qt-free build on Linux and the desktop build on Windows. Each Windows build produces a portable ZIP and SHA-256 checksum. Pushing a `v*` tag prepares a **draft** with the [release notes](docs/release-notes.md) and demo after both jobs succeed. Publication requires a separate review.

Use the same x64 developer shell and Qt paths as the desktop build. Delete an earlier `out/ENTRELIS-Windows` folder first so that no old files remain in the package.

```powershell
cmake -S . -B out/build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build out/build/release
cmake --install out/build/release --prefix out/ENTRELIS-Windows
cd out
cmake -E tar cf ENTRELIS-Windows-x64.zip --format=zip ENTRELIS-Windows
```

Distribute the ZIP file or the entire `ENTRELIS-Windows` folder. It contains the desktop application, CLI, Qt libraries and plugins, sample files, and a [quick start guide](docs/QuickStart.txt). Windows needs the Microsoft Visual C++ x64 runtime. If it is missing, run `bin\vc_redist.x64.exe` from the package.

## Command line

Both builds produce `entrelis_cli`. This PowerShell example uses the CLI build. For the desktop preset, change `cli` in the executable path to `windows-x64-dev`. Use fresh output paths on each run.

```powershell
$cli = '.\out\build\cli\entrelis_cli.exe'
& $cli analyze examples/input/station-letter.txt
& $cli encode examples/input/station-letter.txt out/letter.huf
& $cli decode out/letter.huf out/restored.txt
cmake -E compare_files examples/input/station-letter.txt out/restored.txt
```

`analyze` prints the byte counts, canonical codes, and projected size without writing a file. `compare` prints a table that you can paste into a report. `decode` verifies the CRC32 before publishing the result. The final comparison exits with code `0` when the files match exactly.

| Command | Purpose |
| --- | --- |
| `entrelis_cli analyze INPUT` | Inspect the file and estimate archive size |
| `entrelis_cli encode INPUT ARCHIVE.huf` | Write a binary ENTRELIS archive |
| `entrelis_cli decode ARCHIVE.huf OUTPUT [MAX_BYTES]` | Restore the original bytes with an optional output limit |
| `entrelis_cli decode ARCHIVE.huf FOLDER [MAX_BYTES]` | Restore the file into a folder under its original name |
| `entrelis_cli compare INPUT...` | Compare entropy, code length and archive size for several files |

## Connect two stations

**One window.** Choose **Network Center → Destination → This window**. ENTRELIS uses the current listener or opens a loopback listener on a free port. Test the peer, then send a message or archive to yourself. The normal verification and save controls still apply.

**Two windows.** Open two windows on the same computer. In **Network Center**, enter the following values and choose **Start listening** in each window.

[View Network Center in the light theme](docs/images/network-center.png)

| Station | Listen address | Listen port | Peer address | Peer port |
| --- | --- | ---: | --- | ---: |
| A | `127.0.0.1` | 5000 | `127.0.0.1` | 5001 |
| B | `127.0.0.1` | 5001 | `127.0.0.1` | 5000 |

**Send a message.** Type in the **Message** field and press Enter. The text is Huffman coded, sent as a binary archive, then verified and decoded by the other station. Each entry shows its size before and after coding and its first bits.

<img src="docs/images/network-center-dark.png" alt="Network Center showing loopback connection settings and a verified two-way conversation with Huffman payload bits." width="100%">

**Send a file.** Open or encode an archive in each window and choose **Send File**. Both transfers can run simultaneously. A successful send means the other station verified the archive. On receipt, choose **Inspect**, **Save .huf**, **Save decoded** or **Save .bin**. Save anything you need before the next received archive replaces it.

**Encrypt transfers.** Enter the same **Shared password** on both stations. Messages and archives are then protected with AES-256-GCM, and each station refuses transfers without the right password. Use a long password. Encryption requires Windows.

**Two computers.** Choose **Destination → Another PC on the LAN**. On each PC, open the **LAN** menu and choose its own active IPv4 address. Click **Start listening** on each. Both PCs can use port 5000. Enter the other PC’s address and bound port in the peer fields. Run **Test peer** in both directions before sending. This checks ENTRELIS and the encryption mode. An actual transfer checks the password and archive integrity.

**Different networks.** Choose **Destination → Other network or VPN**. On each PC, select the local adapter that reaches the other network, start listening, and enter the other PC’s reachable IP and bound port. Use a shared VPN if the private networks have no route between them. Test both directions. ENTRELIS does not provide a relay or configure routers and firewalls.

Keep **Older peer** off unless sending to an earlier ENTRELIS version without the handshake. Update both PCs for diagnostics. A timeout can indicate an offline peer, missing route, firewall policy or wireless client isolation. See the [protocol and diagnostics](docs/network-protocol.md). Without a password, traffic is unencrypted and the sender is not authenticated, so use a trusted network.

## Limits and common issues

| Situation | What to check |
| --- | --- |
| The destination already exists | In the desktop app, confirm **Replace** or cancel and pick another name. The CLI requires a new path. Use a filesystem with hard links such as NTFS for new files. |
| The archive fails verification | Use a `.huf` file made by ENTRELIS. Request a fresh copy if the length, padding, or CRC32 check fails. |
| An older ENTRELIS cannot open an archive | New archives use format version 2. Update the other copy. This version still opens version 1 archives. |
| A transfer is refused | Enter the same shared password on both stations, or clear it on both. |
| The restored file is too large | The desktop and CLI default to 256 MiB of restored data. The CLI accepts an explicit byte limit as its last argument. |
| A transfer fails | Each archive must fit within 16 MiB including its header. Check the receiver’s bound address and port. The transaction deadline is 30 seconds. |

## Technical guides

- [Architecture](docs/architecture.md) maps the CMake targets to the source directories.
- [Huffman algorithm](docs/algorithm.md) explains deterministic tie-breaking, canonical codes, and edge cases.
- [Binary format](docs/binary-format.md) specifies the header offsets, bit order, and validation rules.
- [TCP protocol](docs/network-protocol.md) describes framing, encryption, acknowledgments, and timeouts.
- [Compression results](docs/results.md) compares four English texts with the entropy limit.
- [Desktop interface](docs/ui-design.md) covers the views, keyboard controls, and settings.
- [Testing](docs/testing.md) covers the codec, file format, desktop workflows, and duplex transfers.
