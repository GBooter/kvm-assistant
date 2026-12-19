#include "base/appconfig.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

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
    check(contents.size() == 14, "meta declares exactly 14 keys");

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
    check(contents.value(QStringLiteral("tabbedViewerMode")).toObject()
              .value(QStringLiteral("value")).toBool() == true,
          "meta tabbedViewerMode defaults to true");
    check(contents.value(QStringLiteral("poolDefault")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("default"),
          "meta poolDefault defaults to 'default'");
    check(contents.value(QStringLiteral("downloadAccelerate")).toObject()
              .value(QStringLiteral("value")).toBool() == false,
          "meta downloadAccelerate defaults to false");
    check(contents.value(QStringLiteral("ui/language")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("system"),
          "meta ui/language defaults to 'system'");
    check(contents.value(QStringLiteral("consoleBackend")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("builtin"),
          "meta consoleBackend defaults to 'builtin'");
    check(contents.value(QStringLiteral("viewerProgram")).toObject()
              .value(QStringLiteral("value")).toString().isEmpty(),
          "meta viewerProgram defaults to empty");
    check(contents.value(QStringLiteral("themeMode")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("system"),
          "meta themeMode defaults to 'system'");
    check(contents.value(QStringLiteral("startupBehavior")).toObject()
              .value(QStringLiteral("value")).toString() == QLatin1String("home"),
          "meta startupBehavior defaults to 'home'");
    check(contents.value(QStringLiteral("downloadDir")).toObject()
              .value(QStringLiteral("value")).toString().isEmpty(),
          "meta downloadDir defaults to empty");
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
    check(config.languageMode() == QLatin1String("system"),
          "AppConfig languageMode defaults to 'system'");
    check(!config.setLanguageMode(QStringLiteral("fr_FR")),
          "AppConfig setLanguageMode rejects unsupported locale");
    check(!config.downloadAccelerate(), "AppConfig downloadAccelerate defaults off");
    check(config.consoleBackend() == QLatin1String("builtin"),
          "AppConfig consoleBackend defaults to 'builtin'");
    check(config.viewerProgram().isEmpty(), "AppConfig viewerProgram defaults to empty");
    check(!config.setConsoleBackend(QStringLiteral("invalid")),
          "AppConfig setConsoleBackend rejects invalid value");
    check(config.themeMode() == QLatin1String("system"),
          "AppConfig themeMode defaults to 'system'");
    check(!config.setThemeMode(QStringLiteral("blue")),
          "AppConfig setThemeMode rejects invalid value");
    check(config.startupBehavior() == QLatin1String("home"),
          "AppConfig startupBehavior defaults to 'home'");
    check(!config.setStartupBehavior(QStringLiteral("last")),
          "AppConfig setStartupBehavior rejects invalid value");
    check(config.downloadDir().isEmpty(), "AppConfig downloadDir defaults to empty");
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
    // 隔离 DConfig 用户配置：系统残留的旧值会让 isoDirectory 等默认值断言假失败。
    // 用临时目录保证每次从干净状态读取，断言结果可复现，不依赖宿主历史配置。
    QTemporaryDir isolatedConfig;
    if (isolatedConfig.isValid())
        qputenv("XDG_CONFIG_HOME", isolatedConfig.path().toUtf8());

    QCoreApplication app(argc, argv);

    checkMetaDefaults();
    checkAppConfigDefaults();

    std::fprintf(stderr, "%s: appconfig %d checks, %d failures\n",
                 failures == 0 ? "PASS" : "FAIL", checks, failures);
    return failures == 0 ? 0 : 1;
}
