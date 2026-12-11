# License texts shipped with TransAI

Linux installs and Windows ZIPs carry the texts in `licenses/`. On macOS the
Qt and QHotkey license texts and `THIRD-PARTY-NOTICES.md` are inside the app at
`Contents/Resources/licenses/`; system Vision replaces the bundled OCR stack.
The notices explain which components and obligations apply.

| File | Covers |
|---|---|
| `QHotkey-BSD-3-Clause.txt` | QHotkey 1.5.0, vendored in `lib/QHotkey-1.5.0/` (note: upstream switched to MIT *after* 1.5.0 — the text below is the one that applies to the vendored tag) |
| `ncnn-BSD-3-Clause.txt` | ncnn, fetched by CMake at the pinned `TRANSAI_NCNN_GIT_TAG` |
| `PP-OCR-Apache-2.0.txt` | PP-OCRv3 weights redistributed by RapidOCR, fetched by `scripts/fetch_ocr_models.sh` |
| `Qt-LGPL-3.0.txt`, `GPL-3.0.txt` | Qt 6 shared libraries (LGPL-3.0 incorporates GPL-3.0 by reference) |
| `GCC-Runtime-Library-Exception-3.1.txt` | The OpenMP runtime shipped with the Windows zip (`libgomp-1.dll`, GPL-3.0-with-GCC-exception-3.1) — linked by ncnn's OpenMP kernels in the bundled OCR backend |

When a dependency is added or its pin changes, refresh the corresponding file
here — the texts are vendored on purpose so packaging never needs the network and
a release cannot silently ship without them.
