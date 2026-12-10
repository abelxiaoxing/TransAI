#!/usr/bin/env bash
#
# Fetches the PP-OCR models used by the bundled OCR backend into
# res/ocr/models (git-ignored: they are ~13 MB of binary weights).
#
#   ./scripts/fetch_ocr_models.sh
#
# Source: RapidOcrNcnn 1.2.0 release archive (Apache-2.0; the models are
# PaddleOCR's PP-OCRv3 mobile det/rec exported to ncnn). Only the detection,
# recognition and dictionary files are extracted — the angle classifier is not
# used by TransAI (screenshot text is horizontal), which keeps ~0.5 MB and one
# inference per line out of the picture.
#
# The extracted files are verified against pinned SHA256 digests, so a
# corrupted or substituted download fails loudly instead of silently degrading
# recognition quality.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
DEST_DIR="${1:-$ROOT_DIR/res/ocr/models}"

ARCHIVE_URL="https://github.com/RapidAI/RapidOcrNcnn/releases/download/1.2.0/Project_RapidOcrNcnn-1.2.0.7z"
ARCHIVE_SHA256="73f3b8d4d819cb0482ec21e3e232100844250dbff440f1bb47adbe3e94c056f5"
ARCHIVE_PREFIX="Project_RapidOcrNcnn-1.2.0/models"

# Use the same five pinned digests for downloads and staged installs. The
# separate archive checksum below also checks the download before extraction.
verify_files() {
    cmake -DTRANSAI_OCR_MODEL_DIR="$DEST_DIR" -P "$SCRIPT_DIR/verify-ocr-models.cmake"
}

if verify_files >/dev/null 2>&1; then
    echo "OCR models verified in $DEST_DIR"
    exit 0
fi

extractor=""
for candidate in 7z 7za 7zr; do
    if command -v "$candidate" >/dev/null 2>&1; then
        extractor="$candidate"
        break
    fi
done
if [[ -z "$extractor" ]]; then
    echo "error: no 7-Zip extractor found (install p7zip or 7zip)" >&2
    exit 1
fi

mkdir -p "$DEST_DIR"
tmp_dir="$(mktemp -d)"
trap 'rm -rf "$tmp_dir"' EXIT

echo "Downloading RapidOcrNcnn 1.2.0 model archive (~69 MB)..."
curl -L --fail --retry 3 -o "$tmp_dir/models.7z" "$ARCHIVE_URL"

echo "Verifying archive checksum..."
echo "$ARCHIVE_SHA256  $tmp_dir/models.7z" | sha256sum -c -

echo "Extracting models..."
"$extractor" e -y -o"$DEST_DIR" "$tmp_dir/models.7z" "$ARCHIVE_PREFIX/*" >/dev/null

# The archive also carries the angle classifier, which TransAI does not use.
rm -f "$DEST_DIR/ch_ppocr_mobile_v2.0_cls_infer.param" \
      "$DEST_DIR/ch_ppocr_mobile_v2.0_cls_infer.bin" \
      "$DEST_DIR/README.md"

verify_files
du -sh "$DEST_DIR"
