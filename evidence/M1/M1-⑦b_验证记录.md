# M1-⑦b 一键安装编排：验证记录

- 日期：2026-11-25（V1 内时间为 UTC 2026-11-24 18:19~18:32）
- 范围：`SetupOrchestrator` S1 装包 → S2r 重启门 → S3 helper 加组 → S4 重登门 → S5 默认网络/存储池 → S6；断点续装
- 依据：`evidence/M1/M1-⑦_影响分析.md`（⑦b 子批）；方案 §2.1.1
- 结论：**S3→S6 在 V1 测试 VM 内端到端通过**；S1 装包因 deepin 25.3 的 PackageKit 服务不可激活而阻塞（待决策，见 §5）

## 1. 交付内容

| 文件 | 说明 |
|---|---|
| `src/base/setuporchestrator.h/.cpp` | 新：编排器。`beginInstall()/resume()/cancel()`；S5 走服务线程 `ensureDefaultNetwork → ensureDefaultPool`；S6 清空 `lastError`；绝不自动重启/注销 |
| `src/base/setupstate.h/.cpp` | 新：`SetupState` schema 1、`decideNext()` 纯函数、`QSaveFile` 原子读写、严格 bool 校验 |
| `src/base/libvirtservice.h/.cpp` | 新增 `hasSnapshot()/snapshot()` 缓存，主线程只读快照，不直接调用 libvirt |
| `src/base/libvirtworker.h/.cpp` | **修复 `virConnectClose` 自锁**：事件实现的 free 回调（`ff`）改为延迟执行（见 §2） |
| `src/base/envdetector.h/.cpp` | 拆 `detectLocal()`（可后台）/`detectLibvirt()`（仅服务线程）；`libvirtd()` 判定收敛 |
| `src/ui/envmanagerpage.h/.cpp` | 接入编排器：安装/取消、阶段横幅、进度、重启/重登引导、完成态；libvirt 三卡改用服务快照 |
| `src/main.cpp` | 组合根创建 `SetupOrchestrator` 并注入环境页；`libvirt.start()` 在 `show()` 之后 |
| `tests/test_orchestrator.cpp`、`tests/CMakeLists.txt` | 编排状态机/状态文件/加组判定的单元测试扩展 |

## 2. 阻塞修复：worker 线程 `virConnectClose` 自锁

### 2.1 现象

V1 内 S5 发起 `ensureDefaultNetwork` 后编排不再推进：`setup-state.json` 停在 `S5`，`operationFinished` 永不发回；进程 4 线程中 `LibvirtWorker` 永久阻塞。gdb 栈（`M1_b_deadlock_stack.png`）：

```
Thread 2 "LibvirtWorker":
#0 pthread_mutex_lock
#1 ...
#2 ...
#3 virNetSocketRemoveIOCallback   (libvirt.so.0)
...
#9 g_object_unref
#10 virObjectUnref
#11 virConnectClose
```

### 2.2 根因

`virConnectClose` 在解引用 socket 对象时调用 `virNetSocketRemoveIOCallback`，**libvirt 此时持有该对象锁**，随后调用我们注册的 `virEventRemoveHandleFunc`（`removeHandleImpl`）。原实现同步执行 `ff`：

```
removeHandleImpl → ff(virNetSocketEventFree) → virObjectUnref
                 → virNetSocketDispose → virNetSocketRemoveIOCallback
                 → virObjectLock(同一把非递归锁) → 自锁
```

即：我们的 free 回调在 libvirt 持锁的同一调用栈内重入该对象。

### 2.3 修复

- `removeHandleImpl()` / `removeTimeoutImpl()` 不再同步调用 `ff`，改为追加到 `m_pendingFrees`；
- `runOnce()` 开头与 `run()` 收尾（`virConnectClose` 之后）调用 `drainPendingFrees()`，在**调用栈上无 libvirt 锁**时执行释放；
- 依据 libvirt 头文件约定：`virFreeCallback`「will be invoked **some time during, or after** this function call, when it is safe to release the user data」，延迟执行合规；
- 限定 8 轮，防止 ff 内部反复注册/注销导致函数不返回。

修复后同样的 S5 调用能正常返回并上报错误/成功，不再挂起。

## 3. 单元与离屏验证

- 全量回归：`evidence/M1/M1-⑦b_ctest.log`，**35/35 通过**，断言 **1016**（33 个带断言用例 952 + `envmanagerlogic` 64；`createwizard` 为 smoke 不计）
- `orchestrator`：69 check，覆盖 `decideNext` 七阶段转移、S2r/S4 门、状态文件 schema/截断/类型冒充、S6 清错、加组判定
- `libvirtservice`：4 check（连接状态与快照缓存转发）

## 4. 真实环境验证（V1：`m4-test-v1`，deepin 25.3）

环境：4 GiB/2 vCPU，libvirt **9.10.0**（pkg `10.7.0+really9.10.0-1deepin21`），libvirtd 运行中；`m4tes` 已加入 `libvirt(117)/kvm(995)` 且会话生效（`id` 可见，`getent group` 含 `m4tes`）。

### 4.1 S5 失败分支：V1 网段冲突（环境限制，非产品缺陷）

首轮 S5 得到可读错误并正确落盘（此前死锁时无法得到）：

```
lastError: 启动默认网络失败：内部错误：接口 enp4s0 已在使用网络
stage: S5, networkReady=false, poolReady=false
```

- 原始英文（由 zh_CN 翻译反查）：`Network is already in use by interface enp4s0`
- 原因：V1 guest 的上行网卡 `enp4s0` 本身在 `192.168.122.0/24`（宿主 default NAT），与产品标准 `default` 网络同网段，libvirt 拒绝启动
- 规避（仅测试环境）：临时移除 guest 上联地址后，`virsh net-start default` 成功（`M1_b_v1_subnet_conflict.png`）
- 证据：`M1_b_v1_subnet_conflict.png`

### 4.2 S5→S6 编排（0.5.0-3，含全部修复）

步骤：`net-destroy default` + `pool-destroy default`，状态文件回退为 `S5`/`networkReady=false`/`poolReady=false`，重启应用触发 `resume()`：

```
{
  "appVersion": "0.5.0",
  "groupsAdded": true,
  "lastError": "",
  "networkReady": true,
  "packagesDone": false,
  "pendingReboot": false,
  "pendingRelogin": false,
  "poolReady": true,
  "schemaVersion": 1,
  "stage": "S6",
  "updatedAt": "2026-11-24T18:32:49Z"
}
```

```
名称     状态   自动开始   持久
default  活动   是         是      # 网络：应用创建并启动
名称     状态   自动开始
default  活动   是               # 存储池：应用创建并启动
```

- 网络与池均由应用在服务线程补齐（先网络、后池，两步 `operationFinished` 推进）
- `lastError` 在 S6 被清空（0.5.0-2 曾残留旧错误，已修复）
- 证据：`M1_b_v1_s6_0503.png`（0.5.0-3 完整 S5→S6）、`M1_b_v1_s6_0502.png`（0.5.0-2 首次 S6，暴露 `lastError` 残留）、`M1_b_v1_groups_process.png`（组与进程）

### 4.3 断点续装

- 同一状态文件连续三次进入 S5 并推进：失败（网段冲突）→ 修正环境后续跑 → 完成 S6；`resume()` 不重复执行已完成阶段
- `packagesDone=false` 时仍能续跑到 S6，说明 S5 不依赖装包状态；该组合来自 V1 手工构造，不能替代 S1 端到端

## 5. 结论与遗留

### 5.1 已达成的子项

- 状态机与状态文件：七阶段、重启/重登门（不自动重启/注销）、原子写、schema 校验
- S3 helper 加组在 V1 内真实成功（`groupsAdded=true`，`id` 显示 `libvirt/kvm` 生效）
- S5 默认网络/存储池补齐在 V1 内由应用端到端完成，S6 收敛
- 关键阻塞（worker `virConnectClose` 自锁）已定位并修复，ctest 35/35

### 5.2 未达成 / 待决策

1. **S1 装包无法端到端**：V1（deepin 25.3）的 PackageKit 服务不可激活（`Failed to activate service org.freedesktop.PackageKit`）。可选方案：
   - A. helper 增加 `apt-get install` 兜底（扩大特权面，需评审）
   - B. 明确依赖 PackageKit，安装缺失时给出可操作指引（保持现状语义）
   - C. 维持现状并在验收中标注 S1 受限
2. **网段冲突仅报错不自动选段**：宿主 LAN 已占用 `192.168.122.0/24` 时一键安装会停在 S5。建议登记 P2：报错文案改为可操作指引，或提供备用网段选择。
3. **S2r/S4 门的真实重启/注销链路**：本次通过“回退状态续跑 + 重新登录后组生效”覆盖，未做整机重启往返。
4. P3：启动时 `setHighDpiScaleFactorRoundingPolicy ...` 告警（DTK6 内部，沿用 ⑦a 记录）。
5. 环境备注（仅 V1）：为消除网段冲突移除了 `enp4s0` 的 IPv4；后续需要外网时重启或重新 DHCP 即可恢复。
