# ENTRELIS launch site

Open `index.html` directly after preparing the assets. The website runs entirely in the browser, including the UTF-8 Huffman example. No server runtime, account, analytics or external font requests are required.

## Prepare a release

1. Build the Windows package using the [project instructions](../README.md#package-a-windows-release). Check the version and download size in `index.html` against the release.
2. Run `./website/prepare.ps1 -RefreshDownload` to replace the Windows ZIP and SHA-256 checksum in `website/product/` from the new build. Commit both files together. To prepare the site from a fresh checkout, run `./website/prepare.ps1` without the switch. It verifies the existing download and copies the screenshots, tour and guide.
3. Run `node --test website/codec.test.cjs` for the sample encoder checks. Open the generated site and check the demo and Windows download.
4. Publish only `dist/entrelis-site/` on a static host that accepts the Windows package size (about 52 MB) and serves MP4 and ZIP files. Preserve the relative paths. The generated site directory is excluded from Git.

The main GitHub button links to the creator’s public profile. The source link in the FAQ points to the access-controlled repository. If its visibility changes, update that answer. The fonts are distributed with their licenses in `assets/`.
