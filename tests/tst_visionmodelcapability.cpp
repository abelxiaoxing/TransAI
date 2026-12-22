#include <QtTest>

#include "vision/VisionModelCapability.h"

class TestVisionModelCapability : public QObject
{
    Q_OBJECT

private slots:
    void routeDecisionMatrix();
    void cacheKeyNormalization();
};

void TestVisionModelCapability::routeDecisionMatrix()
{
    using VisionModelCapability::LearnedSupport;
    using VisionModelCapability::ScreenshotRoute;
    using VisionModelCapability::decideScreenshotRoute;

    // Explicit modes always win over learned capabilities.
    QCOMPARE(decideScreenshotRoute("vision", LearnedSupport::Unsupported, true),
             ScreenshotRoute::VisionOnly);
    QCOMPARE(decideScreenshotRoute("vision", LearnedSupport::Unknown, false),
             ScreenshotRoute::VisionOnly);
    QCOMPARE(decideScreenshotRoute("ocr", LearnedSupport::Supported, true),
             ScreenshotRoute::OcrOnly);
    QCOMPARE(decideScreenshotRoute("ocr", LearnedSupport::Unknown, false),
             ScreenshotRoute::OcrOnly);

    // Auto mode: never guesses from model names.
    // - Unknown or Supported tries vision first (with OCR fallback when available).
    // - Previously learned Unsupported jumps straight to OCR when available.
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Unknown, true),
             ScreenshotRoute::VisionWithOcrFallback);
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Unknown, false),
             ScreenshotRoute::VisionOnly);
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Supported, true),
             ScreenshotRoute::VisionWithOcrFallback);
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Supported, false),
             ScreenshotRoute::VisionOnly);
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Unsupported, true),
             ScreenshotRoute::OcrOnly);
    QCOMPARE(decideScreenshotRoute("auto", LearnedSupport::Unsupported, false),
             ScreenshotRoute::VisionOnly);
}

void TestVisionModelCapability::cacheKeyNormalization()
{
    const QString expected = VisionModelCapability::cacheKey("openai", "https://api.example.com", "localmodel");
    QCOMPARE(VisionModelCapability::cacheKey("OpenAI", "https://api.example.com/v1///", " LocalModel "), expected);
    QCOMPARE(VisionModelCapability::cacheKey("openai", "https://api.example.com/v1", "localmodel"), expected);
    QCOMPARE(VisionModelCapability::cacheKey("openai", "https://api.example.com/v1/chat/completions", "localmodel"), expected);
    QCOMPARE(VisionModelCapability::cacheKey("ollama", "http://127.0.0.1:11434/api/tags", "qwen"),
             VisionModelCapability::cacheKey("ollama", "http://127.0.0.1:11434", "qwen"));
    QVERIFY(expected.startsWith(VisionModelCapability::serverKeyPrefix("OpenAI", "https://api.example.com/v1")));
    QVERIFY(VisionModelCapability::cacheKey("openai", "https://api.example.com", "   ").isEmpty());
}

QTEST_MAIN(TestVisionModelCapability)
#include "tst_visionmodelcapability.moc"
