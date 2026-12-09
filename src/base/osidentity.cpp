// 必须先于 Qt 头文件：Qt 的 signals 宏会破坏 glib 的 GDBusInterfaceInfo 字段名。
// 另外本机 libosinfo 头文件未用 G_BEGIN_DECLS，直接包含会得到 C++ 修饰符号；
// 先包含 glib（C++ 安全），再把 osinfo 头放进 extern "C" 以获得 C 链接。
#include <glib-object.h>
#include <gio/gio.h>

extern "C" {
#include <osinfo/osinfo.h>
}

#include "osidentity.h"

#include <QFileInfo>

namespace osidentity {

namespace {

OsOption option(const QString &id, const QString &label, xmlbuilder::OsFamily family)
{
    return OsOption{id, label, family};
}

OsOption heuristic(const QString &isoPath)
{
    const QString name = QFileInfo(isoPath).fileName().toLower();
    if (name.contains(QStringLiteral("win98")) || name.contains(QStringLiteral("windows 98"))
        || name.contains(QStringLiteral("win9x")) || name.contains(QStringLiteral("windows98"))) {
        return option(QStringLiteral("windows98"), QStringLiteral("Windows 98 SE"),
                      xmlbuilder::OsFamily::Windows98);
    }
    if (name.contains(QStringLiteral("winxp")) || name.contains(QStringLiteral("windows xp"))
        || name.contains(QStringLiteral("windowsxp"))) {
        return option(QStringLiteral("windowsxp"), QStringLiteral("Windows XP"),
                      xmlbuilder::OsFamily::WindowsXp);
    }
    if (name.contains(QStringLiteral("win7")) || name.contains(QStringLiteral("windows 7"))
        || name.contains(QStringLiteral("windows7"))) {
        return option(QStringLiteral("windows7"), QStringLiteral("Windows 7"),
                      xmlbuilder::OsFamily::Windows7);
    }
    if (name.contains(QStringLiteral("win11")) || name.contains(QStringLiteral("windows11"))
        || name.contains(QStringLiteral("windows 11"))) {
        return option(QStringLiteral("windows11"), QStringLiteral("Windows 11"),
                      xmlbuilder::OsFamily::Windows11);
    }
    if (name.contains(QStringLiteral("win10")) || name.contains(QStringLiteral("windows10"))
        || name.contains(QStringLiteral("windows 10"))) {
        return option(QStringLiteral("windows10"), QStringLiteral("Windows 10"),
                      xmlbuilder::OsFamily::Windows10);
    }
    if (name.contains(QStringLiteral("deepin")) || name.contains(QStringLiteral("uos"))) {
        return option(QStringLiteral("linux-deepin"), QStringLiteral("deepin / UOS"),
                      xmlbuilder::OsFamily::Linux);
    }
    if (name.contains(QStringLiteral("ubuntu"))) {
        return option(QStringLiteral("linux-ubuntu"), QStringLiteral("Ubuntu"),
                      xmlbuilder::OsFamily::Linux);
    }
    if (name.contains(QStringLiteral("debian"))) {
        return option(QStringLiteral("linux-debian"), QStringLiteral("Debian"),
                      xmlbuilder::OsFamily::Linux);
    }
    if (name.contains(QStringLiteral("fedora"))) {
        return option(QStringLiteral("linux-fedora"), QStringLiteral("Fedora"),
                      xmlbuilder::OsFamily::Linux);
    }
    return option(QStringLiteral("linux-other"), QStringLiteral("其他 Linux"),
                  xmlbuilder::OsFamily::Linux);
}

OsOption fromLibosinfoId(const QString &osId, const QString &label)
{
    const QString id = osId.toLower();
    if (id.contains(QStringLiteral("win98")) || id.contains(QStringLiteral("win9x"))) {
        return option(osId, label.isEmpty() ? QStringLiteral("Windows 98 SE") : label,
                      xmlbuilder::OsFamily::Windows98);
    }
    if (id.contains(QStringLiteral("winxp"))) {
        return option(osId, label.isEmpty() ? QStringLiteral("Windows XP") : label,
                      xmlbuilder::OsFamily::WindowsXp);
    }
    if (id.contains(QStringLiteral("win7"))) {
        return option(osId, label.isEmpty() ? QStringLiteral("Windows 7") : label,
                      xmlbuilder::OsFamily::Windows7);
    }
    if (id.contains(QStringLiteral("win11"))) {
        return option(osId, label.isEmpty() ? QStringLiteral("Windows 11") : label,
                      xmlbuilder::OsFamily::Windows11);
    }
    if (id.contains(QStringLiteral("win"))) {
        return option(osId, label.isEmpty() ? QStringLiteral("Windows 10") : label,
                      xmlbuilder::OsFamily::Windows10);
    }
    return option(osId.isEmpty() ? QStringLiteral("linux-other") : osId,
                  label.isEmpty() ? QStringLiteral("其他 Linux") : label,
                  xmlbuilder::OsFamily::Linux);
}

} // namespace

QVector<OsOption> curated()
{
    return {
        option(QStringLiteral("linux-deepin"), QStringLiteral("deepin / UOS"),
               xmlbuilder::OsFamily::Linux),
        option(QStringLiteral("linux-ubuntu"), QStringLiteral("Ubuntu"),
               xmlbuilder::OsFamily::Linux),
        option(QStringLiteral("linux-debian"), QStringLiteral("Debian"),
               xmlbuilder::OsFamily::Linux),
        option(QStringLiteral("linux-fedora"), QStringLiteral("Fedora"),
               xmlbuilder::OsFamily::Linux),
        option(QStringLiteral("linux-other"), QStringLiteral("其他 Linux"),
               xmlbuilder::OsFamily::Linux),
        option(QStringLiteral("windows98"), QStringLiteral("Windows 98 SE"),
               xmlbuilder::OsFamily::Windows98),
        option(QStringLiteral("windowsxp"), QStringLiteral("Windows XP"),
               xmlbuilder::OsFamily::WindowsXp),
        option(QStringLiteral("windows7"), QStringLiteral("Windows 7"),
               xmlbuilder::OsFamily::Windows7),
        option(QStringLiteral("windows10"), QStringLiteral("Windows 10"),
               xmlbuilder::OsFamily::Windows10),
        option(QStringLiteral("windows11"), QStringLiteral("Windows 11"),
               xmlbuilder::OsFamily::Windows11),
    };
}

OsOption detectFromIso(const QString &isoPath)
{
    if (QFileInfo(isoPath).isFile()) {
        GError *error = nullptr;
        OsinfoDb *db = osinfo_db_new();
        OsinfoMedia *media = osinfo_media_create_from_location(
            isoPath.toUtf8().constData(), nullptr, &error);
        if (media) {
            if (osinfo_db_identify_media(db, media)) {
                OsinfoOs *os = osinfo_media_get_os(media);
                if (os) {
                    const char *id = osinfo_entity_get_id(OSINFO_ENTITY(os));
                    const OsOption detected = fromLibosinfoId(
                        id ? QString::fromUtf8(id) : QString(), QString());
                    g_object_unref(media);
                    g_object_unref(db);
                    if (error)
                        g_error_free(error);
                    return detected;
                }
            }
            g_object_unref(media);
        }
        if (error)
            g_error_free(error);
        g_object_unref(db);
    }
    return heuristic(isoPath);
}

} // namespace osidentity
