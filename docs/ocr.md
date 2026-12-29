# 截图 OCR

Linux 和 Windows 默认使用内置 RapidOCR 后端：PP-OCRv3 mobile 检测与识别模型在进程内通过 ncnn 运行。macOS 使用系统 Vision 框架；显式关闭内置后端时可回退到 tesseract CLI。

## 模型

Windows 发布包已包含模型，不需要另行下载。**从源码构建**时，模型默认放在 `res/ocr/models/`，约 13 MB，不提交到 Git。在 Bash（Windows 用 Git Bash，需能找到 CMake 和 7-Zip）中执行：

```bash
./scripts/fetch_ocr_models.sh
```

脚本下载 RapidOcrNcnn 1.2.0 发布包，校验归档和五个模型文件的 SHA256 后才会安装。也可以把目标目录作为第一个参数传给脚本。

模型定位顺序如下：

1. `TRANSAI_OCR_MODEL_DIR` 指定的目录；
2. 可执行文件旁的 `ocr/models`；
3. Linux 安装布局下的 `share/TransAI/ocr/models`；
4. 开发构建使用的源码树目录。

## 构建

普通构建需要 Qt 6.9+、CMake 3.16+ 和 C++17 编译器：

```bash
cmake -S . -B build -D CMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

内置 OCR 的相关选项：

- `-DTRANSAI_BUNDLED_OCR=OFF`：关闭 ncnn 后端，使用 tesseract CLI 回退。
- `-DTRANSAI_OCR_FETCH_NCNN=OFF`：不通过 FetchContent 下载 ncnn，只使用系统中可发现的 ncnn。
- `-DTRANSAI_OCR_MODEL_DIR=/path/to/models`：指定模型目录。
- `-DTRANSAI_OCR_NCNN_ISA=portable|full|avx-only`：选择 x86-64 SIMD 配置，默认是 `portable`。
- `-DTRANSAI_SKIP_OCR_MODELS=ON`：允许安装时跳过模型。此时 OCR 不可用，适合明确只需要非 OCR 功能的场景。

ncnn 使用 CPU 推理。检测和识别依赖 OpenMP 并行；找不到 OpenMP 时构建仍可继续，但识别会退化为单线程并打印警告。

## 发布

Linux 安装脚本会在安装前验证模型：

```bash
./build_install.sh
```

Windows 发布脚本把模型复制到 `ocr/models`，并在可执行文件需要时复制 OpenMP 运行时。发布包还必须包含 `licenses/` 中的第三方许可文本；详情见 [第三方许可说明](../THIRD-PARTY-NOTICES.md)。

## 运行行为

截图翻译可以选择 `auto`、`vision` 或 `ocr`。`auto` 会在截图模型支持视觉输入时优先使用 Vision，否则使用可用的 OCR 后端。

`Alt+F` 或 `TransAI --extract-text` 是独立的仅识字入口，无论截图翻译模式如何都只使用本地 OCR，不调用视觉或文本接口、不读写翻译历史。识别成功后将保留内部换行的文本复制到系统剪贴板并显示在可编辑输入框中；空结果、失败或取消不覆盖剪贴板。编辑后按 `Ctrl+Enter` 才提交文本翻译。

OCR 识别按视觉行组装文本，截图翻译任务会再交给翻译服务。识别过程在工作线程运行；取消操作会丢弃本次结果，但不会强制中断已经开始的 ncnn 推理。模型缺失或加载失败会通过 `ocrEngine` 报告为不可用，QML 会显示错误而不是一直停在识别状态。

## 已知限制

- 只处理轴对齐文本框；斜排和倒置文字的质量会下降。
- 检测长边和识别宽度有上限，超大截图中的小字可能漏检。
- PP-OCRv3 mobile 对拉丁字母的 `I` / `l` 等混淆仍可能出现。
- 行重组是几何启发式；紧凑表格、多栏排版和竖排文字不在主要设计目标内。
- OCR 一次返回整张图的结果，没有逐行进度。

相关实现位于 `src/ocr/`，纯文本后处理测试位于 `tests/tst_ocrpostprocess.cpp`，内置引擎测试位于 `tests/tst_rapidocr.cpp`。
