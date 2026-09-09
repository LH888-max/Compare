import argparse
import json
from pathlib import Path

from PIL import Image, ImageChops, ImageEnhance, ImageStat


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("reference", type=Path)
    parser.add_argument("actual", type=Path)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--reference-scale", type=float, default=1.0)
    parser.add_argument("--name-suffix", default="100")
    args = parser.parse_args()

    reference = Image.open(args.reference).convert("RGB")
    reference_original_size = reference.size
    if args.reference_scale != 1.0:
        reference = reference.resize(
            (
                round(reference.width * args.reference_scale),
                round(reference.height * args.reference_scale),
            ),
            Image.Resampling.NEAREST,
        )
    actual = Image.open(args.actual).convert("RGB")
    if reference.size != actual.size:
        raise SystemExit(
            f"image sizes differ: reference={reference.size}, actual={actual.size}"
        )

    args.output_dir.mkdir(parents=True, exist_ok=True)
    overlay = Image.blend(reference, actual, 0.5)
    raw_difference = ImageChops.difference(reference, actual)
    amplified_difference = ImageEnhance.Contrast(raw_difference).enhance(4.0)
    overlay.save(
        args.output_dir / f"V3.34_TEXT_COMPARE_OVERLAY_{args.name_suffix}.png"
    )
    amplified_difference.save(
        args.output_dir / f"V3.34_TEXT_COMPARE_DIFF_{args.name_suffix}.png"
    )

    statistics = ImageStat.Stat(raw_difference)
    pixels = reference.width * reference.height
    changed_pixels = sum(
        1 for red, green, blue in raw_difference.get_flattened_data()
        if red != 0 or green != 0 or blue != 0
    )
    report = {
        "reference": str(args.reference),
        "reference_original_size": {
            "width": reference_original_size[0],
            "height": reference_original_size[1],
        },
        "reference_scale": args.reference_scale,
        "actual": str(args.actual),
        "size": {"width": reference.width, "height": reference.height},
        "mean_absolute_channel_difference": statistics.mean,
        "changed_pixels": changed_pixels,
        "changed_pixel_ratio": changed_pixels / pixels,
        "note": "Pixel totals include expected theme, text, font and fixture-content differences.",
    }
    (args.output_dir / f"V3.34_TEXT_COMPARE_IMAGE_DIFF_{args.name_suffix}.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )


if __name__ == "__main__":
    main()
