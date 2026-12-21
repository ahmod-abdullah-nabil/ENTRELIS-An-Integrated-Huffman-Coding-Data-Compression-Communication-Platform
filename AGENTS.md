# ENTRELIS development rules

- Use standard C++20 with compiler extensions disabled. Prefer RAII, explicit ownership, clear names, and formatting consistent with adjacent code.
- Use Qt 6 Widgets for the desktop interface. Keep Qt UI and networking out of the Huffman core; the core must build without Qt.
- Implement Huffman coding in this repository. Do not use an external Huffman implementation. Treat input as bytes and support all 256 byte values, including zero.
- Keep presentation, application use cases, core, binary format, networking, and persistence separate. Do not put domain logic in widgets or transport adapters.
- Avoid unnecessary dependencies. Update the relevant design documentation when contracts or behavior change.
- Write focused tests for core behavior and edge cases. Build and test after meaningful implementation milestones. Never claim a build or test passed without running it; report any blockers or failures.
- Inspect existing files and Git status before editing. Preserve existing work; never overwrite or delete it without approval.
