# ENTRELIS launch site

Open `index.html` directly after preparing the assets. The website runs entirely in the browser, including the UTF-8 Huffman example. No server runtime, account, analytics or external font requests are required.

## Prepare a release

1. Build the Windows package using the [project instructions](../README.md#package-a-windows-release). Check the version and download size in `index.html` against the release.
2. From the repository root, run `./website/prepare.ps1` in PowerShell. It copies the screenshots, tour, guide and existing Windows package into the ignored product directory and calculates a SHA-256 checksum.
3. Run `node --test website/codec.test.cjs` for the sample encoder checks. Open the generated site and check the demo and Windows download.
4. Publish only `dist/entrelis-site/` on a static host that accepts the Windows package size (about 52 MB) and serves MP4 and ZIP files. Preserve the relative paths. The generated files are intentionally excluded from Git.

The main GitHub button links to the creator’s public profile. The source link in the FAQ points to the access-controlled repository. If its visibility changes, update that answer. The fonts are distributed with their licenses in `assets/`.
