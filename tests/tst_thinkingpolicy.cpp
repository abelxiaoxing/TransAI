#include <QtTest>

#include "providers/ThinkingPolicy.h"

class TestThinkingPolicy : public QObject
{
    Q_OBJECT
private slots:
    void requestParameters_data()
    {
        QTest::addColumn<QString>("provider");
        QTest::addColumn<QString>("host");
        QTest::addColumn<QString>("model");
        QTest::addColumn<QJsonObject>("parameters");
        QTest::addColumn<bool>("tag");
        const QString api = "openai";
        const QString direct = "https://api.openai.com";
        const QString router = "https://openrouter.ai/api/v1";
        const QJsonObject none{{"reasoning_effort", "none"}};
        const QJsonObject low{{"reasoning_effort", "low"}};
        const QJsonObject minimal{{"reasoning_effort", "minimal"}};
        const QJsonObject disabled{{"thinking", QJsonObject{{"type", "disabled"}}}};
        const QJsonObject qwen{{"enable_thinking", false}};
        const QJsonObject routerOff{{"reasoning", QJsonObject{{"effort", "none"}}}};
        const QJsonObject routerLow{{"reasoning", QJsonObject{{"effort", "low"}}}};
        QTest::newRow("unknown") << api << direct << QString("gpt-3.5-turbo") << QJsonObject{} << false;
        QTest::newRow("ollama") << QString("ollama") << direct << QString("llama3") << none << false;
        QTest::newRow("ollama-gpt-oss") << QString("ollama") << direct << QString("gpt-oss:20b") << low << false;
        QTest::newRow("deepseek") << api << direct << QString("deepseek-chat") << disabled << false;
        QTest::newRow("r1") << api << direct << QString("deepseek-r1-0528") << QJsonObject{} << true;
        QTest::newRow("reasoner") << api << direct << QString("deepseek-reasoner") << QJsonObject{} << true;
        QTest::newRow("qwen") << api << direct << QString("Qwen/Qwen3-8B") << qwen << true;
        QTest::newRow("qwq") << api << direct << QString("qwq-32b") << qwen << true;
        QTest::newRow("o3") << api << direct << QString("o3") << low << false;
        QTest::newRow("o4") << api << direct << QString("o4-mini") << low << false;
        QTest::newRow("gpt5") << api << direct << QString("gpt-5") << minimal << false;
        QTest::newRow("gpt5mini") << api << direct << QString("gpt-5-mini") << minimal << false;
        QTest::newRow("gpt5.1") << api << direct << QString("gpt-5.1") << none << false;
        QTest::newRow("gpt5.4") << api << direct << QString("gpt-5.4-mini") << none << false;
        QTest::newRow("gpt5pro") << api << direct << QString("gpt-5-pro") << QJsonObject{} << false;
        QTest::newRow("router-qwen") << api << router << QString("qwen/qwen3-8b") << routerOff << true;
        QTest::newRow("router-deepseek") << api << router << QString("deepseek/deepseek-chat") << routerOff << false;
        QTest::newRow("router-openai") << api << router << QString("openai/gpt-5.2") << routerOff << false;
        QTest::newRow("router-required") << api << router << QString("deepseek/deepseek-r1") << routerLow << true;
        QTest::newRow("router-alias") << api << router << QString("some-alias") << QJsonObject{} << false;
        QTest::newRow("glm4.5") << api << direct << QString("glm-4.5-air") << disabled << false;
        QTest::newRow("gemini2.5-flash") << api << direct << QString("gemini-2.5-flash") << none << false;
        QTest::newRow("gemini2.5-pro") << api << direct << QString("gemini-2.5-pro") << low << false;
        QTest::newRow("doubao-seed") << api << direct << QString("doubao-seed-1-6-flash") << disabled << false;
        QTest::newRow("router-gemini-flash") << api << router << QString("google/gemini-2.5-flash") << routerOff << false;
        QTest::newRow("router-gemini-pro") << api << router << QString("google/gemini-2.5-pro") << routerLow << false;
    }

    void requestParameters()
    {
        QFETCH(QString, provider);
        QFETCH(QString, host);
        QFETCH(QString, model);
        QFETCH(QJsonObject, parameters);
        QFETCH(bool, tag);
        const auto policy = ThinkingPolicyBuilder::build(provider, host, model);
        QCOMPARE(policy.bodyParams, parameters);
        QCOMPARE(policy.promptSuffix().contains("/no_think"), tag);
        QVERIFY(policy.promptSuffix().contains("final answer only"));
    }

    void thinkingParamRejectionDetection()
    {
        using Policy = ThinkingPolicyBuilder;
        QVERIFY(Policy::isThinkingParamRejection("Unknown parameter: 'enable_thinking'", "enable_thinking"));
        QVERIFY(Policy::isThinkingParamRejection("Extra fields not permitted [input: enable_thinking]", "enable_thinking"));
        QVERIFY(Policy::isThinkingParamRejection("extra_forbidden, loc=['body', 'enable_thinking']", "enable_thinking"));
        QVERIFY(Policy::isThinkingParamRejection("Unrecognized request argument: reasoning_effort", "reasoning_effort"));
        QVERIFY(Policy::isThinkingParamRejection("model does not support the thinking parameter", "thinking"));
        QVERIFY(!Policy::isThinkingParamRejection("Incorrect API key provided", "thinking"));
        QVERIFY(!Policy::isThinkingParamRejection("model `foo` not found", "thinking"));
        QVERIFY(!Policy::isThinkingParamRejection("streaming not supported", "reasoning"));
        QVERIFY(!Policy::isThinkingParamRejection("Unknown parameter: 'temperature'", "thinking"));
        QVERIFY(!Policy::isThinkingParamRejection("Unsupported parameter: reasoning_effort", "reasoning"));
        QVERIFY(!Policy::isThinkingParamRejection("", "reasoning"));
    }
};

QTEST_MAIN(TestThinkingPolicy)
#include "tst_thinkingpolicy.moc"
