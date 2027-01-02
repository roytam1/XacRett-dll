# ARJ fixtures

| file | made with | proves |
|---|---|---|
| `LICENCE-m1.arj` | `ARJ32.EXE` 3.09 (`a -m1 -i -y`) from the workarea root, 18340-byte house `LICENCE.txt` | method 1 (static Huffman LZ77, 26K dictionary) extracts byte-exact |
| `LICENCE-m4.arj` | `ARJ32.EXE` 3.09 (`a -m4 -i -y`) from the same file | method 4 extracts byte-exact |
| `LICENCE-m7.arj` | gup 0.0.7 (`gup a -m7`) from the same file | method 7 (64K dictionary) extracts byte-exact; official 0.49.17 skips it (deliberate feature) |
| `tree-m4.arj` | `ARJ32.EXE` 3.09 (`a -m4 -r`) with `LongFileName.txt` and `sub long dir\Nested File.txt` | long member names, nested path components and directory creation on extraction; listing includes both members |

The expected payload for the three `LICENCE-*.arj` archives is the house
`LICENCE` (18340 bytes, CRC-32 `BF47A28B`, sha256 `6c4beace9ad98f65...`).
`tree-m4.arj` extracts two long-named members with a real `sub long dir`
directory when `-j` is not used (and flattens to the two basenames with `-j`).
