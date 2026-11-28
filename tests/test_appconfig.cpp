#include "base/appconfig.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

static int failures = 0;
static int checks = 0;

static void check(bool ok, const char *what)
{
    ++checks;
    if (!ok) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

// meta 里的默认值必须与代码回退默认值一致，否则安装前后行为会漂移。
static void checkMetaDefaults()
{
    QFile file(QStringLiteral(KVM_ASSISTANT_SOURCE_DIR "/resources/config/" APP_ID ".settings.json"));
    check(file.open(QIODevice::ReadOnly), "meta file opens");
    if (!file.isOpen())
        return;

    const auto root = QJsonDocument::fromJson(file.readAll()).object();
    check(root.value(QStringLiteral("magic")).toString() == QLatin1String("dsg.config.meta"),
          "meta magic is dsg.config.meta");

    const auto contents = root.value(QStringLiteral("contents")).toObject();
    check(contents.size() == 7, "meta declares exactly 7 keys");

    const auto isoDirectory = contents.value(QStringLiteral("isoDirectory")).toObject();
    check(isoDirectory.value(QStringLiteral("value")).toString().isEmpty(),
          "meta isoDirectory defaults to empty");

    const auto isoScanDirs = contents.value(QStringLiteral("isoScanDirs")).toObject();
    check(isoScanDirs.value(QStringLiteral("value")).toArray().isEmpty(),
          "meta isoScanDirs defaults to empty list");

    check(contents.value(QStringLiteral("autoOpenViewer")).toObject()
              .value(QStringLiteral("value")).toBool() == true,
          "meta autoOpenViewer defaults to true");
    check(contents.value(QStringLiteral("confirmForceOff")).toObject()
              .value(QStringLiteral("value")).toBool() == true,
          "meta confirmForceOff defaults to true");
    check(contents.value(QStringLiteral("autoResumeSetup")).toObject()
              .value(QStringLiteral("value")).toBool() == true,
          "meta autoResumeSetup defaults to true");
    check(contents.value(QStringLiteral("poolDefault")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("default"),
          "meta poolDefault defaults to 'default'");
    check(contents.value(QStringLiteral("downloadAccelerate")).toObject()
              .value(QStringLiteral("value")).toBool() == false,
          "meta downloadAccelerate defaults to false");
}

// 无论 DConfig 后端是否可用（meta 未安装时不可用），取值都必须是方案 §2.5 的默认值。
static void checkAppConfigDefaults()
{
    AppConfig config;
    std::fprintf(stderr, "INFO: DConfig backend available = %s\n",
                 config.available() ? "yes" : "no");

    check(config.isoDirectory().isEmpty(), "AppConfig isoDirectory");
    check(config.isoScanDirs().isEmpty(), "AppConfig isoScanDirs");
    check(config.autoOpenViewer(), "AppConfig autoOpenViewer");
    check(config.confirmForceOff(), "AppConfig confirmForceOff");
    check(config.autoResumeSetup(), "AppConfig autoResumeSetup");
    check(config.poolDefault() == QLatin1String("default"), "AppConfig poolDefault");
    check(!config.downloadAccelerate(), "AppConfig downloadAccelerate defaults off");
    check(AppConfig::appId() == QLatin1String(APP_ID), "AppConfig appId");
    check(AppConfig::configId() == QLatin1String(APP_CONFIG_ID), "AppConfig configId");

    // 后端不可用时写入必须失败，避免“看起来保存成功、重启丢失”。
    if (!config.available()) {
        check(!config.setPoolDefault(QStringLiteral("other")),
              "AppConfig setter fails when backend unavailable");
        check(!config.setAutoOpenViewer(false),
              "AppConfig bool setter fails when backend unavailable");
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    checkMetaDefaults();
    checkAppConfigDefaults();

    std::fprintf(stderr, "%s: appconfig %d checks, %d failures\n",
                 failures == 0 ? "PASS" : "FAIL", checks, failures);
    return failures == 0 ? 0 : 1;
}
