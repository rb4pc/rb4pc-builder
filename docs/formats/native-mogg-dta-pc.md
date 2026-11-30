# Native MOGG DTA PC writer

Version 0.5280.0 adds a transactional plaintext-DTA to unencrypted native DTB v3 writer for the node families required by measured MOGG mix metadata:

```text
RB4PCBuilder.exe <input.mogg.dta> --convert-native-dta <new-output.mogg.dta_dta_pc>
```

The parser supports nested arrays, commands and macros, symbols, quoted strings, variables, signed 32-bit integers, finite 32-bit floats, comments, and the DtxCS `\q` quoted-string escape. Output uses the pinned DtxCS v3 layout: marker byte `1`, literal container words `1/<signed-16-bit child count>/1`, 32-bit node type tags, little-endian scalar payloads, and length-prefixed ASCII text. Non-ASCII text, directives, excessive nesting/counts, non-finite values, malformed delimiters, and existing destinations are rejected rather than generalized without evidence.

## Independent byte evidence

The format oracle is DtxCS commit [`43b98c4aa4279f61656bcea75e637c9326462f78`](https://github.com/InvoxiPlayGames/DtxCS/tree/43b98c4aa4279f61656bcea75e637c9326462f78), pinned by the ForgeTool source used in v0.5240.0. Two inputs were converted independently by local ForgeTool 0.1.19 and RB4PC:

| Fixture | Nodes | Bytes | SHA-256 |
|---|---:|---:|---|
| two-channel synthetic mix | 18 | 205 | `69931ef17b5ea2f96e820b54765e2f029e892e3d9742bafb1fe31d93f1fa62ec` |
| ten-channel `abcdefu` mix | 54 | 543 | `9c62ebef3a6fe605e912d237b086def0bb8d9191c3fbc8db69b2c88c0ae0b3ed` |

Both pairs are byte-for-byte identical. The independent local `DtxCS.dll` identifies both Builder outputs as unencrypted version 3, parses them, and reserializes them to exactly the same bytes and hashes.

RB4PC also reparses every staged output with strict bounds and exact EOF, compares the semantic tree, reserializes it byte for byte, writes source/destination hashes and node count to a conversion manifest, and publishes output plus manifest only by rename. A mismatched closing delimiter is rejected with no output, staging file, or manifest residue.

Version 0.5320.0 integrates the writer into every new native-song transaction. Schemas 19–26 are the compiled-mix equivalents of schemas 3–10; schemas 33–34 are the audio-audited equivalents of schemas 9–10. The runtime requires the compiled tree to equal the plaintext mix semantically, reserializes it canonically byte for byte, verifies both file and conversion-manifest hashes, and rejects tampering. Legacy schemas 0–18 remain readable. The real `abcdefu` schema-33 output reproduces the independent 543-byte hash above, packs 15 verified records into HDR/ARK, and reaches all six pinned Forge custom required families. `nativeConversionComplete` remains `false` pending installation and independent target-consumer proof.
