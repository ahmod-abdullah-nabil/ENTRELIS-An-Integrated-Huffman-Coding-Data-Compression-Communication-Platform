# ENTRELIS 1.0.0

Explore Huffman coding one byte at a time, from the first merge to the restored file. The Windows package includes the Qt desktop app, command-line codec, examples and a quick start guide.

## Try it in one minute

1. Open **Huffman Lab → Tree construction** and press **Play**. Watch the two lightest nodes merge at each step. The last view shows how the code lengths become canonical bit patterns.
2. In **Playground**, type `ABBA`. Change the bits from `0110` to `101` and watch the output become `BAB`. **Reset bits** restores the original encoding. Use **Next** to follow the highlighted path.
3. Press **Ctrl+Shift+O** to open the archive picker. Browse to `examples`, press **Ctrl+F** and type `station`. Open `station-letter.huf` and check that all 1,372 bytes pass verification.
4. Choose **Save restored file** or **Save .bin**. Both write the complete decoded file. If the destination exists, check the path and choose **Replace** or **Cancel**.

The accompanying 66-second demo also shows the Codebook, the Bit Inspector and a verified transfer in Network Center.

## Windows x64

Download `ENTRELIS-Windows-x64.zip` and compare its SHA-256 hash with `SHA256SUMS.txt` using `Get-FileHash .\ENTRELIS-Windows-x64.zip` in PowerShell. Extract the full folder and open `bin\entrelis.exe`. Keep the plugins alongside the application. The bundled x64 redistributable can install the Microsoft runtime if needed.

The archive format stays at version 2. The decoder also reads version 1 archives. Desktop recovery is limited to 256 MiB per file. Transfers are limited to 16 MiB per archive. Use a shared password on both Windows stations to enable encrypted transfers.

## For developers

The source includes a standalone C++20 benchmark and a GitHub Actions workflow for Linux and Windows. On the recorded i7-13650HX run, the codec processed the 151,076-byte Alice sample at 44.49 MiB/s encoding and 46.08 MiB/s decoding. The repository documents the full method and results in `docs/benchmarks.md`.
