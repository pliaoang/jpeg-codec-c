# jpeg-codec-c — a JPEG-style image codec written from scratch in C

> **Course:** Multimedia Signal Processing (U3229), National Taipei University, Fall 2022  |  Individual project

A baseline-JPEG-style encoder and decoder written in plain C with **no image or compression libraries**: BMP I/O, RGB→YCbCr, 8×8 2-D DCT, quantization, zig-zag scan, DPCM for DC, run-length coding for AC, Huffman coding with four code tables, and bit packing into a binary file. The decoder reverses every step.

On a 4032×3024 photo the bitstream is **1.57 % of the raw 24-bit BMP** (≈ 64:1) with **35.8 / 35.4 / 33.9 dB SQNR** on R / G / B, and the entropy-coding stages are verified to be bit-exact lossless.

![Original vs. decoded](docs/figures/comparison.png)

## Overview

The goal was to understand every stage of a transform codec by implementing it by hand rather than calling `libjpeg` or OpenCV. The program is split into four modes so that each stage can be inspected and verified on its own:

| Mode | Encoder output | Decoder output | What it verifies |
|---|---|---|---|
| 0 | R/G/B text dumps + image size | BMP | BMP parsing and writing |
| 1 | quantization tables, quantized coefficients `qF`, quantization error `eF`, per-frequency SQNR | BMP (+ SQNR) | DCT / quantization and where the loss happens |
| 2 | DPCM + RLE symbols (ASCII or binary) + compression ratio | BMP | DC/AC symbol coding |
| 3 | Huffman bitstream (ASCII or binary) + 4 code books + average code length | BMP | full pipeline |

## Method

```mermaid
flowchart LR
    A[BMP] --> B[RGB → YCbCr]
    B --> C[8×8 blocks<br/>level shift −128]
    C --> D[2-D DCT]
    D --> E[Quantize<br/>JPEG Annex K tables]
    E --> F[Zig-zag]
    F --> G[DC: DPCM]
    F --> H[AC: run-length]
    G --> I[Huffman<br/>DC-Y / DC-CbCr / AC-Y / AC-CbCr]
    H --> I
    I --> J[Bit packing<br/>56-byte header]
```

1. **Color transform.** BT.601 full-range RGB→YCbCr (as in JFIF), so luminance and chrominance can be quantized differently.
2. **2-D DCT.** The 64 cosine basis images are precomputed once; each 8×8 block (after subtracting 128) is projected onto them. Energy compacts into a few low-frequency coefficients.
3. **Quantization** with the standard luminance / chrominance tables — the only lossy step. Mode 1 reports the SQNR of every frequency position: on the test photo the luma DC keeps 39.3 dB while high frequencies drop to ≈ 0 dB, i.e. they are quantized to zero, which is where the compression comes from.
4. **Zig-zag + DPCM + RLE.** Zig-zag orders coefficients from low to high frequency so trailing zeros cluster; DC values are coded as differences from the neighbouring block; AC values become `(zero-run, value)` pairs terminated by an end-of-block `(0, 0)`.
5. **Huffman coding.** Symbol frequencies are counted, a Huffman tree is built for each of the four tables, and codes are read off by tree traversal. The encoder writes the symbol frequencies (`codebook_*.txt`); the decoder rebuilds *the identical tree* from them with the same deterministic procedure and decodes the prefix code bit by bit.
6. **Bit packing.** Codes are packed 8 bits per byte behind a 56-byte header (image size, code lengths, decoded lengths).

## Results

| | Test photo (4032×3024, 36.6 MB BMP)* | `data/astronaut.bmp` (512×512, 768 KB) |
|---|---|---|
| DPCM + RLE only | 6.38 % of raw | 14.21 % of raw |
| + Huffman (full pipeline) | **1.57 %** of raw | **4.74 %** of raw (37,284 B) |
| Average Huffman code length | 1.84 bits/symbol | 2.76 bits/symbol |
| Decoded SQNR (R / G / B) | 35.8 / 35.4 / 33.9 dB | 29.6 / 28.3 / 25.8 dB |
| Entropy coding lossless? | ✅ mode 2/3 output `cmp`-identical to mode 1 | ✅ |

\* The original photo is personal and is not included in the repository; the astronaut image (NASA, public domain, via scikit-image) is a smaller, more detailed substitute.

Consistency check: RLE stores each symbol in 8 bits, Huffman needs 1.84 bits on average, and 8 / 1.84 ≈ 4.3 — close to the measured ratio 6.38 % / 1.57 % ≈ 4.1.

## Usage

Requires a C compiler (GCC/Clang, or MSYS2 on Windows) and `make`.

```bash
make            # builds ./encoder and ./decoder
make demo       # runs every mode on data/astronaut.bmp and checks the results
```

Run a single mode by hand:

```bash
./encoder 3 data/astronaut.bmp binary codebook.txt huffman_code.bin
./decoder 3 decoded.bmp       binary codebook.txt huffman_code.bin
```

Full argument lists for every mode are in [`scripts/run_demo.sh`](scripts/run_demo.sh). The comparison figure is produced by `python scripts/make_figures.py data/astronaut.bmp out/QRes3b.bmp docs/figures/comparison.png` (needs `numpy`, `pillow`, `matplotlib`).

**Input requirements:** uncompressed 24-bit BMP whose width and height are multiples of 8.

## Project Structure

```
src/encoder.c         encoder (BMP → coefficients / RLE / Huffman bitstream)
src/decoder.c         decoder (inverse of every stage, SQNR report)
scripts/run_demo.sh   runs all modes and verifies losslessness with cmp
scripts/make_figures.py
data/astronaut.bmp    test image
docs/figures/         README figures
```

## License

MIT — see [LICENSE](LICENSE).
