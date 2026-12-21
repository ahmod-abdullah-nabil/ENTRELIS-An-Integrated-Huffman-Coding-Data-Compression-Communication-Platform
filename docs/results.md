# Compression results

Four English files, measured with `entrelis_cli compare`. The integration test runs the same command and fails if this table no longer matches.

| File | Original (B) | Symbols | Entropy (bits/byte) | Average code (bits/byte) | Efficiency | Payload (B) | Header (B) | Archive (B) | Saved |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| telegram.txt | 191 | 35 | 4.4436 | 4.4817 | 99.15% | 107 | 87 | 194 | -1.6% |
| station-letter.txt | 1372 | 35 | 4.2442 | 4.2799 | 99.17% | 734 | 96 | 830 | 39.5% |
| alice-chapter-1.txt | 11778 | 66 | 4.5025 | 4.5481 | 99.00% | 6696 | 131 | 6827 | 42.0% |
| alice.txt | 151076 | 78 | 4.6671 | 4.7081 | 99.13% | 88910 | 136 | 89046 | 41.1% |

## Reading the table

- **Entropy** is the lower limit for any code that maps one byte at a time. Huffman codes use whole bits, so the average code is slightly longer. **Efficiency** is entropy divided by the average code length. It is about 99% for every file here.
- **Payload** is the packed code. **Archive** adds the header, which holds the code table, file size, CRC32 and original filename. **Saved** compares the complete archive with the original.
- The header needs roughly 90 to 140 bytes for English text. That outweighs the savings in the 191-byte telegram and is barely noticeable in the book. In excerpts of the station letter, archives became smaller than the text between 150 and 200 bytes.
- Longer files level off near 41% because this codec works on single bytes. Finding repeated words and phrases needs a different method, such as the one used by ZIP.

## Samples

| File | Source |
| --- | --- |
| [telegram.txt](../examples/input/telegram.txt) | Written for this project |
| [station-letter.txt](../examples/input/station-letter.txt) | Written for this project |
| [alice-chapter-1.txt](../examples/input/alice-chapter-1.txt) | Chapter I of the book below |
| [alice.txt](../examples/input/alice.txt) | *Alice's Adventures in Wonderland* by Lewis Carroll, 1865. Public domain. Taken from Project Gutenberg eBook 11, without its header, license and illustration markers. |

Run the comparison on your own files:

```powershell
.\out\build\cli\entrelis_cli.exe compare letter.txt report.txt
```
