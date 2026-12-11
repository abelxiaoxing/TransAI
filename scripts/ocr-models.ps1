# Copy only the files consumed by OcrModelLocator. Digests live in CMake so
# fetch, install, Windows packaging and extracted-archive checks cannot diverge.
$script:OcrModelFiles = @(
    'ch_PP-OCRv3_det_infer.param', 'ch_PP-OCRv3_det_infer.bin',
    'ch_PP-OCRv3_rec_infer.param', 'ch_PP-OCRv3_rec_infer.bin',
    'ppocr_keys_v1.txt'
)

function Assert-OcrModelsPresent {
    param([string] $ModelDir = (Join-Path (Get-Location) 'res/ocr/models'))
    cmake "-DTRANSAI_OCR_MODEL_DIR=$ModelDir" -P "$PSScriptRoot/verify-ocr-models.cmake"
    if ($LASTEXITCODE -ne 0) { throw "OCR model verification failed for $ModelDir (cmake: $LASTEXITCODE)" }
}

function Copy-OcrModelsTo {
    param(
        [Parameter(Mandatory)][string] $Destination,
        [string] $ModelDir = (Join-Path (Get-Location) 'res/ocr/models')
    )
    New-Item -ItemType Directory -Force $Destination | Out-Null
    foreach ($name in $script:OcrModelFiles) {
        Copy-Item -LiteralPath (Join-Path $ModelDir $name) -Destination $Destination -ErrorAction Stop
    }
    Assert-OcrModelsPresent $Destination
}
