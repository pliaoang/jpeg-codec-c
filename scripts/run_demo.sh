#!/usr/bin/env bash
# Run every encoder/decoder mode on one BMP and verify the results.
# Usage: bash scripts/run_demo.sh [input.bmp]   (default: data/astronaut.bmp)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IN="$(cd "$(dirname "${1:-$ROOT/data/astronaut.bmp}")" && pwd)/$(basename "${1:-$ROOT/data/astronaut.bmp}")"
ENC="$ROOT/encoder"; DEC="$ROOT/decoder"
OUT="$ROOT/out"; mkdir -p "$OUT"; cd "$OUT"

echo "== Mode 0: BMP read/write round trip"
"$ENC" 0 "$IN" R.txt G.txt B.txt dim.txt
"$DEC" 0 Res0.bmp R.txt G.txt B.txt dim.txt
cmp -i 54 "$IN" Res0.bmp && echo "   pixel data identical to input"

echo "== Mode 1: DCT + quantization (per-frequency SQNR)"
"$ENC" 1 "$IN" Qt_Y.txt Qt_Cb.txt Qt_Cr.txt dim.txt qF_Y.raw qF_Cb.raw qF_Cr.raw eF_Y.raw eF_Cb.raw eF_Cr.raw > mode1_sqnr.log
"$DEC" 1 QRes1a.bmp "$IN" Qt_Y.txt Qt_Cb.txt Qt_Cr.txt dim.txt qF_Y.raw qF_Cb.raw qF_Cr.raw | tail -4
"$DEC" 1 Res1b.bmp Qt_Y.txt Qt_Cb.txt Qt_Cr.txt dim.txt qF_Y.raw qF_Cb.raw qF_Cr.raw eF_Y.raw eF_Cb.raw eF_Cr.raw
cmp -i 54 "$IN" Res1b.bmp && echo "   quantized coefficients + quantization error reconstruct the input exactly"

echo "== Mode 2: DPCM (DC) + run-length (AC)"
"$ENC" 2 "$IN" ascii rle_code.txt > /dev/null
"$ENC" 2 "$IN" binary rle_code.bin | tail -5
"$DEC" 2 QRes2a.bmp ascii rle_code.txt
"$DEC" 2 QRes2b.bmp binary rle_code.bin

echo "== Mode 3: + Huffman coding (4 code tables)"
"$ENC" 3 "$IN" ascii codebook.txt huffman_code.txt > /dev/null
"$ENC" 3 "$IN" binary codebook.txt huffman_code.bin | tail -2
"$DEC" 3 QRes3a.bmp ascii codebook.txt huffman_code.txt
"$DEC" 3 QRes3b.bmp binary codebook.txt huffman_code.bin

echo "== Entropy coding must be lossless"
for f in QRes2a QRes2b QRes3a QRes3b; do
    cmp QRes1a.bmp "$f.bmp" && echo "   $f.bmp == QRes1a.bmp"
done
echo "== Sizes"
ls -l "$IN" rle_code.bin huffman_code.bin | awk '{printf "   %10d  %s\n", $5, $NF}'
