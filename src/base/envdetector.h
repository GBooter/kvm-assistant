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

// 当前会话的用户组快照：/etc/group 成员关系 + 进程启动时生效的补充组。
// 用于「查看当前会话组」诊断，帮助定位"已注销重登但仍提示"的根因。
struct SessionGroupInfo {
    QString userName;
    QVector<quint32> sessionGids;   // getgroups() 快照（进程启动瞬间确定）
    bool libvirtInEtc = false;      // /etc/group 中 libvirt 含该用户
    bool kvmInEtc = false;          // /etc/group 中 kvm 含该用户
    bool libvirtEffective = false;  // 会话补充组含 libvirt 的 gid
    bool kvmEffective = false;      // 会话补充组含 kvm 的 gid
    bool inEtc() const { return libvirtInEtc || kvmInEtc; }
    bool effective() const { return libvirtEffective || kvmEffective; }
};

// 判定逻辑为纯函数，便于单元测试覆盖分支；detectAll() 只负责采集真实输入。
class EnvDetector : public QObject
{
    Q_OBJECT

public:
    explicit EnvDetector(QObject *parent = nullptr);

    // detectAll() 需在可安全使用 libvirt 的线程调用（主线程）。
    QVector<CardResult> detectAll();
    // M1-⑦b：本地六项（文件/dpkg/组/OVMF），无 libvirt，可在后台线程执行。
    QVector<CardResult> detectLocal();
    // libvirt 三项（libvirtd/default 网络/default 池），仅在主线程或服务工作线程调用。
    QVector<CardResult> detectLibvirt();
    HostInfo hostInfo();
    // 仅线程数/内存，无 libvirt，可后台执行。
    HostInfo hostInfoLocal();

    static CardResult cpuVirt(const QString &cpuinfo);
    static CardResult kvmModule(const QString &modules);
    static CardResult devKvm(bool exists, bool readable, bool writable);
    static CardResult packages(const QMap<QString, QString> &dpkgStatus);
    static CardResult groups(bool inEtcGroup, bool effective);
    static CardResult libvirtd(bool connected, const QString &detail);
    static CardResult libvirtObject(bool exists, bool active, bool autostart, Card card);
    static CardResult win11Ready(bool ovmfPresent, bool swtpmPresent);

    // 「查看当前会话组」诊断：采集真实快照 + 生成可读文案（文案生成是纯函数，便于单测）。
    static SessionGroupInfo inspectSessionGroups();
    static QString describeSessionGroups(const SessionGroupInfo &info);

    static QStringList installSet();
};

} // namespace env

#endif // ENVDETECTOR_H