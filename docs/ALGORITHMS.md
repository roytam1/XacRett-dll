# Decompression and decryption algorithms in tracked source

Source of truth for **which codecs, ciphers and integrity primitives this tree
contains**, and where they live. Built from the tracked files under
`src-0.49.17/` (`git ls-files`), cross-checked against `XacRett.dsp`,
`Makefile.vc4`, `Makefile.win64` and the verification notes in `AGENTS.md`.

`docs/SUPPORTED_FORMATS.md` is the format/extension/provider index; this file
is organised by **algorithm**. A single algorithm can serve several formats.

Last updated 2026-12-26.
Conventions:

- Paths are relative to `src-0.49.17/`.
- **Implemented in** = tracked file(s) containing the algorithm, with the
  principal function/class names.
- **Used by** = tracked file(s)/function(s) that call it. `Open*` means the
  lister under `OpenArchive/`; `Tool` files are the extractors.
- Rows use only code that is in the tree; "not compiled" and "unreachable"
  implementations are collected in section 5.

## 1. Byte-stream codecs (shared cores)

| Algorithm | Implemented in | Used by |
|---|---|---|
| DEFLATE (zlib 1.2.13 inflate, incl. patched raw `-16` Deflate64 window; compression sources stripped) | `zlib/inflate.c` (`inflate`, `inflateInit2_`, `inflateResetKeep`, `inflateReset2`), `zlib/inftrees.c` (`inflate_table`), `zlib/inffast.c` (`inflate_fast`), `zlib/uncompr.c` (`uncompress`) | `ZipTool.cpp:CZipTool::Inflate` (methods 8/9), `GzTool.cpp:CGzTool::Extract`, `CabDecode.cpp:CabExtractAll` (MSZIP), `MsCompress.cpp:MsMszipDecode` (KWAJ 4), `SevenZDecode.cpp:CSevenZ::runCoder`, `EggDecode.cpp:EggArchive::DecodeDeflate*`, `DmgTool.cpp:CDmgTool::inflateBlock` / `OpenArchive/OpenDmg.cpp`, `ZData/zdata.c:zdDecodeChunk` (IS5), `SitxDeflate.cpp:SitxInflate`, `BrotliDecode.cpp:BrotliEnsureDictionary` (dictionary blob), `uharc/UhaDec4_03.cpp`, `UhaDec4_04.cpp`, `UhaDec4_06.cpp`, `UhaDec5.cpp` (compressed table blobs), `DzTool.cpp:init_zlib`, `BlakHoleDecode.cpp:bhInflate`; VC4 compiles only `inflate()` at `/Od`, optimizing again before `inflateEnd` |
| gzip container (zlib 1.2.13 read side) | `zlib/gzlib.c` (`gzopen`, `gzseek`), `zlib/gzread.c` (`gzread`, `gz_fetch`), `zlib/gzclose.c` (`gzclose_r`) | `GzTool.cpp:CGzTool::Extract`, `TarTool.cpp:CTgzTool::TarOpen/TarRead`, `CpioTool.cpp:CCpioGzTool::CpioOpen/CpioRead`, `OpenArchive/Open{Gz,Tar,Cpio}.cpp` |
| bzip2 1.0.8 (BWT + MTF + Huffman + RLE) | `libbzip2/decompress.c` (`BZ2_bzDecompress*`), `libbzip2/bzlib.c` (`BZ2_bzread`, `BZ2_bzBuffToBuffDecompress`), `libbzip2/huffman.c`, `crctable.c`, `randtable.c` | `Bz2Tool.cpp:CBz2Tool::Extract`, `ZipTool.cpp:CZipTool::UnBZip2` (m12), `TarTool.cpp:CTbzTool`, `CpioTool.cpp:CCpioBzTool`, `EggDecode.cpp:EggArchive::DecodeBzip2*`, `SevenZDecode.cpp:runCoder`, `BgaTool.cpp:CBgaTool::BzDec` |
| LZMA (SDK core) + LZMA-Alone stream | `lzma/LzmaDec.c` (`LzmaDec_Init/Allocate/DecodeToDic/DecodeToBuf`, `LzmaProps_Decode`), `LzmaDecode.cpp:LzmaDecodeStream` (5-byte props, exact/uncapped modes), `LzmaDecode.h` | `LzmaTool.cpp:CLzmaTool::Extract`, `ZipTool.cpp:CZipTool::UnLzma` (m14), `SevenZDecode.cpp:runCoder`, `EggDecode.cpp:EggArchive::DecodeLzma`, `TarTool.cpp:CTlzmaTarTool`, `CpioTool.cpp:CCpioLzmaTool`, `OpenArchive/Open{Lzma,Tar,Cpio}.cpp` |
| LZMA2 (chunk layer) | `lzma/Lzma2Dec.c` (`Lzma2Dec_Init/Allocate/DecodeToDic/DecodeToBuf/Parse`) | `XzDecode.cpp:XzDecodeStream`, `SevenZDecode.cpp:CSevenZ::runCoder` |
| XZ container (block header/index/footer, None/CRC32/CRC64 checks) | `XzDecode.cpp` (`XzDecodeStream`, `xzFill`, `xzTake`, `xzVli`, `xzCrc32`, `xzCrc64`), `XzDecode.h`, `XzTool.cpp:XzDecodeFile` | `XzTool.cpp:CXzTool::Extract`, `ZipTool.cpp:CZipTool::UnXz` (m95), `TarTool.cpp:CTxzTool`, `CpioTool.cpp:CCpioXzTool`, `OpenArchive/Open{Xz,Tar,Cpio}.cpp` |
| lzip container (LZMA-302eos, 6-byte header + 20-byte trailer, CRC32; needs exact stream length) | `LzDecode.cpp` (`LzDecodeStream`, `LzMember`, `LzDictSize`, `lz_crc`, `LzDecodeFile`, `LzScanFile`), `LzDecode.h` | `LzTool.cpp:CLzTool::Extract`, `TarTool.cpp:CLzTarTool`, `OpenArchive/OpenLz.cpp` |
| Zstd 1.5.6 decoder subset (FSE + Huffman + xxHash64) | `zstd/decompress/zstd_decompress.c` (`ZSTD_decompress*`, `ZSTD_getFrameContentSize`), `zstd/decompress/zstd_decompress_block.c`, `zstd/decompress/huf_decompress.c`, `zstd/common/fse_decompress.c`, `zstd/common/entropy_common.c`, `zstd/common/xxhash64.h` (clean-room header) | `ZstdTool.cpp:ZstdDecodeFile` / `CZstdTool::Extract`, `ZipTool.cpp:CZipTool::UnZstd` (m93), `SevenZDecode.cpp:runCoder` (`04F71101`), `TarTool.cpp:CTzstTool`, `CpioTool.cpp:CCpioZstTool`, `OpenArchive/OpenZstd.cpp` |
| Brotli 1.2.0 decoder + RFC 7932 dictionary (122784-byte blob inflated raw once) | `brotli/dec/{decode,bit_reader,huffman,prefix,state,static_init}.c`, `brotli/common/dictionary.c` (`BrotliSetDictionaryData`), `brotli/common/dictionary_blob.h`, `brotli/common/transform.c`, `BrotliDecode.cpp` (`BrotliEnsureDictionary`, `BrotliDecodeStream`, `BrotliDecodeFile`, `BrotliCheckFile`) | `BrTool.cpp:CBrTool::Check/Extract`, `ZipTool.cpp:CZipTool::UnBrotli` (private method 129 / `0x81`), `TarTool.cpp:CTbrTool`, `CpioTool.cpp:CCpioBrTool`, `OpenArchive/OpenBr.cpp`; VC6 `/Od` only for `BrotliBuildCodeLengthsHuffmanTable` |
| PPMd variant I (`ppmd8`, 7-Zip lineage) | `ppmd8/ppmd8.c` (`Ppmd8_Construct/Alloc/Free/Init`, `Ppmd8_Update1/1_0/2`, `Ppmd8_UpdateModel`, `Ppmd8_SetLegacyFreeze`), `ppmd8/ppmd8dec.c` (`Ppmd8_Init_RangeDec`, `Ppmd8_DecodeSymbol`), `ppmd8/ppmd.h` | `ZipPpmd.cpp:CZipTool::UnPpmd` (m98), `SqxPpmd.cpp:SqxPpmdDecodeSymbol/SqxUnPpmd` (SQX m6), `SqxUltra.cpp` reuses the model API |
| PPMd variant H (`Ppmd7`, 7z flavour) | `sevenz/Ppmd7.c`, `sevenz/Ppmd7Dec.c` (`Ppmd7z_RangeDec_Init`, `Ppmd7z_DecodeSymbol`, `Ppmd7_UpdateModel`), `sevenz/Ppmd.h` | `SevenZCore.cpp:SevenZPpmd7Decode` <- `SevenZDecode.cpp:CSevenZ::runCoder` |
| PKWARE DCL Implode -> Explode | `pkdcl/pkdcl.c` (`pkdcl_explode`, `pkdcl_explode_ex`, `decode_literal`, `decode_distance`, `expand_stream`) | `ZipTool.cpp:CZipTool::UnDcl` (m10, via `dclRead`/`dclWrite`), `Is3Decode.cpp:Is3Extract` (via `is3_dcl_read`/`is3_dcl_write`) |
| Xceed BWT (ZIP m18: Huffman + BWT + RLE, CRC callback) | `xceedbwt/xceedbwt.c` (`iz_xceedbwt_decode`, `iz_xceedbwt_decode_crc`, `xb_block`, `xb_tree`, `xb_symbol`) | `ZipTool.cpp:CZipTool::UnBwt` (+ `bwtRead`/`bwtWrite`) |

## 2. LZ / Huffman / entropy engines (format-specific)

| Algorithm | Implemented in | Used by |
|---|---|---|
| LZX (Cabinet method 3, window bits 15-21, word-swapped bit reader, Intel call untranslate, 12-bit Huffman prefix LUT + canonical fallback, memcpy/memset fast copy) | `CabLzx.cpp` (`CabLzxCreate/Decode`, `lzxGetBits`, `lzxReadSymbol`, `lzxReadBlockHeader`, `lzxCopyMatch`, `lzxDecodeFrame`, `lzxIntelUntranslate`, `lzxMakePositionBase`) | `CabDecode.cpp:cabOpenFolder/CabExtractAll`, `CabTool.cpp:CCabTool::Extract`, `OpenArchive/OpenCab.cpp` |
| Quantum carry-less arithmetic coder (CAB method 2 and `.Q`; shared byte-source fast API) | `QuantumCore.cpp` (`QtmInitModel`, `QtmArithInit/InitFast`, `QtmDecodeSymbol/DecodeSymbolFast`, `QtmReadBitsFast`, `qtm_update_model`), `CabQuantum.cpp` (`CabQuantumCreate/Decode`, `qtmNeedBits`, `qtmCopyMatch`), `QuantumDecode.cpp` (`QuantumOpen`, `QuantumDecodeMember`, `quantum_getbit`, linear `2*W` window with `memmove` slide, unrolled 16-bit CRC) | `CabDecode.cpp:cabOpenFolder/CabExtractAll`, `QuantumTool.cpp:CQuantumTool::Extract`, `OpenArchive/OpenQuantum.cpp`; fixed forced 43rd distance-class sentinel |
| 7z filter chain: BCJ/ARM/ARMT/PPC/SPARC/IA64/RISCV, BCJ2, Delta | `sevenz/Bra.c`, `sevenz/Bra86.c` (x86 only there), `sevenz/Bcj2.c` (`Bcj2Dec_Init/Decode`), `sevenz/Delta.c` (`Delta_Init/Decode`), `SevenZCore.cpp` (`SevenZBranchDecode`, `SevenZBcj2Decode`, `SevenZDeltaDecode`) | `SevenZDecode.cpp:CSevenZ::runCoder`, `SevenZTool.cpp`, `OpenArchive/OpenSevenZ.cpp` |
| ARG stored or Huffman-coded data (buffered 16 KiB input, 32-bit LSB bit reader, 12-bit Huffman LUT, 16 KiB chunked output) | `ArgTool.cpp` (`ArgRefill`, `ArgGetBit/Byte/Bits`, `ArgReadBytes`, `ArgSkipBytes`, `ArgBuildDecodeTable`, `NextFloor`, `DeleteTree`) | `CArgTool::Extract` (`ArgTool.cpp`) |
| ARJ LZ77 + Huffman | `ArjTool.cpp:CArjTool::Decode_f`, `decode_ptr`, `decode_len`, `fillbuf`, `init_getbits`; methods 1-3 go through `LzhDecoder2.cpp:CLzhDecoder2::Decode(ARJ,...)` | `ArjTool.cpp:CArjTool::Extract`, `OpenArchive/OpenArj.cpp` |
| BEL RLE (control byte: low 5 bits literal run, high bits repeat count; hardened validation: bounded control/literal streams, repeat needs prior literal and `run >= 1`, 32 MB cap) | `BelTool.cpp:CBelTool::Extract` (fread/bounds checks, byte-loop copies retained after VC6 benchmark) | `CBelTool::Extract` (`BelTool.cpp`; full `kiutil::pathMake(outname)` uses the returned pointer and blocks traversal via header extension bytes), `OpenArchive/OpenBel.cpp` (listing output name from header bytes 5..7) |
| ARC methods 1-11: store, packed RLE, squeezed static Huffman, crunch LZ 5-7, crunch LZW 8-9 (maxbits 9-13), method10 SEA squashed or NoGate PAK crushed (CRC/size trial), method11 PAK distilled static Huffman+LZSS; archive metadata 14/15/20 and folder records | `ArcTool.cpp:CArcTool::Unstore/UnSqueeze/UnLzw/tolzw/hash/upd_tab/eolist/UnLz/UnCrush/DecodeSquash10/DecodeCrushed10/UnDistill/pak_lsb_*/m10_*`, `complib.cpp:lzw_start/lzw_readonce` | `ArcTool.cpp:CArcTool::Extract`, `OpenArchive/OpenArc.cpp` |
| LBR methods: verbatim, SQ squeeze, crunched LZW, CrLZH (lh1-lineage LZSS + adaptive Huffman) | `LbrTool.cpp`: `LbrSqEmbeddedName` (SQ header original filename for listing/extraction), `UnSqueezeMember` (Huffman tree + RLE90 post-filter), `UnCrunchMember` (`CrSeed`, `CrProbe`, `CrEmit`, `CrGetc`, `CrRead`), `UnCrlzhMember` (`LzhInit`, `LzhReconst`, `LzhDecodeChar`, `LzhPosition`), `LbrCrcUpdate` | `LbrTool.cpp:CLbrTool::Extract`, `OpenArchive/OpenLbr.cpp:COpenLbr::ReadEntry` |
| LZH `-lh1-`..`-lh7-`, `-lhx-`, `-lk7-`, `-lx1-` (lhasa; LHARK level-1 `-lh7-` detected by OS byte `0x20` and mapped to `-lk7-`) | `lhasa/lh1_decoder.c`, `lhasa/lh_new_decoder.c` (lh4/5/6/7/lhx/lk7 via `DECODER_NAME`), `lhasa/lk7_decoder.c`, `lhasa/lx1_decoder.c`, `lhasa/lha_decoder.c` (`lha_decoder_for_name`), `lhasa/bit_stream_reader.c`, `lhasa/tree_decode.c`, `lhasa/crc16.c`, bridge `LhasaBridge.cpp:LhasaDecode`; `LzhTool.cpp:CLzhTool::ReadHeader` + `OpenArchive/OpenLzh.cpp:COpenLzh::ReadHeader` LHARK mapping | `LzhTool.cpp:CLzhTool::Extract`, `OpenArchive/OpenLzh.cpp` |
| LZH `-lz5-`/`-lzs-`/`-pm0-`..`-pm2-` and LArc7 level field (`-lz1/2/3/8-`) | `LzhDecoder2.cpp:CLzhDecoder2::Decode`, `Unstore`, `decode_c_st0/st1/dyn`, `decode_p_st0/st1/dyn`, `decode_c_lzs/lz5/lzs2`, `SetLzsParams`, `make_table`, `init_getbits`; `lhasa/lz5_decoder.c:fill_initial` (initial history), `lhasa/lzs_decoder.c`, `pm1_decoder.c`, `pm2_decoder.c` | `LzhTool.cpp:CLzhTool::Extract` (in-house vs lhasa dispatch), `OpenArchive/OpenLzh.cpp` |
| SQX fmt 1.1 and 2.0 LZ methods 1-4 | `unsqx/sqx_dec.c` (`ExtractArcFile`, `ReadNextArcFHDR`, `DecryptHeader`, `UnstoreArcFile`), `unsqx/ctab.c`, `uarde.c`, `mm_coder.c`, `t_coder.c`, `rcoder.c`, `arcio.c` (`NEEDBITS`/`DUMPBITS`) | `SqxTool.cpp:CSqxTool::Extract` -> `ExtractFiles()`, `OpenArchive/OpenSqx.cpp` |
| SQX method 6 (PPMd variant I over SQX carry-less range coder) | `SqxPpmd.cpp` (`SqxUnPpmd`, `SqxPpmdDecodeSymbol`, `SqxRcDecode`, `SqxBitsGet`, `SqxPpmd_BeginArchive`), reuses `ppmd8/` model | `unsqx/sqx_dec.c:ExtractArcFile`; session reset from `SqxTool.cpp:CSqxTool::Extract` |
| SQX method 7 Ultra (probabilistic range coder + LZ77, 64-state planes, MRU repeats) | `SqxUltra.cpp` (`SqxUnUltra`, `UltraDecodeBody`, `UltraLiteral`, `UltraBinary`, `UltraFenwick`, `UltraRcNorm`, `UltraBitsGet`, `UltraInitModels`) | `unsqx/sqx_dec.c:ExtractArcFile`; reset from `SqxTool.cpp` |
| GCA range coder + num/numv, RLE, stages, BWT (GCAX/GCA3 and legacy GCA0/GCA1; local range state, bulk runs, slicing-by-4 CRC) | `GcaSDK/gca_arc.cpp` (`gcaParse`, `gcaParseGcax`, `gcaDecodeFile`, `decodePayload`, `decodeGcf1Core`), `gca_cod.cpp:GcaRangeDecoder::decode2/update2/decodeNum`, `gca_numb.cpp`, `gca_numv.cpp`, `gca_stage.cpp` (`variableDecode`, `runLengthDecode`, `iterationDecode`), `gca_bwt.cpp:gcaBlockSortDecode`, `gca_crypt.cpp:GcaCrypt::setKey/crypt/keystream` | `GcaSDK/gca_api.cpp:CGca::OpenArchive/Extract/ExtractFile`, `GcaTool.cpp`, `OpenArchive/OpenGca.cpp` |
| DGC codec: context mixing + LZ token permutation + implicit-distance LZ77 + delta/column method + range coder (inlined range helpers, branchy bsr32, cached CM pointers, bulk memset) | `DgcDecode.cpp` (`DgcOpen`, `DgcExtractFile`, `DgcRngSym/Raw`, `DgcCmInit`, `DgcCmLiteral`, `DgcCmMatch`, `DgcEntropyDecode`, `DgcLzInverse`, `DgcPretransformInverse`, `DgcInverseDelta`, `DgcDecodeBlock`, `DgcDecompress`) | `DgcTool.cpp:CDgcTool::Extract`, `OpenArchive/OpenDgc.cpp`; recovery helpers shared with `DgdDecode.cpp` |
| DGD spanned-file reassembly + 2-D parity recovery | `DgdDecode.cpp` (`DgdOpen`, `DgdInfo`, `DgdClose`) with `DgcCrypt.cpp` (`DgcSha512`, `DgcMt`) and DGC recovery | `DgdTool.cpp:CDgdTool::Extract`, `OpenArchive/OpenDgd.cpp` |
| BSA/BSN methods 0/2/3/5/6/7/9 (LZSS + dynamic Huffman, LZ77 + canonical Huffman, PPM range coder; persistent windows; buffered bit readers + 10-bit LUTs, bulk ring copies) | `BsaCodec.cpp` (`BsaDecodeMethod7`, `BsaDecodeMethod23`, `BsaDecodeMethod9`, `BsaCodecReset`, `lz_br_fill`, `lz_ht_build/decode`, `m23_ht_build/decode`, `ppm_rc_decode`, `ppm_decode_sym`, `ppm_model_update`), `BsaDecode.cpp` (`BsaOpen`, `BsaExtractFile`, `BsaDecodeDiscard`) | `BsaTool.cpp:CBsaTool::Extract` (skip/discard keeps the solid window in sync), `OpenArchive/OpenBsa.cpp` |
| EGG blocks 0-4: stored, raw DEFLATE, bzip2, AZO (arithmetic + x86 E8/E9 filter), LZMA | `EggDecode.cpp:EggArchive` (`Parse`, `DecodeMemberBody`, `DecodeSolid`, `DecodeDeflate*`, `DecodeBzip2*`, `DecodeLzma`, `DecodeAzo`), `EggAzo.cpp:DecodeAzo` | `EggTool.cpp:CEggTool::Extract`, `OpenArchive/OpenEgg.cpp` |
| ALZ 8.0 member codecs: stored, Deflate, shrink, reduce, implode | `AlzDecode.cpp:AlzChain` (`Open`, `read`, `nextvol`, `setpos`, `skip`), `AlzTool.cpp:CAlzTool::Unstore/Inflate/Unshrink/Unreduce/Explode/ReadTree` | `AlzTool.cpp:CAlzTool::Extract`, `OpenArchive/OpenAlz.cpp` |
| PIT stored or Huffman-coded resources (`tp == 4`) + CRC-16 | `PitTool.cpp` (`pitcrc`, `read_tree`, `read_sub_tree`, `gethuffbyte`, `getdecodebyte`) | `CPitTool::Extract` (`PitTool.cpp:180-225`) |
| QIP static-Huffman LZ77 (raw `QD` v1 + `QP` container v2; output-buffer decode with 4096-byte zero history prefix, inline bit/symbol loop, memcpy matches) | `QipDecode.cpp` (`QipOpen`, `QipExtract`, `qip_decode_block`, `qip_decode_symbol`, `qip_decode_dist`, `qip_build_tab`, `qip_build_lit_tables`) | `QipTool.cpp:CQipTool::Extract`, `OpenArchive/OpenQip.cpp` |
| InstallShield 3 (ICOMP "Z") DCL implode | `Is3Decode.cpp` (`Is3Open`, `Is3Extract`, `is3_dcl_read`, `is3_dcl_write`) -> `pkdcl/pkdcl.c:pkdcl_explode_ex` | `Is3Tool.cpp:CIs3Tool::Extract`, `OpenArchive/OpenIs3.cpp` |
| InstallShield 5/6: ZData chunked raw-DEFLATE, stored members, split-volume concatenation from the VOLUME header fields | `ZData/zdata.c` (`ZDataSetup`, `ZDataStart`, `ZDataDecompress`, `zdDecodeChunk`), `IsCabValidate.h` | `IsTool.cpp:CIsTool::readHeader/extractAll/directCopy` (`IsTool.cpp:341-431`), split reader at `IsTool.cpp:459-500`; VC4 only `zlib/inflate.c:inflate()` is `/Od` (rest `/O2`) |
| Cabinet container: none/MSZIP/LZX/Quantum + runtime FDI fallback | `CabDecode.cpp` (`CabFindHeader`, `CabReadHeader`, `CabCanDecode`, `CabExtractAll`, `cabOpenFolder`, `cabChecksum`), `fdi/fdi.cpp` (`FDI_Load` tries `cabinet.dll` then `FDI.DLL`) | `CabTool.cpp:CCabTool::Check/Extract`, `OpenArchive/OpenCab.cpp`. Note: the comment at `CabTool.cpp:230` claiming LZX/Quantum are not decoded is stale |
| MSCompress: SZDD modes A/B, SZDD-QBasic, KWAJ 0-4 (store, XOR, QBasic LZSS, LZ+Huffman, MS-ZIP; buffered I/O + 11-bit Huffman LUT) | `MsCompress.cpp` (`MsCompressReadHeader`, `MsCompressDecode`, `MsInInit/Fill/Byte/Read`, `MsOutInit/Flush/Write`, `MsLzssDecode`, `MsKwajDecode`, `MsHuffBuild/Decode`, `MsKwajReadLengths`, `MsMszipDecode`, `MsStoredDecode`, `MsBitsInit/Fill/Get/GetBits`) | `MSCompressTool.cpp:CMSCompressTool::Extract`, `OpenArchive/OpenMSCompress.cpp` (shared `MsCompressMakeName`) |
| JCALG1 bit-packed LZ77 with destination-as-history window | `jcalg1lib/jcalg1.cpp` (`JCALG1_GetUncompressedSizeOfCompressedBlock`, `JCALG1_Decompress_Fast`, `CBitReader::GetBit/GetBits`, `CopyMatch`) | `Jc1Tool.cpp:CJc1Tool::Check/Extract`, `OpenArchive/OpenJc1.cpp` |
| AIN solid LZ77 + adaptive/definite Huffman, M1-compressed index | `AinCodec.cpp` (`AinDecode`, `AinDecodeSymbol`, `AinReadPrecode`, `AinReadLengths`, `AinBuildTable`, `AinBsRead`) | `AinTool.cpp:CAinTool::Extract`, `OpenArchive/OpenAin.cpp:COpenAin::LoadIndex` |
| ACE STORE/LZ1 + blocked mode 2 with EXE/DELTA/SOUND/PIC filters | `AceTool.cpp` (`decompress_blk`, `unstore`, `makecode`, `read_wd`, `calc_dectabs`, `copystr`, `dcpr_comm`), `AceBlock.cpp` (`AceBlkCreate/Begin/Register/Read`, `AbLzRead`, `AbSoundRead`, `AbPicRead`, `AceExePatch`, `AceStep`) | `AceTool.cpp:CAceTool::Extract`, `OpenArchive/OpenAce.cpp` |
| UHARC cores 0/2/3/4/5/6 + EXE/MM/FAX filters (tables stored as raw-DEFLATE blobs; core-4 pointer-span fast paths, core-6 cost tables/direct delta/branchless sums/geometric input growth, core-5 branchless sums) | `uharc/UhaDecode.cpp` (`UhaOpen`, `UhaDecodeSolid`, `UhaApplyFilters`, `UhaExeFilter`, `UhaMmFilter`, `UhaFaxFilter`), `UhaDec0.cpp`, `UhaDec2.cpp`, `UhaDec4_03.cpp`, `UhaDec4_04.cpp`, `UhaDec4_06.cpp`, `UhaDec5.cpp`, `uharc/mktables.py` | `UhaTool.cpp:CUhaTool::Extract`, `OpenArchive/OpenUha.cpp`; VC4 table inflate needs +4096 B output headroom |
| RAR 1.4/1.5/2.0/3.x/5.x (vendored UnRAR 7.3.3; 1.4 uses the `RE~^` mark, no `Rar!` signature: LZSS, Huffman, PPMd-like models, filters, VM) | `unrar/unpack.cpp:Unpack::DoUnpack`, `unpack15.cpp`, `unpack20.cpp`, `unpack30.cpp:Unpack29/AddVMCode`, `unpack50.cpp:Unpack5/ReadTables`, `unrar/model.cpp`, `suballoc.cpp`, `coder.cpp:RangeCoder`, `rarvm.cpp`; API in `unrar/dll.cpp` (`RAROpenArchiveEx`, `RARReadHeaderEx`, `RARProcessFile`) | `Rar3Tool.cpp:CRar3Tool::Extract` (+ `unrar_callback`), `OpenArchive/OpenRar.cpp:COpenRar::FindSub5` (+ `rar5_callback`) |
| StuffIt classic methods 0/1/2/3/5/13/15 (LZW, RLE90, adaptive Huffman, Arsenic: carry-less RC + MTF + inverse BWT + RLE) | `StuffIt.cpp:SitOpen/SitDecodeFork`, `StuffItCodec.cpp` (`SitRle90Decode`, `SitLzwDecode`, `SitHuffmanDecode`, `SitCodeFromLengths`, `SitCrc16`), `Sit13.cpp:Sit13Decode`, `Sit15.cpp:Sit15Decode/s15_inverse_bwt/s15_mtf_decode`, `SitMethod5.cpp:Sit5MethodDecode`, `Sit13Tables.h`, `Sit15Tables.h` | `SitTool.cpp:CSitTool::Extract`, `OpenArchive/OpenSit.cpp` |
| StuffIt 5 banner container + Arsenic | `Sit5Decode.cpp` (`Sit5Open`, `Sit5DecodeFork`, `s5_banner`, `s5_md5_5`), reuses `Sit15.cpp` | `Sit5Tool.cpp:CSit5Tool::Extract`, `OpenArchive/OpenSit5.cpp` |
| StuffItX: stored, Brimstone/PPMd Variant G, modified Deflate, one-byte RC4, x86 E8/E9 filter | `SitxDecode.cpp` (`SitxOpen`, `SitxDecodeEntry`, `sx_parse_catalog`, `sx_decode_packed`, `sx_x86_filter`), `SitxDeflate.cpp:SitxInflate`, `SitxPpmd.cpp:SitxPpmdDecode/DecodeEx` | `SitxTool.cpp:CSitxTool::Extract`, `OpenArchive/OpenSitx.cpp` |
| YZ1 LZ77 + Huffman (v1 and v2 engines; optimized peek/consume/extra table and overlap-safe match copy) | `yz32lib/yzDecode.cxx`, `yz32lib/yz32lib_v1.cpp` (`YZDecodeImage`, `yzFileDecodeV1::DecodeFile`, direct 5-byte `RdPeek32`, `RdConsume(0)`, `DecodeExtra` 12-bit table + `0x7F` helper, `CopyLzMatch`) | `Yz1Tool.cpp:CYz1Tool::Extract`, `OpenArchive/OpenYz1.cpp` |
| ASD 0.1.x LZSS / 0.2.0 LZ77 + dual adaptive Huffman (buffered I/O, 32-bit bit accumulator, 11-bit literal / 8-bit offset LUTs, sorted-leaf builder) | `AsdTool.cpp` (`CAsdTool::Extract20`, `expand_data`, `init_expander`, `Asd20Bits`, `asd20_get`, `asd20_build`, `asd20_build_lut`, `asd20_rescale`, `asd20_flush`) | `AsdTool.cpp:CAsdTool::Extract`, `OpenArchive/OpenAsd.cpp` |
| CompactC LZW + dynamic Huffman tree | `CompactCTool.cpp:CCompactCTool::Extract`, `insert`, `uptree`, `exch` | `CompactCTool.cpp`, `OpenArchive/OpenCompactC.cpp` |
| CompressZ / PackZ LZW tree stream | `complib.cpp` (`lzw_start`, `lzw_read`, `lzw_readonce`, `Z_open/Z_read`, `P_open/P_read`, `read_tree`, `build_tree`) | `CompressZTool.cpp:CCompressZTool::Extract`, `PackzTool.cpp:CPackzTool::Extract` (bounded by `PFILE::orig_len`), listers in `OpenArchive/Open{CompressZ,Packz}.cpp` |
| FREEZE LZ + adaptive Huffman | `FrzTool.cpp:CFrzTool::melt1/melt2/DecodeChar/DecodePosition/StartHuff/reconst/update` | `FrzTool.cpp:CFrzTool::Extract`, `OpenArchive/OpenFrz.cpp` |
| Legacy PKWARE shrink/reduce/implode/explode (ZIP and ALZ) | `ZipTool.cpp:CZipTool::Unshrink/LoadFollowers/Unreduce/Explode/ReadLengths/LoadTree/GenerateTrees/ReverseBits`, `AlzTool.cpp:CAlzTool::Unshrink/Unreduce/Explode/LoadTree` | ZIP methods 1/4-6/10 in `ZipTool.cpp:Extract`; ALZ in `CAlzTool::Extract` |
| aPLib LZ + gamma codes (optimized safe depacker, AP32 header/packed/output CRC validation) | `aPLibTool.cpp:CaPLibTool::aP_depack_safe` (macro-inlined bit/gamma readers, unrolled overlap-safe match copy, R0/last-offset -1 init + overflow guards) | `aPLibTool.cpp:CaPLibTool::Check/Extract`, `OpenArchive/OpenaPLib.cpp` |
| BriefLZ 1.00/1.30 LZ + gamma codes (auto-detected LE/BE headers, 256-entry gamma2 LUT, safe depacker) | `BlzTool.cpp` (`CBlzTool::parse_header`, `get_uint32`, `blz_crc32`, `blz_max_packed_size`, `blz_depack`, `blz_getbit`, `blz_getgamma`), `OpenArchive/OpenBlz.cpp` | `BlzTool.cpp:CBlzTool::Check/Extract`, `OpenArchive/OpenBlz.cpp` |
| Splay encoding (SPL) | `SplTool.cpp:CSplTool::spl_exp/splay/input_bit/spl_init` | `SplTool.cpp:CSplTool::Extract`, `OpenArchive/OpenSpl.cpp` |
| LZX decrunch (standalone Amiga `.lzx`): container/header CRC, data CRC per member, merged groups, empty members, pack modes 0/2, era date mapping | `LzxTool.cpp:CLzxTool::decrunch/extract_normal/extract_store/extract_archive/make_decode_table/crc_calc/read_literal_table/open_output` | `LzxTool.cpp:CLzxTool::Extract`, `OpenArchive/OpenLzx.cpp` (`FindFirst/FindSub` listing) |
| BGA `.gza`/`.bza`: gzip/bzip2/stored member codec + strict header validation, PE-only SFX header scan, bounded temp-stream decode, path sanitizer | `BgaTool.cpp` (`CBgaTool::Check/Extract/FindHeader/ReadHeader/IsCompressed/GzDec/BzDec/NcDec`, `BgaHeaderValid`, `BgaSanitizeName`), `OpenArchive/OpenBga.cpp` (`COpenBga::FindHeader/ReadHeader/FindSub`, `OpenBgaHeaderValid`, `OpenBgaStoredMode`) | `BgaTool.cpp:CBgaTool::Extract`, `OpenArchive/OpenBga.cpp`; shared zlib `gzread` and libbzip2 `BZ2_bzRead` |
| CPT (Compact Pro) RLE + LZH + adaptive Huffman | `CptTool.cpp:CCptTool::cpt_uncompact/cpt_rle_lzh/cpt_readHuff/gethuffbyte/cpt_get6bits` | `CptTool.cpp:CCptTool::Extract`, `OpenArchive/OpenCpt.cpp` |
| Doom `.dz`: chunked Deflate + v3.1 DEM message reconstruction (FitzQuake/Nehahra, expanded messages, literal chunks, legacy v1) | `DzTool.cpp` (`CDzTool::decodeAll`, `init_zlib`, `fp_to_zlbuf`, `read_from_zlib`, `demDecode`, `dem_uncompress`, `dem_uncompress_block`, `demx_*`, `demv1_*`, `dz_global_write`), `OpenDz.cpp` (directory validation) | `DzTool.cpp:CDzTool::Extract`, `OpenArchive/OpenDz.cpp`; per-entry CRC `crc32 ^ 0xffffffff` |
| IMP 1.12: BWT + LZ77 + Huffman + multimedia + E8 filters, solid units, multi-volume join, optional Blowfish (slicing-by-4 CRC, fast copies/filters) | `ImpTool.cpp` (`CImpTool::decomp`, `expand_bwt`, `expand_lz`, `load_hcodes`, `make_decode_tables`, `e8ut_crc_write`, `e8ut_crc_wr16/32`, `ReadImpHead`, `joinVolumes`, `prepareEncrypted`, `DecryptImage`, `encryptedLooksValid`, `get_dir_entry`, `extract_dir`), `ImpTool.h:calc_crc` slicing-by-4 tables | `ImpTool.cpp:CImpTool::Extract`, `OpenArchive/OpenImp.cpp`; Blowfish block core `unsqx/crypt/bf/bf_crypt.c` (`Blowfish_Init/Blowfish_Decrypt`). Listing attributes use official `AHRDS` mapping; extraction masks to valid FILE_ATTRIBUTE bits. |
| ASK/APK LZ + Huffman (hardened validators, bounded directory/open, no foreign-headerless APK misroute) | `AskTool.cpp` (`CAskTool::UnPack_ask`, `UnPack`, `Cut`), `AskFormat.h` (`AskOutputSizeOk`, `AskAskHeaderOk`, `AskApkParseDirectory`), `OpenAsk.cpp`; `tools/askpack.c` (C89 packer) | `AskTool.cpp:CAskTool::Check/Extract`, `OpenArchive/OpenAsk.cpp`; valid AP32 `.apk` still in aPLib provider |
| JAM LZ78 + refiner (May/96; Aug/96 reflection layer; 8 KiB buffered I/O, bulk phrase output) | `JamTool.cpp` (`CJamTool::unjam`, `try_aug96`, `read_code`, `read_bits`, `finish_code`, `write_string`, `shrink`, `jam_fill/flush`, `jam_write_byte/data`, `jam_getc`) | `CJamTool::Extract`; extension `.jam`/`.jam5`/`.jam8`; `OpenArchive/OpenJam.cpp`; `JAM_ENHANCED` ignored |
| Fish/BinHex/UU/XX/MIME/BtoA/MacBinary/shar text encodings | `FishTool.cpp:CFishTool::decode86/decode464924`, `HqxTool.cpp:CHqxTool::GetByteRaw/GetByte/DoDataFork`, `UnixDecoderTool.cpp`, `MimeTool.cpp:CMimeTool::DoData`, `AtoBTool.cpp`, `MacBinTool.cpp:CMacBinTool::doContent`, `SharTool.cpp:CSharTool::Extract` (uudecode heredocs) | Corresponding `Tool.cpp:Extract` and `OpenArchive/Open*.cpp` listers |
| DMG base64 plist `blkx` parse + per-block zlib (no ADC/LZFSE/bzip2 paths) | `DmgTool.cpp` (`base64Decode`, `zlibDecode`, `inflateBlock`, `hfsExpand`), `OpenArchive/OpenDmg.cpp` (same parser, temp-file names only) | `DmgTool.cpp:CDmgTool::Extract` (`DmgTool.cpp:97-136`) |
| ZOO archive parser, long names/dirs, deleted entries, CRC-16 (slicing-by-4) and LZW method 1 | `ZooFormat.cpp` (`ZooFmtReadHeader`, `ZooFmtReadEntry`, `ZooFmtBuildName`, `ZooFmtCrcUpdate`), `ZooTool.cpp` (`ZooDecodeLzw`, `ZooOutCb`) | `CZooTool::Check/Extract`, `OpenArchive/OpenZoo.cpp` |
| ZOO method 2 LZH through the LZH-lineage decoder (output hook for CRC/size, fast match copy, buffered input) | `LzhDecoder2.cpp:CLzhDecoder2::Decode/WriteOut/getbyte`, `ZooTool.cpp:CZooTool::Extract` | `CZooTool::Extract`; shared with ARJ/LZH providers |

## 3. Containers, transforms and filters

| Algorithm | Implemented in | Used by |
|---|---|---|
| 7z container + coder graph (PackInfo/UnPackInfo/SubStreamsInfo/FilesInfo, `kEncodedHeader`, UTF-16LE names, solid folder cache) | `SevenZDecode.cpp:CSevenZ` (`parseHeader`, `readStreamsInfo`, `readPackInfo`, `readFolder`, `readUnpackInfo`, `readSubStreamsInfo`, `readFilesInfo`, `readDigests`, `runCoder`, `decodeFolder`, `decodeEncodedHeader`) | `SevenZTool.cpp:C7zTool::Check/Extract`, `OpenArchive/OpenSevenZ.cpp` |
| Split-archive volume layer: PKZIP multi-volume (`.z01`/`.z02`/.../`.zip`, disk-relative EOCD/central offsets translated) and 7-Zip raw split files (`.001`/`.002`/..., concatenated stream) | `ZipVolume.cpp` (`ZipVolume::Open`, `OpenPlain`, `OpenRawParts`, `Read`, `Seek`, `GetChar`, `ReadEndRecord`, `Translate`, `ParseEocdBuffer`) | `ZipTool.cpp:CZipTool::Check/Extract/ZipCentralSizes`, `OpenArchive/OpenZip.cpp:COpenZip`, `SevenZDecode.cpp:CSevenZ::Open/readPackStream`, `XacRett.cpp:EffectiveArchiveExt` |
| tar container incl. PAX `x`/`g`, old-GNU `'S'` sparse pairs and GNU 1.0 inline maps, 512-byte-aligned data runs, `SetEndOfFile` holes | `TarTool.cpp:CTarTool::Extract/ReadXHeader/ReadSparseOld/ReadSparseMap10/WriteSparseData/TarOpen/TarRead` | All compressed-tar twins in `TarTool.cpp` and listers in `OpenArchive/OpenTar.cpp` |
| cpio newc container (+ compressed delegates through fixed-name temp decode) | `CpioTool.cpp:CCpioTool::DoCpioHeader/ProcessData/CpioOpen/CpioRead/CpioClose` | `CpioTool.cpp` subclasses (gz/Z/bz2/lzma/xz/zst/br), `OpenArchive/OpenCpio.cpp:COpenCpio::SkipBlock` |
| DGC 2-D parity recovery (rows*cols + pages*rows words; fixed-key `"SecureCryptograph"` table) | `DgcDecode.cpp:DgcFindRecovery/DgcRepairRecovery` + `DgcCrypt.cpp` | `.dgcr` archives via `DgcTool.cpp`; `.dgdr` via `DgdDecode.cpp` |
| BlakHole `.bh` container (37-byte records, no central directory, optional 12-byte PKZIP encryption header) | `BlakHoleDecode.cpp` (`BhCheckBuffer`, `BhOpen`, `BhExtract`) | `BlakHoleTool.cpp:CBlakHoleTool::Extract`, `OpenArchive/OpenBlakHole.cpp:COpenBlakHole::FindFirst` |
| WinHKI `.hki` container (ZIP-like local/central/EOCD records, 50-byte chunked data header, per-chunk zlib/bzip2/PPMd var. H, optional FlexCompress ciphers) | `HkiDecode.cpp` (`HkiCheckBuffer`, `HkiOpen`, `HkiExtractMember`), `HkiCrypt.cpp` (`HkiCryptBuffer`, RipeMD-128/256, FlexCompress AES/Blowfish/DES/3TDES/Twofish/Square), `HkiPpmd.cpp` (`HkiPpmdDecode`) | `HkiTool.cpp:CHkiTool::Extract`, `OpenArchive/OpenHki.cpp:COpenHki::set_Find`; shared `unsqx/crypt/bf/bf_crypt.c` Blowfish core, `wzaes/wzaes.c` AES core (+ `iz_aesblk_init_hki256`), zlib inflate/adler32, libbzip2 |
| LGHA/HA `.ha` container (sequential version-2 entries, CPY/ASC/HSC methods; foreign msdos/Unix/unknown machine headers, preserved-case names, `0xFF` tombstones, best-effort special entries) | `HaDecode.cpp` (`HaCheckBuffer`, `haMemZString`, `HaOpen`, `HaExtractMember`, `haExtractSpecial`, `haTimeToDos` standard-time conversion, ASC/HSC arithmetic decoders), `HaTool.cpp`, `OpenArchive/OpenHa.cpp` | `HkiTool`-style provider; shared `zlib/zlib.h` CRC-32 only and `kiutil::localtime32`; no compression dependency added |
| x86 E8/E9 branch filters | `sevenz/Bra86.c`, `SevenZCore.cpp:SevenZBranchDecode`, `EggAzo.cpp`, `SitxDecode.cpp:sx_x86_filter`, `uharc/UhaDecode.cpp:UhaExeFilter`, `ImpTool.cpp:e8ut_crc_write` | 7z coder graph, `EggDecode.cpp:EggArchive::DecodeAzo`, `SitxDecode.cpp:sx_decode_packed`, `UhaTool.cpp`, `ImpTool.cpp` |
| Delta filter | `sevenz/Delta.c:Delta_Init/Delta_Decode`, `DgcDecode.cpp:DgcInverseDelta` | `SevenZCore.cpp:SevenZDeltaDecode` <- `SevenZDecode.cpp:runCoder`; `DgcDecode.cpp:DgcDecodeBlock` |
| RLE90 | `StuffItCodec.cpp:SitRle90Decode` | `StuffIt.cpp:SitDecodeFork`, `Sit13.cpp`, `Sit15.cpp` |
| ar / ISO-9660 / ZAC / QPAK / REZ / JAK splitter (containers with no codec of their own; ZAC is Zaurus ArChiver stored entries) | `ArTool.cpp:CArTool::Extract`, `IsoTool.cpp:CIsoTool::Extract`, `ZacTool.cpp` (stored `D1` entries / v2 checksum), `QPakTool.cpp`, `JakTool.cpp` (combines `1.jak`, `2.jak`, ...), `RezTool.cpp` (CRC read but not verified) | Same files plus `OpenArchive/Open{Ar,Iso,Zac,QPak,Jak,Rez}.cpp`; `tools/zacpack.c` creates v1/v2 test archives |

## 4. Ciphers, key derivation, MACs and hashes

### 4.1 Encryption and decryption

| Algorithm | Implemented in | Used by |
|---|---|---|
| AES-128/192/256 raw block core (`iz_aesblk`; single AES cipher in the DLL) | `wzaes/wzaes.c`: `iz_aesblk_init`, `iz_aesblk_encrypt`, `iz_aesblk_decrypt`, `aes_expand`, `aes_encrypt_core`, `inv_mix_word`; `wzaes/wzaes.h` | `SevenZCore.cpp:SevenZAesDecryptCbc` (7zAES CBC), `unrar/rijndael.cpp:Rijndael::Init/blockDecrypt/blockEncrypt` (RAR3/5 CBC), `unsqx/crypt/aes/aes_c.c:aes_dec_key/aes_dec_blk` (SQX), `wzaes.c:iz_aes_init` (WinZip AES CTR) |
| WinZip AES AE-1/AE-2: PBKDF2-HMAC-SHA1 1000 rounds, AES-CTR from counter 1, 10-byte truncated HMAC-SHA1 over ciphertext | `wzaes/wzaes.c`: `iz_aes_init`, `iz_aes_encrypt`, `iz_aes_decrypt`, `iz_aes_mac_update`, `iz_aes_auth`, `aes_xor`, `pbkdf`, `hm_init/update/finish` | ZIP: `ZipTool.cpp:CZipTool::aes_init` (salt/verifier/auth-tag) and `ZipTool.h:CZipTool::zipread` (CTR hook); EGG: `EggCrypt.cpp:EggDecrypt::Begin/Auth/Ready/Update` |
| 7zAES: SHA-256 KDF over UTF-16LE password + AES-256-CBC in place, no embedded digest | `SevenZCore.cpp` (`SevenZAesDeriveKey`, `SevenZAesDecryptCbc`, `SevenZSha256`), `sevenz/Sha256.c` | `SevenZDecode.cpp` coder case `SZ_AES256` (`0x06F10701`) with `MultiByteToWideChar(CP_ACP,...)`, ~1451-1522 |
| ZipCrypto classic PKWARE stream cipher | `ZipCrypto.cpp`, `ZipCrypto.h`: `ZipCrypto::Init/Decode/DecodeBuffer`, private `Update`, `ZipCrypto::Crc/CrcStep`, `ZipCrcInit` | `ZipTool.cpp:CZipTool::read_init` (bit-3 selects time/CRC; accepts 1- or 2-byte check), `ZipTool.h:zipread`, `AlzTool.cpp:CAlzTool::read_init`, `EggCrypt.cpp:EggDecrypt::Begin/Update`, `BlakHoleDecode.cpp:BhExtract` |
| LEA-128/256 (KS X 3246) CTR, big-endian counter increment from byte 15 | `Lea.cpp`, `Lea.h`: `Lea::SetKey`, `Lea::EncryptBlock` | `EggCrypt.cpp:EggDecrypt::Begin/Auth/Ready/Update` (PBKDF2-HMAC-SHA1, verifier, HMAC) |
| RAR3 AES-CBC (SHA-1 KDF, 0x40000 rounds, 128-bit key + IV) | `unrar/crypt3.cpp:CryptData::SetKey30`, `unrar/rijndael.cpp:Rijndael::Init/blockDecrypt`, `unrar/crypt.cpp:SetCryptKeys/DecryptBlock` | `unrar/rdwrfn.cpp`, `rawread.cpp`, `qopen.cpp`, `arcread.cpp`; password in `Rar3Tool.cpp:unrar_callback`; `-psecret` fixtures `RAR15-PW.RAR`/`RAR20-PW.RAR`/`rar29-pw.rar` |
| RAR5 AES-CBC (PBKDF2-HMAC-SHA256, 256-bit key, hash key, password check, 16-byte IV) | `unrar/crypt5.cpp` (`pbkdf2`, `hmac_sha256`, `CryptData::SetKey50`, `ConvertHashToMAC`), `unrar/sha256.cpp`, `unrar/rijndael.cpp` | `unrar/crypt.cpp:SetCryptKeys`; `unrar/arcread.cpp:753,1100` (PswCheck verification); `-psecret` fixtures `GPLv2-rar5-pw.rar` / `-pw-ef.rar` (encrypted names) |
| RAR 1.5/2.x legacy ciphers (not AES) | `unrar/crypt1.cpp` (`SetKey13`, `Decrypt13`, `SetCmt13Encryption`), `unrar/crypt2.cpp` (`SetKey15`, `Crypt15`, `SetKey20`, `DecryptBlock20`, `UpdKeys20`) | `unrar/crypt.cpp:CryptData::SetCryptKeys/DecryptBlock` |
| SQX AES-128 file data (MD5 of password -> 16-byte key -> 16-byte block loop) | `unsqx/crypt/aes/aes_c.c` (`InitRijndaelDecrypt128`, `RijndaelDecrypt128`, `aes_dec_key`, `aes_dec_blk`) with `unsqx/crypt/md5c.c:GenerateMD5Key` | `unsqx/sqx_dec.c:GetFileKey/DecryptHeader`, `unsqx/arcio.c:131-136`; password `SqxTool.cpp:GetCryptKey` |
| SQX Blowfish encrypted headers | `unsqx/crypt/bf/bf_crypt.c` (`InitBfEncrypt`, `BfDecrypt`, `Blowfish_Decrypt`) with `unsqx/crypt/md5c.c` | `unsqx/sqx_dec.c:DecryptHeader`, password `SqxTool.cpp:GetCryptKey` ; also `ImpTool.cpp:DecryptImage` (CBC/ECB big/little-endian via the same block core) |
| GCA MT keystream cipher (`GflGCACryptograph`; self-inverse XOR stream; `<pw><name>`, `<pw>Header`, `<pw>` keys) | `GcaSDK/gca_crypt.cpp` (`GcaCrypt::setKey/crypt/keystream`, `twist`, `next`, `byte`, `gcaCryptPayloadKey`, `gcaCryptDirKey`, `gcaCryptSolidKey`) | `GcaSDK/gca_arc.cpp:gcaDecryptImage`; `GcaTool.cpp:GcaSpellFromArg`, `OpenArchive/OpenGca.cpp` |
| DGC/DGD XOR keystream with SHA-512 -> MT19937 (39-round stretch; header key `SHA-512(zeros||pw)`, payload key `SHA-512(plaintext header||pw)`) | `DgcCrypt.cpp` (`DgcCrypt::SetKey/SetKeyHeader/SetKeyPayload/Decrypt/Prng`, `DgcSha512`, `DgcMt`) | `DgcDecode.cpp:134-136,269-287,1190-1193`, `DgdDecode.cpp:119-168`, `DgcTool.cpp`, `DgdTool.cpp` |
| JAM key CRC + byte-wise XOR (key bytes `+= i+1`, veil = XOR of key bytes) | `JamTool.cpp` (`jam_keycrc` poly `0x01102100`, `jam_decrypt`, `jam_getc`) | `CJamTool::Extract` (stored bit 0 bypasses cipher; wrong password fails key CRC) |
| YZ1 check byte + 4-byte repeating XOR key (8-bit accumulation is load bearing) | `yz32lib/yz32lib_v1.cpp` (`YzDeriveKey`, `YzApplyPassword`, `V2Bridge::MessINPUT`) | `yz32lib_v1.cpp:LoadArchive` at 948 and 1003, `Yz1Tool.cpp:83,169`, `OpenArchive/OpenYz1.h:30-31` (listing uses `GetPasswordArg`) |
| EGG password encoding (UTF-8 -> CP1252, out-of-range -> `?`; invalid UTF-8 passed through as ANSI) | `EggCrypt.cpp` (`EggPwEncode`, `EggPwEncodeUtf8`, `Cp1252Byte`, `cp1252_hi[]`) | `EggCrypt.cpp:EggDecrypt::Begin`, called from `EggDecode.cpp:EggArchive::DecodeMemberBody` |
| UHARC header + S-box stream ciphers | `uharc/UhaCrypt.cpp` (`UhaHeaderDecrypt`, `UhaSBoxInit`, `UhaSBoxUpdate`, `sbox_crc`) | `uharc/UhaDecode.cpp:244,302,321,562,621,828-855,917`; password gate `UhaTool.cpp:31-85` |
| RC4 (StuffIt 5 / StuffItX password) | `StuffItCodec.cpp:SitRc4Init/SitRc4Apply` | `Sit5Decode.cpp:Sit5Open/Sit5DecodeFork`, `SitxDecode.cpp:SitxDecodeEntry` |
| AE-3 AES-256-GCM (PBKDF2-HMAC-SHA256 + HKDF + GCM; compiled but unused) | `wzaes/ae3_impl.h` (`iz_ae3_init`, `iz_ae3_update`, `iz_ae3_encrypt`, `iz_ae3_decrypt`, `iz_ae3_final`, `ae3_pbkdf`) | No provider; AE-3 is not a ZIP method |

### 4.2 Hashes, MACs, KDFs and integrity checks

| Algorithm | Implemented in | Used by |
|---|---|---|
| SHA-1 (one shared core, MIT-0) | `wzaes/izsha1.c` (`iz_sha1_init/update/finish`, `iz_sha1_block_with_w` exporting W[64..79], `iz_sha1_oneshot`) | `wzaes.c:hm_init/hm_update/hm_finish`, `iz_aes_init` (PBKDF2), `iz_aes_auth`; `EggCrypt.cpp` LEA path via `iz_pbkdf2_hmac_sha1`/`iz_hmac_sha1_*`; `GcaSDK/gca_sha1.cpp:gcaSha1/gcaSha1Hex` (one-shot + lower-case hex) -> `gca_api.cpp:GetSpellFromKeyFile`, `GcaTool.cpp:GcaSpellFromArg`; `unrar/sha1.cpp:SHA1Transform` (RAR3) |
| RAR3 message mutation (non-standard SHA-1 glue, kept in UnRAR) | `unrar/sha1.cpp` (`sha1_init/process/done`; `sha1_process_rar29` writes the 16 last expanded words back into the input with `RawPut4`) | `unrar/crypt3.cpp:CryptData::SetKey30` (0x40000 rounds -> AES key + IV) |
| SHA-256 (one shared core, MIT-0) | `wzaes/xtrsha.c` (`xtr_sha256_init/update/final/block`), `xtrsha.h` | `sevenz/Sha256.c` (`Sha256Prepare`, `Sha256_Init/Update/Final`) -> `SevenZCore.cpp:SevenZAesDeriveKey/SevenZSha256`; `unrar/sha256.cpp` (`sha256_init/process/done/get`) -> `unrar/crypt5.cpp:hmac_sha256/pbkdf2/ConvertHashToMAC`, `unrar/arcread.cpp:753,1100`; `wzaes/ae3_impl.h` HMAC/HKDF wrappers -> `iz_ae3_init` |
| SHA-512 (DGC variant: state emitted low-dword-first per 64-bit word, 16-byte padding length) | `DgcCrypt.cpp` (`DgcSha512::Init/Update/Final/State`, `DgcSha512Hex`) | `DgcCrypt.cpp:SetKey/Prng`, `DgcDecode.cpp:1314`, `DgdTool.cpp:32`, `DgdDecode.cpp:26` |
| BLAKE2sp (RAR5 file hash type) | `unrar/blake2s.cpp`, `blake2sp.cpp`, `blake2s_sse.cpp` | `unrar/hash.cpp:DataHash`, `unrar/crypt5.cpp:ConvertHashToMAC`, `unrar/dll.cpp:343` |
| MD5 | `unsqx/crypt/md5c.c` (`MD5Init/Update/Final`, `GenerateMD5Key`); `Sit5Decode.cpp:s5_md5_5`; BinHex/MacBinary use `HqxTool.cpp:update_crc` / `MacBinTool.cpp:getCRC` | SQX AES/Blowfish keys (`aes_c.c:62`, `bf_crypt.c:464`), StuffIt 5 password check. `MD5Sig[16]` in `IsTool.cpp`/`OpenIs.cpp` is only a stored field |
| PBKDF2-HMAC-SHA1 / HMAC-SHA1 | `wzaes/wzaes.c` (`pbkdf`, `hm_init/update/finish`; public `iz_pbkdf2_hmac_sha1`, `iz_hmac_sha1_init/update/finish`) | `iz_aes_init` (1000 rounds); `EggCrypt.cpp:EggDecrypt::Begin` (LEA path + MAC) |
| PBKDF2-HMAC-SHA256 / HMAC-SHA256 (UnRAR) | `unrar/crypt5.cpp` (`pbkdf2`, `hmac_sha256`) | `CryptData::SetKey50`, `ConvertHashToMAC` |
| CRC-32 (canonical reflected `0xEDB88320`, init/final XOR; zlib core + IMP slicing-by-4) | `zlib/crc32.c` (`crc32`, `crc32_combine*`), `ImpTool.h:calc_crc` (slicing-by-4 table) | `BsaDecode.cpp:214,573,603`, `DgcDecode.cpp:195,387-388,1140,1287`, `QipDecode.cpp:424`, `SitxDecode.cpp:660,787,797`, `AsdTool.cpp:308`, `ZipCrypto::Crc`, `BlakHoleDecode.cpp:BhExtract` (via `ZipCrypto::Crc`), `ImpTool.cpp` (`DecryptImage`, `HeaderCheck`, `get_dir_entry`) |
| CRC-32 local variants (raw table loop, chaining, or no final XOR) | `ZipCrypto.cpp:Crc/CrcStep`, `EggDecode.cpp:EggCrc32`, `GcaSDK/gca_arc.cpp:crc32Local/gcaDirCrc`, `LzDecode.cpp:lz_crc`, `XzDecode.cpp:xzCrc32`, `unsqx/SQXcrc32.c:sqx_crc32`, `pkdcl/pkdcl.c:pkdcl_crc32` | ZIP/ALZ/ZipCrypto, EGG block CRC, GCA3 directory CRC, lzip, XZ check type 1, SQX header CRC (no final XOR), ZIP DCL m10 |
| CRC64-ECMA (reflected `0xC96C5795D7870F42`, bitwise) | `XzDecode.cpp:xzCrc64` | XZ check type 4 via `XzDecodeStream`; ZIP m95, standalone `.xz`, `.tar.xz`/`.cpio.xz` |
| CRC-16/ARC (poly `0xA001`, init 0, no final XOR) | `LzhTool.h`/`OpenArchive/OpenLzh.h` (`UpdateCRC`, `crctable[]`), `StuffItCodec.cpp:SitCrc16` | `LzhTool.cpp:289`, `OpenArchive/OpenLzh.cpp:240`, `StuffIt.cpp:84,191`, `Sit5Decode.cpp:375` |
| Other CRC-16 variants (CCITT/XMODEM for LBR; init `0xffff` + final XOR for ISH; custom carry-less for Quantum) | `LbrTool.cpp:LbrCrcUpdate`, `IshTool.cpp`/`OpenArchive/OpenIsh.cpp:crc16`, `QuantumDecode.cpp:quantum_crc16` | `LbrTool.cpp:8-23,906,980-1001`, `IshTool.cpp:164-404`, `QuantumDecode.cpp:108-111,337,386,409,434,468` |
| Byte-sum / XOR checks | `AinTool.cpp:AinSum`, `BsaDecode.cpp:bsa_bytesum`, `LbrTool.cpp` rolling sums, `yz32lib_v1.cpp:YzDeriveKey` check byte | `AinTool.cpp:14-16,140,206`, `BsaDecode.cpp:42-43,580,608`, `LbrTool.cpp:256-287,368,407-415,770-860`, YZ1 header parse |
| Adler-32 | `zlib/adler32.c` | zlib/gzip inflate verification path |

Shared password plumbing: `Tool.cpp` stores `-p<password>` in
`CTool::m_pPassArg`; `GetPassword()` returns it without a dialog and
`GetPasswordArg()` never prompts. `-p#<file>` key files are hashed by
`GcaSDK/gca_api.cpp:GetSpellFromKeyFile` (SHA-1 hex) and
`DgcDecode.cpp:DgcPasswordFromArg` / `DgdTool.cpp:DgdPasswordFromArg`
(SHA-512 hex); `-p##text` is the literal escape. The modal password prompt
(`PassProc`) cancels on `WM_COMMAND IDCANCEL`, `WM_CLOSE` and
`WM_SYSCOMMAND SC_CLOSE`; `GetPassword()` clears `m_pPass` before
`DialogBoxParam` and returns an allocated empty string on non-`IDOK`.
A per-operation cancel latch (cleared by `SetPasswordArg()` at every
`XacRett()` call) makes subsequent prompts in the same operation return
empty without reopening; a new top-level call prompts again.

## 5. Tracked but not compiled, or unreachable

| Implementation | Status |
|---|---|
| `sevenz/Aes.c` | Tracked; no build unit (only `sevenz/Aes.h` is listed in `XacRett.dsp`). 7zAES uses `wzaes`' `iz_aesblk` instead |
| `unsqx/crypt/aes/aescrypt.c`, `aeskey.c`, `aestab.c` | Tracked for provenance; removed from `.dsp`/makefiles when the SQX AES glue moved to `iz_aesblk`. `aestab.c` had a DEC Alpha C1056 macro-expansion workaround, now unnecessary |
| `RarTool.cpp` | Compiled but dead: `RAR_3X` is defined at `XacRett.cpp:20`, so `CRar3Tool` is the live RAR provider |
| `CJc1Tool` | Registered only inside `#ifndef _DEBUG` (`XacRett.cpp:691-695`): live in release builds, absent in debug builds |
| `CPmdTool` | Commented out at `XacRett.cpp:696`; PMD is not claimed (type 0 / UNKNOWN is correct) |
| `AlzTool.cpp` old `BLZ`/`size_len` parser | Remains in the file but is unreachable; ALZ 8.0 uses `AlzDecode.cpp:AlzChain` |
| `pkdcl/pkdcl.c` `pkdcl_implode`/`pkdcl_implode_ex`, `ZData/zdata.c:ZDataCompress` | Encoder-side entry points exist in tracked source but no DLL caller; `ZDataCompress` is an intentional stub returning -1 |
| zlib compression and libbzip2 compression sources | Stripped by `NO_GZCOMPRESS` / `XACRETT_BZ_COMPRESSION`; only the read side is built |
| `wzaes/ae3_impl.h` | Compiled into `wzaes.c` but not wired to any provider (AE-3 is not a ZIP method) |

Coverage caveats: `CPitTool`, `CDzTool`, `CImpTool` methods 1/3
and `CFishTool` have no authentic tracked fixture; DZ is verified against
the TEMP `dzip-selftest`/`dzip-fuzz` reference corpora, and ASK/APK against
`tools/askpack.c` generated fixtures (no authentic sample; also
crash-hardened). `CBooTool` keeps its documented two-byte tail difference.
`CDmgTool` implements only the base64-plist + zlib path. `CSitxTool` refuses
recovery/redundancy tails; the authentic `freshDragInstall.img.sitx` is no
longer in the workarea.

## 6. Provenance notes

- `wzaes/` is public domain (wzaes.c) and MIT-0 (izsha1.c / AE-3 shims); the
  shared `iz_aesblk` core is in the public-domain `wzaes.c`.
- `zlib` 1.2.13 and `libbzip2` 1.0.8 read sides; `zstd` 1.5.6 decoder subset
  with a clean-room `xxhash64.h`; `brotli` 1.2.0 decoder subset with a
  reproducible dictionary blob (`brotli/common/mkdictionary.py`).
- `ppmd8/`, `lzma/`, `sevenz/` and `pkdcl/` are permissive/public-domain cores;
  `unrar/` 7.2.7 is vendored and rebuilt as `UnRAR.lib` (headers or sources
  there require a lib rebuild before the DLL sees the change).
- `SitxPpmd.cpp/.h` is a **rearchitected** implementation of XADMaster PPMd
  Variant G / Brimstone (reference-derived constants, not clean-room); see
  `StuffIt/NOTICE`. No XADMaster source is vendored.
- `uharc/mktables.py` and `brotli/common/mkdictionary.py` regenerate the
  compressed static tables from pristine tracked sources; the static-table
  audit found no other large table worth compressing. `uharc/mktables.py`
  reproduces all eight generated units byte-for-byte; only cores 3/4 carry
  the CL 10.x off->on `/Od` boundary and table wrappers use +4096 B inflate
  output headroom on VC4.
- `DzTool.cpp` adapts the workarea `dzip` v3.1 decoder reference (no
  reference minizlib vendored; shared tree zlib is used); `tools/askpack.c`
  is an in-tree C89 Neo_ASK packer and `AskFormat.h` holds shared validators.
- `BgaTool.cpp` / `OpenArchive/OpenBga.cpp` validation, PE SFX scan and
  extraction hardening follow the workarea `bga32` reference (Bga32.dll
  0.37 reconstruction); its zlib/bzip2 updates are already covered by the
  tree's zlib 1.2.13 / bzip2 1.0.8 and no reference source is vendored.
- `HaDecode.cpp` / `HaTool.cpp` foreign `.ha` support follows the workarea
  `lgha` reference (commit `2fa4288`): flexible machine headers, tombstones,
  preserved-case names, standard timestamps and special-entry fallbacks; no
  lgha source is vendored.
- `LzhTool.cpp` / `OpenArchive/OpenLzh.cpp` detect LHARK level-1 `-lh7-`
  (OS byte `0x20`) and dispatch it to the already-vendored
  `lhasa/lk7_decoder.c` as `-lk7-`, following `lhasa`'s `lha_file_header.c` rule; no new lhasa source was needed.
