#ifndef ENVDETECTOR_H
#define ENVDETECTOR_H

#include <QMap>
#include <QObject>
#include <QString>
#include <QVector>

namespace env {

enum class Card {
    CpuVirt,
    KvmModule,
    DevKvm,
    Packages,
    Libvirtd,
    Groups,
    DefaultNet,
    DefaultPool,
    Win11Ready,
};

enum class State { Green, Yellow, Red };

enum class Guidance {
    None,
    BiosEnable,
    TcgOnly,
    ReloadModule,
    PassthroughOrNested,
    AddGroups,
    Relogin,
    InstallPackages,
    RepairPackages,
    StartService,
    DefineNet,
    DefinePool,
    InstallOvmfSwtpm,
};

struct CardResult {
    Card card = Card::CpuVirt;
    State state = State::Red;
    Guidance guidance = Guidance::None;
    QString detail;
};

struct PoolSpace {
    QString name;
    QString path;
    quint64 availableBytes = 0;
};

struct HostInfo {
    int threads = 0;
    quint64 memTotalKiB = 0;
    QVector<PoolSpace> pools;
};

// 判定逻辑为纯函数，便于单元测试覆盖分支；detectAll() 只负责采集真实输入。
class EnvDetector : public QObject
{
    Q_OBJECT

public:
    explicit EnvDetector(QObject *parent = nullptr);

    QVector<CardResult> detectAll();
    HostInfo hostInfo();

    static CardResult cpuVirt(const QString &cpuinfo);
    static CardResult kvmModule(const QString &modules);
    static CardResult devKvm(bool exists, bool readable, bool writable);
    static CardResult packages(const QMap<QString, QString> &dpkgStatus);
    static CardResult groups(bool inEtcGroup, bool effective);
    static CardResult libvirtObject(bool exists, bool active, bool autostart, Card card);
    static CardResult win11Ready(bool ovmfPresent, bool swtpmPresent);

    static QStringList installSet();
};

} // namespace env

#endif // ENVDETECTOR_H