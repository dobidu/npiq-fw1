# Golden files

Bit-exact references for core/ on the host (docs/CORE.md). `make test` checks them and never
rewrites them; `make golden` refuses to overwrite without `GOLDEN_UPDATE=1 REASON="..."`.

- `fixture.sha256`: sha256 of the 10 s render (seed 0x6E706971, block 256, master 4096), checked by gcc and clang.
- `fixture.wav`: the first 2 s of the same render, for listening.

## History

| Date (UTC) | Old sha256 | New sha256 | Compiler | Reason |
|---|---|---|---|---|
| 2026-12-12T18:40Z | none | d065e8d61708307dcf84e793b7d7e8a0a68a0d2ea2261a789f106142566ef42e | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0 | initial golden |
| 2026-12-12T19:38Z | ui none | ui 31a57db91b9cfdcf | gcc (Ubuntu 13.3.0-6ubuntu2~24.04.1) 13.3.0 | initial ui golden |
