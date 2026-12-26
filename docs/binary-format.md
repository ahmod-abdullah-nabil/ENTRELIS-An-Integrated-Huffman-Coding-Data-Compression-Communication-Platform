# `.huf` container, version 2

ENTRELIS writes version 2 and reads versions 1 and 2. Multibyte fields are unsigned little-endian integers. Offsets are zero-based. Both versions share the first 28 bytes.

| Offset | Size | Field |
| ---: | ---: | --- |
| 0 | 4 | ASCII magic `ENTR` |
| 4 | 2 | Version (`2`) |
| 6 | 2 | Flags. Bit 0 marks a typed message. Other bits must be zero. |
| 8 | 8 | Original byte count |
| 16 | 8 | Payload bit count, excluding padding |
| 24 | 4 | CRC-32/ISO-HDLC of the original bytes |
| 28 | 2 | Size of the complete header |
| 30 | Varint | Length of the original filename in bytes; zero means none |
| | Variable | Original filename in UTF-8 |
| | 1 | Longest code length, 0 to 255 |
| | Varint each | Number of codes of each length, from 1 to the longest |
| | 1 each | The byte values in use, ordered by code length and then by value |
| Header size | Variable | Canonical Huffman payload, MSB first, zero-padded in the final byte |

A varint stores seven bits per byte, lowest first. The high bit is set on every byte except the last. The counts and ordered byte values are enough to rebuild every canonical code. Only the byte values that occur are stored, so the header for `station-letter.txt` is 96 bytes instead of the 284 used by version 1.

Each header has one valid encoding. Readers reject an incorrect header size, varints with extra bytes, an unused longest length, and byte values that repeat or are out of order.

The filename is a suggestion for restoring the file. Writers omit it when it is not portable. Readers reject names containing path separators, drive letters, control or text-direction characters, reserved Windows names, or more than 255 UTF-16 units. Messages store no filename.

## Version 1

Version 1 has the same first 28 bytes, with the version set to `1` and no flags. The 256 code lengths follow in byte-value order, one byte each, where zero means absent. The payload starts at offset 284. There is no filename.

## Payload and checksum

The payload occupies `bits / 8 + (bits % 8 != 0)` bytes. No trailing bytes are allowed. An empty original has zero bits, zero lengths, and CRC32 zero. A singleton alphabet uses one zero bit per original byte. Other alphabets must use a complete canonical prefix table. The container stores no native object layouts.

CRC-32/ISO-HDLC uses reflected polynomial `0xEDB88320`, initial state `0xFFFFFFFF`, and final XOR `0xFFFFFFFF`. It covers the original bytes, not the header or encoded payload. It detects accidental corruption; it does not authenticate files.

## File services

Compression reads the same regular file twice: first for size, frequencies and CRC32, then to stream the encoded payload. The second pass checks the observed frequencies and CRC32 against the first. Decompression validates header metadata, total archive size, and the optional output limit before opening temporary output. Header inspection makes the same checks without decoding the payload. It decodes incrementally, including codewords split across buffers, and verifies the decoded length and CRC32 before publication.

Read-only analysis stops after computing the actual frequencies, code lengths, and projected payload size. Decompression can also return the verified header, up to 256 bytes of the packed payload and the observed byte frequencies. The optional outputs are assigned only after successful publication. The station reconstructs the displayed codes from stored lengths, preserving the archive's actual codebook.

By default, both services reject existing destinations, including source aliases. They stage output beside the destination and publish new files by creating a hard link to the completed, closed temporary file. This requires a filesystem that supports hard links such as NTFS. The desktop can explicitly authorize replacement on encode, restored byte copies and exports. Before publication the writer rechecks the regular file's path, size and modification time, then renames the completed temporary file over it. There is no delete-first step. The temporary file and directory are cleaned up on normal completion and exception unwinding. Callers handling untrusted archives should supply an output budget because the default is unlimited.

Malformed archives raise `std::invalid_argument`, output limit violations raise `std::length_error`, and file operations report `std::ios_base::failure` or `std::filesystem::filesystem_error`. Compression also reports overflow or a source that changed between passes.
