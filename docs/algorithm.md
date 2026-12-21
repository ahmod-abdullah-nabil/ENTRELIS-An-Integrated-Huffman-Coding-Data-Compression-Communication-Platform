# In-memory Huffman engine

1. Count frequencies by unsigned byte value using 64-bit counters. Never interpret input as text.
2. Merge the two least frequent nodes using a priority queue ordered by frequency, then minimum byte value in the subtree, then creation sequence. The construction tree and canonical decode trie can differ. Both Studio and Huffman Lab display the canonical trie. Selecting a table row traces the exact prefix emitted by the encoder.
3. Derive code lengths, then assign canonical codes in ascending `(length, byte)` order. Length zero means absent. Codes are sequences of individual bits, so a 255-bit code needs no special integer type. Multi-symbol tables must fill the prefix-code space exactly.
4. Pack the first bit into the most significant position of the first byte. Explicit writer alignment adds zero bits to the count; the codec does not align explicitly. Storage-only padding is zero and excluded from the payload bit count.
5. Decode with a trie built from the lengths. The decoder requires exactly the bytes implied by the payload bit count, zero storage padding, complete codewords, and exactly the declared output size with no trailing bits.

Empty input has a zero original size, no codes, and no payload. A one-symbol input uses the one-bit code `0` once per byte. The encoder returns an owning payload, length table, payload bit count, and original size. The decoder borrows the payload and returns an owning byte buffer. Callers handling untrusted input should pass a maximum output size; the decoder checks it before reserving the output buffer.

Malformed metadata or payloads raise `std::invalid_argument`; an exceeded output limit raises `std::length_error`. Direct bit reads beyond the declared end raise `std::out_of_range`, and unrepresentable tree totals or bit counts raise `std::overflow_error`. In-memory and streaming decoding share the same trie and structural checks. The [`.huf` container](binary-format.md) verifies CRC32 in addition to those checks.

## Payload-only statistics

Payload bytes are the payload bit count rounded up to whole bytes. Compression ratio is payload bytes divided by original bytes. Space saved is original bytes minus payload bytes, and percentage reduction is 100 times that difference divided by original bytes. Average code length uses payload bits divided by original bytes. Negative savings indicate expansion; an empty original has no ratio, percentage reduction, or average code length. These metrics exclude headers, code-length metadata, and checksums.
