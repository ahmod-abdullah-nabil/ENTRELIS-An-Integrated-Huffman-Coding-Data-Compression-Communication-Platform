# Codec Station TCP protocol

Each TCP connection carries one complete `.huf` archive in one direction. A typed message is also an archive, marked by a flag in its [header](binary-format.md). Stations send and receive at the same time by using one connection for each direction. No remote output path is sent.

The transport treats archives as opaque bytes. All frame sizes are 32-bit unsigned big-endian integers. An archive may be 32 bytes to 16 MiB.

## Without a password

| Step | Sender | Receiver |
| ---: | --- | --- |
| 1 | `ETS1`, archive size, archive | |
| 2 | | `01` if the archive was verified, otherwise `00` |

## With a shared password

| Step | Sender | Receiver |
| ---: | --- | --- |
| 1 | `ETS2`, sealed size, 16 random bytes | |
| 2 | | 16 random bytes |
| 3 | Sealed archive | |
| 4 | | Sealed `01` or `00` |

Both stations derive a 256-bit key with PBKDF2-HMAC-SHA256, using 600,000 iterations and the two random values as the salt. Sealed data is a 12-byte random nonce, the AES-256-GCM ciphertext and a 16-byte tag. The archive and the result are sealed under different contexts, `ENTRELIS archive` and `ENTRELIS result`, so one cannot be substituted for the other. The passwords are normalized to Unicode NFC and encoded as UTF-8 first.

- Each connection has its own key, so a recorded transfer fails when it is replayed. A station also refuses a connection that repeats the random value from its own outgoing transfer.
- A forged confirmation is detected. Before the receiver has opened the archive it can only send a plain `00` and disconnect, which the sender reports as a refusal.
- A station with a password refuses `ETS1`. A station without one refuses `ETS2`.
- Archive sizes, addresses and timing remain visible. Someone who records or joins an exchange can test password guesses offline, so use a long password. The password is kept in memory only and is never saved.

Encryption uses the Windows CNG library. On other platforms the password field is disabled.

## Verification and limits

The listener handles one incoming frame at a time. The receiver decodes into private temporary storage, caps decoded output at 256 MiB, and checks the length, padding and CRC32 before it confirms. Messages must also be valid UTF-8 and at most 64 KiB. A timeout or a disconnection without confirmation is a failed send. Both sides impose a 30-second deadline.

The listener is off by default and prefilled with `127.0.0.1`. Without a password the protocol provides neither encryption nor authentication, so use it only on a trusted network. CRC32 detects accidental corruption; it does not prove who sent the data.

Progress counts archive bytes read or handed to the local TCP stack; only the confirmation shows that the archive was verified. A verified message is added to the conversation. A verified archive replaces the previous one in private temporary storage, where **Inspect** opens it in Decompression. Saving requires a destination chosen by the user. A late result after a disconnection or timeout cannot replace the previous archive. The sender reports the time until confirmation and the average throughput, including key derivation.

## Compatibility

Stations built before version 2 archives refuse them, along with `ETS2`. Update both stations. Current stations still accept version 1 archives.
