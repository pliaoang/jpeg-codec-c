"""Create the README comparison figure from the original and decoded BMPs.

Usage: python scripts/make_figures.py data/astronaut.bmp out/QRes3b.bmp docs/figures/comparison.png
"""
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from PIL import Image


def psnr(a: np.ndarray, b: np.ndarray) -> float:
    mse = np.mean((a.astype(np.float64) - b.astype(np.float64)) ** 2)
    return 10 * np.log10(255.0**2 / mse)


def main(orig_path: str, dec_path: str, out_path: str) -> None:
    orig = np.asarray(Image.open(orig_path).convert("RGB"))
    dec = np.asarray(Image.open(dec_path).convert("RGB"))
    err = np.abs(orig.astype(np.int16) - dec.astype(np.int16)).mean(axis=2)

    y0, x0, s = 60, 180, 96  # zoom window (face / helmet edge)
    crop = (slice(y0, y0 + s), slice(x0, x0 + s))

    fig, ax = plt.subplots(1, 4, figsize=(16, 4.4))
    ax[0].imshow(orig)
    ax[0].add_patch(plt.Rectangle((x0, y0), s, s, fill=False, ec="yellow", lw=1.5))
    ax[0].set_title("Original (512×512, 24-bit BMP)")
    ax[1].imshow(dec)
    ax[1].set_title(f"Decoded  (PSNR {psnr(orig, dec):.2f} dB)")
    ax[2].imshow(np.concatenate([orig[crop], dec[crop]], axis=1), interpolation="nearest")
    ax[2].set_title("Zoom: original | decoded")
    im = ax[3].imshow(err, cmap="magma", vmin=0, vmax=30)
    ax[3].set_title("|error| (mean over RGB)")
    fig.colorbar(im, ax=ax[3], fraction=0.046)
    for a in ax:
        a.axis("off")
    fig.tight_layout()
    fig.savefig(out_path, dpi=110)
    print(f"saved {out_path}, PSNR = {psnr(orig, dec):.2f} dB")


if __name__ == "__main__":
    main(*sys.argv[1:4])
