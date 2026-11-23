#ifndef OSIDENTITY_H
#define OSIDENTITY_H

// M2-C9：安装介质 OS 识别。libosinfo 优先，文件名启发式兜底；识别失败不阻塞向导。

#include "base/xmlbuilder.h"

#include <QString>
#include <QVector>

namespace osidentity {

struct OsOption {
    QString id;
    QString label;
    xmlbuilder::OsFamily family;
};

QVector<OsOption> curated();
OsOption detectFromIso(const QString &isoPath);

} // namespace osidentity

#endif // OSIDENTITY_H
