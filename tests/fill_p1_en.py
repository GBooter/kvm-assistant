#!/usr/bin/env python3
# 一次性工具：把 P1 QML 抽取出的 kvm-assistant_en.ts 填充英文译文。
# 依据 design/多语言方案.md：源语言中文、占位符保留、技术标识(KVM/ISO/USB/Ctrl+Alt)不翻。
# 幂等：已翻译（type 未标记 unfinished）的条目跳过。
import re, sys, pathlib

TS = pathlib.Path(__file__).resolve().parents[1] / "translations" / "kvm-assistant_en.ts"

M = {
    "KVM 助手": "KVM Assistant",
    "文件": "File", "编辑": "Edit", "查看": "View", "虚拟机": "Virtual Machine", "帮助": "Help",
    "新建虚拟机…": "New Virtual Machine…", "打开虚拟机…": "Open Virtual Machine…",
    "导入虚拟机…": "Import Virtual Machine…", "首选项…": "Preferences…", "首选项": "Preferences",
    "显示/隐藏库": "Show/Hide Library", "适应窗口": "Fit to Window", "全屏": "Full Screen",
    "启动": "Start", "关闭电源 ▸": "Shut Down ▸", "暂停": "Pause", "快照 ▸": "Snapshots ▸",
    "设置…": "Settings…", "关于": "About", "库": "Library", "本机": "My Computer",
    "搜索虚拟机…": "Search virtual machines…", "环境管家": "Environment Manager",
    "ISO 库": "ISO Library", "存储池": "Storage Pools", "主页": "Home",
    "工作区（P1 骨架，页面在 P2+ 接入）": "Workspace (P1 skeleton, pages added in P2+)",
    "关机": "Shut Down", "继续": "Resume", "快照 ▾": "Snapshots ▾", "更换 ISO": "Change ISO",
    "Ctrl+Alt+Del": "Ctrl+Alt+Del", "环境就绪": "Environment Ready",
    "环境缺失 %1 项": "%1 environment item(s) missing", "设置": "Settings",
    "按 Ctrl+Alt 释放鼠标和键盘": "Press Ctrl+Alt to release mouse and keyboard",
    "硬盘": "Hard Disk", "CD-DVD: %1": "CD-DVD: %1", "网络: %1": "Network: %1",
    "USB": "USB", "显示": "Display", "空": "Empty",
    "请确认": "Please Confirm", "取消": "Cancel", "确定": "OK",
    "确定执行此操作吗？": "Are you sure you want to perform this action?",
    "危险操作确认": "Danger Confirm", "此虚拟机": "this virtual machine",
    "立即切断电源，客户机未保存数据可能丢失。确定强制关机 %1 吗？":
        "This immediately cuts power; unsaved guest data may be lost. Force shut down %1?",
    "立即重启，未保存数据可能丢失。确定强制重启 %1 吗？":
        "This immediately restarts; unsaved data may be lost. Force reboot %1?",
    "将丢弃 %1 已保存的状态且不可恢复。确定放弃保存状态吗？":
        "The saved state of %1 will be discarded and cannot be recovered. Discard saved state?",
    "强制关机…": "Force Shut Down…", "强制重启…": "Force Reboot…", "重启": "Reboot",
    "正常关机": "Shut Down", "保存状态": "Save State", "恢复状态": "Restore State",
    "放弃保存状态": "Discard Saved State", "暂停": "Pause",
    "运行中": "Running", "已暂停": "Paused", "已关机": "Shut Down",
    "已保存状态": "Saved State", "异常": "Error", "未就绪": "Not Ready",
    "常规": "General", "界面": "Interface", "电源": "Power", "更新": "Update",
    "语言": "Language", "跟随系统": "Follow System", "简体中文": "Simplified Chinese",
    "English": "English", "界面语言": "Language",
    "切换后立即生效，无需重启应用。": "Takes effect immediately; no restart required.",
    "关机与删除操作需二次确认": "Require confirmation for power-off and delete operations",
    "该分类将在后续阶段接入": "This category will be added in a later stage",
    "正在启动 KVM 助手…": "Starting KVM Assistant…", "暂无内容": "Nothing here",
}

# P2 新增（主页/VM 标签/库树/表格/确认面板等）
M.update({
    "欢迎使用 KVM 助手": "Welcome to KVM Assistant",
    "运行环境尚未就绪，请先完成环境检查与修复。":
        "The runtime environment is not ready. Please complete the environment check and repair first.",
    "环境缺失 %1 项，创建虚拟机前需要修复。":
        "%1 environment item(s) missing; please fix before creating a virtual machine.",
    "一键安装": "One-Click Install",
    "打开环境管家": "Open Environment Manager",
    "打开环境管家": "Open Environment Manager",
    "无法连接 libvirt：%1": "Unable to connect to libvirt: %1",
    "重试": "Retry",
    "创建新的虚拟机": "Create a New Virtual Machine",
    "使用向导选择 ISO 并创建虚拟机": "Use the wizard to select an ISO and create a virtual machine",
    "导入虚拟机": "Import Virtual Machine",
    "从备份目录导入已有虚拟机": "Import an existing virtual machine from a backup directory",
    "打开 ISO 镜像库": "Open ISO Image Library",
    "管理可用的安装镜像": "Manage available installation images",
    "还没有虚拟机": "No virtual machines yet",
    "打开": "Open",
    "虚拟机设置…": "Virtual Machine Settings…",
    "快照管理器…": "Snapshot Manager…",
    "此虚拟机": "this virtual machine",
    "全部虚拟机": "All Virtual Machines",
    "未分类": "Uncategorized",
    "强制关机": "Force Shut Down",
    "强制重启": "Force Reboot",
    "客户机系统": "Guest OS",
    "内存": "Memory",
    "处理器": "Processor",
    "磁盘": "Disk",
    "网络适配器": "Network Adapter",
    "固件": "Firmware",
    "最近快照": "Latest Snapshot",
    "虚拟机设置": "Virtual Machine Settings",
    "快照管理器": "Snapshot Manager",
    "控制台画面将在虚拟机启动后显示": "The console will appear after the virtual machine starts",
    "虚拟机未运行": "Virtual machine is not running",
    "名称": "Name",
    "状态": "State",
    "网络": "Network",
    "位置": "Location",
    "最近修改": "Last Modified",
    "该工具页将在后续阶段接入": "This tool page will be added in a later stage",
})

# P3 新增（虚拟机设置 硬件/选项 与 快照管理器）
M.update({
    "高级": "Advanced",
    "发送快捷键、打开控制台与探测快照能力；日志入口见后续阶段。":
        "Send key combinations, open the console, and probe snapshot capability; the log viewer will be added in a later stage.",
    "常用操作": "Common Actions",
    "按键": "Key",
    "发送 Ctrl+Alt+Del": "Send Ctrl+Alt+Del",
    "控制台": "Console",
    "打开控制台": "Open Console",
    "快照探测": "Snapshot Probe",
    "检测快照能力": "Check Snapshot Capability",
    "显示与引导选项请在 硬件 页签调整；日志查看入口将在后续阶段接入。":
        "Adjust display and boot options on the Hardware tab; the log viewer will be added in a later stage.",
    "硬盘": "Hard Disk",
    "CD/DVD": "CD/DVD",
    "网络 (PXE)": "Network (PXE)",
    "软驱": "Floppy",
    "引导选项": "Boot Options",
    "引导顺序为冷修改，保存后需重启虚拟机生效。":
        "Boot order is a cold change and takes effect after rebooting the virtual machine.",
    "引导顺序": "Boot Order",
    "上移": "Move Up",
    "下移": "Move Down",
    "固件": "Firmware",
    "引导顺序为冷修改，保存后需重启虚拟机生效；开机自启开关请到 选项 › 电源管理 设置。":
        "Boot order is a cold change and takes effect after rebooting; configure autostart in Options › Power Management.",
    "处理器": "Processor",
    "内存": "Memory",
    "运行中的虚拟机修改处理器/内存属于冷修改，保存后需重启生效。":
        "Changing processor or memory of a running virtual machine is a cold change and takes effect after reboot.",
    "内存大小": "Memory Size",
    "冷修改：保存后需重启生效；多项修改会合并为一次保存。范围 256 MiB 至宿主物理内存。":
        "Cold change: takes effect after reboot; multiple changes are saved together. Range: 256 MiB to host physical memory.",
    "处理器数量": "Processor Count",
    "冷修改：保存后需重启生效；多项修改会合并为一次保存。":
        "Cold change: takes effect after reboot; multiple changes are saved together.",
    "摘要": "Summary",
    "宿主上限": "Host Limit",
    "%2 核 · %1 MiB": "%2 cores · %1 MiB",
    "待保存": "Pending",
    "%1 核 · %2 MiB": "%1 cores · %2 MiB",
    "当前状态": "Current State",
    "虚拟机设置 - %1": "Virtual Machine Settings - %1",
    "虚拟机设置": "Virtual Machine Settings",
    "网络适配器": "Network Adapter",
    "显示": "Display",
    "常规": "General",
    "电源管理": "Power Management",
    "快照": "Snapshots",
    "文件互通": "File Sharing",
    "客机工具": "Guest Tools",
    "有未保存的修改，确定放弃并关闭吗？": "There are unsaved changes. Discard them and close?",
    "硬件": "Hardware",
    "选项": "Options",
    "冷修改提示：运行中的虚拟机修改内存/处理器/引导顺序/显卡后，需保存并重启才生效。":
        "Cold change notice: memory, processor, boot order, or video model changes on a running virtual machine take effect after saving and rebooting.",
    "修改多个字段后点击保存会合并为一次保存；运行中的冷修改需重启生效。":
        "Multiple field changes are applied in one save; cold changes on a running VM require a reboot.",
    "无未应用修改": "No pending changes",
    "帮助": "Help",
    "放弃修改": "Discard Changes",
    "取消": "Cancel",
    "保存并重启": "Save and Reboot",
    "保存": "Save",
    "未保存修改": "Unsaved Changes",
    "选择 ISO 镜像并挂载到光驱；写入为即时操作。":
        "Select an ISO image to mount in the optical drive; changes take effect immediately.",
    "磁盘增删改需在关机状态下进行；备份导出要求已关机。":
        "Adding, removing, or resizing disks requires the virtual machine to be shut down; backup export also requires it to be shut down.",
    "磁盘列表": "Disk List",
    "未挂载光驱/ISO": "No optical drive/ISO mounted",
    "没有磁盘": "No disks",
    "添加磁盘": "Add Disk",
    "存储池": "Storage Pool",
    "容量 (GiB)": "Capacity (GiB)",
    "操作": "Actions",
    "添加磁盘…": "Add Disk…",
    "扩容所选 +8 GiB": "Resize Selected +8 GiB",
    "迁移存储…": "Migrate Storage…",
    "移除磁盘": "Remove Disk",
    "扩容后需在 guest 内扩展分区/文件系统：deepin 磁盘管理器、Windows 磁盘管理，或在 Linux 中执行 growpart + resize2fs/xfs_growfs。":
        "After resizing, extend the partition/filesystem inside the guest: deepin Disk Manager, Windows Disk Management, or growpart + resize2fs/xfs_growfs on Linux.",
    "挂载 ISO": "Mount ISO",
    "ISO 路径": "ISO Path",
    "/path/to/image.iso": "/path/to/image.iso",
    "弹出光驱": "Eject",
    "打开 ISO 镜像库": "Open ISO Library",
    "确定移除磁盘 %1 吗？磁盘卷默认保留，可在存储池中手动清理。":
        "Remove disk %1? The disk volume is kept by default and can be cleaned up manually in the storage pool.",
    "显卡型号为冷修改，保存后需重启虚拟机生效。":
        "Video model is a cold change and takes effect after rebooting the virtual machine.",
    "显卡": "Video",
    "显卡型号": "Video Model",
    "冷修改：保存后需重启生效。支持 qxl / virtio / vga 三种模型。":
        "Cold change: takes effect after reboot. Supported models: qxl / virtio / vga.",
    "SPICE": "SPICE",
    "未启用": "Disabled",
    "缩放": "Scaling",
    "控制台按窗口自适应缩放；可在 查看 菜单调整适应窗口/全屏。":
        "The console scales to fit the window; use the View menu for Fit to Window/Full Screen.",
    "剪贴板、自动分辨率与声音需要 guest 内安装 vdagent（Linux）或 virtio-win 工具（Windows）；宿主侧通道已在模板中内置。":
        "Clipboard, auto-resolution and audio require vdagent (Linux) or virtio-win tools (Windows) in the guest; host-side channels are built into the template.",
    "名称、备注与固件摘要；克隆与备份导出要求虚拟机已关机。":
        "Name, notes, and firmware summary; cloning and backup export require the virtual machine to be shut down.",
    "基本信息": "General",
    "名称": "Name",
    "备注": "Notes",
    "备注随事务保存（点击底部保存生效）。":
        "Notes are saved with the transaction (click Save at the bottom to apply).",
    "位置": "Location",
    "克隆": "Clone",
    "新名称": "New Name",
    "克隆方式": "Clone Type",
    "链接克隆（快速，不复制磁盘）": "Linked clone (fast, no disk copying)",
    "所需空间": "Required Space",
    "完整克隆约需 %1 GiB（按各盘已用空间计）":
        "Full clone requires about %1 GiB (based on used space of each disk)",
    "克隆…": "Clone…",
    "备份导出": "Backup Export",
    "目标目录": "Destination Folder",
    "备份导出目录（需已存在且可写）": "Backup export folder (must exist and be writable)",
    "备份导出…": "Export Backup…",
    "请确认": "Please Confirm",
    "确定": "OK",
    "选择上网方式或管理多块网卡；新增/移除为即时操作。":
        "Choose how the VM connects or manage multiple adapters; adding/removing takes effect immediately.",
    "上网方式": "Connection Mode",
    "NAT 网络": "NAT Network",
    "一键接入 NAT（能上网，推荐）": "Connect to NAT with one click (internet access, recommended)",
    "接入仅主机（Host-Only，不能上外网）": "Connect Host-Only (no internet access)",
    "桥接网络": "Bridged Network",
    "桥接（局域网可见）": "Bridged (visible on LAN)",
    "宿主仅无线网卡，桥接入口灰置，二期提供。":
        "The host has only a wireless NIC; bridging is disabled and will be available in phase 2.",
    "IP 地址": "IP Address",
    "网卡列表": "Adapter List",
    "没有网卡": "No adapters",
    "添加 / 移除网卡": "Add / Remove Adapter",
    "网卡型号": "Adapter Model",
    "网络": "Network",
    "default": "default",
    "MAC（可空）": "MAC (optional)",
    "留空自动生成": "Generated automatically if empty",
    "添加网卡…": "Add Adapter…",
    "移除网卡": "Remove Adapter",
    "关机方式由工具栏电源下拉提供（正常关机 / 强制关机）；开机自启立即写入。":
        "Power-off methods are available from the toolbar power dropdown (Shut Down / Force Shut Down); autostart applies immediately.",
    "关机方式": "Power-off Method",
    "正常关机": "Shut Down",
    "ACPI 软关机（推荐）": "ACPI shutdown (recommended)",
    "立即关机": "Shut Down Now",
    "直接断电": "Cut Power",
    "强制关机（可能丢失未保存数据）": "Force shut down (unsaved data may be lost)",
    "强制关机…": "Force Shut Down…",
    "自启": "Autostart",
    "开机自启": "Start at Boot",
    "立即生效（无需重启）。开启后宿主机启动时自动拉起该虚拟机。":
        "Applies immediately (no reboot needed). When enabled, the VM starts automatically when the host boots.",
    "随宿主机启动": "Start with Host",
    "SPICE 共享目录与 SMB 共享；目录需为已存在且当前用户可读写的绝对路径。":
        "SPICE shared folder and SMB sharing; the folder must be an existing absolute path readable and writable by the current user.",
    "SPICE 共享目录": "SPICE Shared Folder",
    "共享目录": "Shared Folder",
    "未配置": "Not configured",
    "SPICE 共享目录已更新。": "SPICE shared folder updated.",
    "SPICE 共享目录通过 virt-viewer 文件通道提供给客机；Linux 需 spice-webdavd，Windows 需 spice-webdavd（独立安装包）。":
        "The SPICE shared folder is provided to the guest via the virt-viewer file channel; Linux needs spice-webdavd, Windows needs spice-webdavd (separate installer).",
    "SMB 共享": "SMB Sharing",
    "SMB 共享目录": "SMB Shared Folder",
    "客机访问地址": "Guest Access URL",
    "未创建 SMB 共享": "No SMB share created",
    "SMB 共享目录已更新。": "SMB shared folder updated.",
    "快照管理器 - %1": "Snapshot Manager - %1",
    "快照管理器": "Snapshot Manager",
    "拍摄快照": "Take Snapshot",
    "转到": "Go To",
    "删除": "Delete",
    "刷新": "Refresh",
    "关闭": "Close",
    "说明": "Description",
    "可选": "Optional",
    "内存状态": "Memory State",
    "包含内存状态（运行中）": "Include memory state (running)",
    "创建": "Create",
    "快照详情": "Snapshot Details",
    "未选择快照": "No snapshot selected",
    "创建时间": "Created At",
    "所属虚拟机": "Virtual Machine",
    "可恢复状态": "Restorable State",
    "含内存状态": "Includes memory state",
    "仅磁盘状态": "Disk state only",
    "（无说明）": "(No description)",
    "删除快照不会删除虚拟机；存在子快照时子快照会保留并提升挂接。运行中回滚到不含内存的快照会自动关机。":
        "Deleting a snapshot does not delete the virtual machine; child snapshots are kept and promoted when present. Reverting a running VM to a snapshot without memory state will power it off.",
    "回滚快照": "Revert Snapshot",
    "确定回滚": "Revert",
    "删除快照": "Delete Snapshot",
    "确定删除": "Delete",
    "快照不是备份；快照链越深性能越差。cdrom/ISO 不参与快照。":
        "Snapshots are not backups; deeper snapshot chains degrade performance. cdrom/ISO media is not included in snapshots.",
    "最近快照": "Recent Snapshots",
    "%1（当前）": "%1 (current)",
    "尚无快照": "No snapshots yet",
    "打开快照管理器…": "Open Snapshot Manager…",
    "你在这里（当前状态）": "You Are Here (current state)",
    "剪贴板、自动分辨率与共享目录依赖客机内安装 vdagent / spice-webdavd。":
        "Clipboard, auto-resolution and shared folders require vdagent / spice-webdavd in the guest.",
    "安装状态": "Installation Status",
    "状态": "Status",
    "未安装": "Not Installed",
    "客机工具盘（Windows: spice-guest-tools + spice-webdavd；Linux: spice-vdagent）":
        "Guest tools ISO (Windows: spice-guest-tools + spice-webdavd; Linux: spice-vdagent)",
    "版本": "Version",
    "安装 / 检测": "Install / Detect",
    "客机工具盘下载与检测将在后续阶段接入。":
        "Guest tools ISO download and detection will be added in a later stage.",
    "检查更新": "Check for Updates",
    "版本检测将在后续阶段接入。": "Version detection will be added in a later stage.",
    "Windows 客机工具盘包含 spice-guest-tools 与 spice-webdavd 安装包，挂载后在客机中依次运行；Windows 98/XP 不支持。Linux 客机请安装 spice-vdagent 与 spice-webdavd。":
        "The Windows guest tools ISO contains spice-guest-tools and spice-webdavd; mount it and run the installers in order. Windows 98/XP is not supported. For Linux guests, install spice-vdagent and spice-webdavd.",
})

# P4 新增（存储池 / ISO 镜像库 / ISO 导入下载对话框 / 媒体选择弹层 / 查看菜单入口）
M.update({
    "下载镜像": "Download Image", "导入 ISO": "Import ISO", "ISO 文件": "ISO File",
    "/path/to/install.iso": "/path/to/install.iso",
    "目标池": "Target Pool", "下载地址": "Download URL", "SHA-256": "SHA-256",
    "可选，64 位十六进制": "Optional, 64 hex digits",
    "文件名": "File Name", "留空则按地址自动命名": "Leave empty to derive from URL",
    "下载需要系统已安装 aria2c；完成后自动导入默认存储池，并清理临时下载文件。":
        "Downloading requires aria2c installed on the system; the image is imported into the default storage pool automatically and temporary download files are cleaned up.",
    "导入会复制到目标存储池并占用池空间，原始文件保留。目标池需处于活动状态。":
        "Importing copies the image into the target storage pool and consumes pool space; the original file is kept. The target pool must be active.",
    "取消": "Cancel", "下载": "Download", "导入": "Import",
    "全部 %1": "All %1", "收藏 %1": "Favorites %1", "最近使用 %1": "Recent %1",
    "Windows %1": "Windows %1", "Linux %1": "Linux %1",
    "扫描目录 %1": "Scan Directories %1", "池内·%1 %2": "In Pool · %1 %2",
    "其他": "Other", "存储池 %1": "Pool %1", "扫描目录": "Scan Directory",
    "计算中…": "Calculating…", "读取失败": "Read Failed", "尚未计算": "Not Calculated",
    "ISO 镜像库": "ISO Library",
    "扫描目录与存储池中的安装镜像；支持本地导入与镜像源下载":
        "Install images in scan directories and storage pools; supports local import and download from mirrors",
    "导入 ISO…": "Import ISO…", "下载镜像…": "Download Image…", "刷新": "Refresh",
    "正在准备下载…": "Preparing download…", "正在导入 ISO… %1%": "Importing ISO… %1%",
    "取消下载": "Cancel Download",
    "搜索文件名、来源或路径…": "Search file name, source or path…",
    "最近使用": "Recently Used", "按名称": "By Name", "按大小": "By Size",
    "已挂载": "Mounted",
    "未找到 ISO 镜像；可使用「导入 ISO…」或将镜像放入扫描目录":
        "No ISO images found; use \"Import ISO…\" or place images into a scan directory",
    "正在扫描 ISO 目录…": "Scanning ISO directories…",
    "请选择左侧镜像查看详情": "Select an image on the left to view details",
    "已挂载到 %1": "Mounted to %1", "修改时间 %1": "Modified %1",
    "文件路径": "File Path", "来源": "Source",
    "计算 SHA-256": "Calculate SHA-256",
    "插入到虚拟机…": "Insert into Virtual Machine…", "弹出光驱": "Eject",
    "取消收藏": "Remove from Favorites", "收藏": "Favorite",
    "导入到池": "Import to Pool", "清理未用…": "Clean Up Unused…",
    "挂载目标需要存在光驱设备（CD/DVD）。运行中的虚拟机插入 ISO 后可在控制台「更换 ISO」中随时切换或弹出；清理只删除池内 ISO 卷，不会删除原始文件。":
        "The target must have a CD/DVD drive. After inserting an ISO into a running VM, switch or eject it anytime via \"Change ISO\" in the console; cleanup only deletes pool ISO volumes, not original files.",
    "清理未用 ISO": "Clean Up Unused ISO", "删除": "Delete",
    "没有满足条件的池内 ISO（90 天未使用）。":
        "No pool ISO volumes meet the criteria (unused for 90 days).",
    "将删除 %1 个池内 ISO 卷，原始文件不受影响：\n%2":
        "Will delete %1 pool ISO volume(s); original files are not affected:\n%2",
    "ISO 库 (%1)": "ISO Library (%1)", "存储池 (%1)": "Storage Pools (%1)",
    "运行中": "Running", "已暂停": "Paused", "已保存状态": "Saved State",
    "异常": "Error", "已关机": "Shut Down", "未知": "Unknown",
    "插入到虚拟机": "Insert into Virtual Machine",
    "请选择 ISO 镜像": "Please select an ISO image",
    "目标虚拟机": "Target Virtual Machine",
    "无光驱设备（CD/DVD），无法插入": "No CD/DVD drive; cannot insert",
    "当前状态不可更换介质": "Media cannot be changed in the current state",
    "没有可用的虚拟机": "No virtual machines available",
    "搜索 ISO 文件名、来源或路径…": "Search ISO file name, source or path…",
    "未找到 ISO 镜像": "No ISO images found", "插入": "Insert",
    "主页": "Home", "环境管家": "Environment Manager", "存储池": "Storage Pools",
    "管理 libvirt 存储池与卷；新建虚拟机的磁盘默认落在「默认池」":
        "Manage libvirt storage pools and volumes; new VM disks are created in the \"default pool\" by default",
    "默认池：%1": "Default Pool: %1", "新建存储池…": "New Storage Pool…",
    "搜索池名称或路径…": "Search pool name or path…",
    "按可用容量": "By Available Capacity", "活动": "Active", "停用": "Inactive",
    "%1 GiB 可用": "%1 GiB available",
    "没有匹配的存储池": "No matching storage pools",
    "正在读取存储池…": "Loading storage pools…",
    "请选择左侧存储池查看详情": "Select a storage pool on the left to view details",
    "默认池": "Default Pool", "类型 dir": "Type dir",
    "自动启动：%1": "Autostart: %1", "是": "Yes", "否": "No",
    "容量使用": "Capacity Usage", "%1 GiB / %2 GiB（%3%）": "%1 GiB / %2 GiB (%3%)",
    "卷数量": "Volumes", "%1 个": "%1", "可用空间": "Available Space",
    "%1 GiB": "%1 GiB", "新建虚拟机": "New Virtual Machine",
    "默认将磁盘创建到该池": "New VM disks are created in this pool by default",
    "默认池为 %1；可在下方设为默认池": "Default pool is %1; you can set it as default below",
    "设为默认池": "Set as Default Pool", "删除存储池…": "Delete Storage Pool…",
    "卷列表": "Volumes", "名称": "Name", "容量": "Capacity", "格式": "Format",
    "被引用": "Referenced By", "未引用": "Not Referenced",
    "该存储池暂无卷": "This storage pool has no volumes",
    "删除池仅移除定义，不删除目录中的文件；被虚拟机引用的池会阻止删除。":
        "Deleting a pool only removes its definition, not files in the directory; pools referenced by virtual machines cannot be deleted.",
    "新建目录池": "New Directory Pool", "例如：data": "e.g. data",
    "存储目录": "Storage Directory", "创建": "Create",
    "删除存储池": "Delete Storage Pool",
})

# P5 新增（环境管家 / 新建向导 / 九卡 / 卸载遮罩 / 步骤组件）
M.update({
    "新建虚拟机向导": "New Virtual Machine Wizard",
    "配置类型": "Configuration Type", "安装介质": "Installation Media",
    "客户机操作系统": "Guest Operating System", "名称和位置": "Name and Location",
    "硬件": "Hardware", "即将创建": "Ready to Create",
    "%1. %2": "%1. %2", "上一步": "Back", "取消": "Cancel",
    "创建中…": "Creating…", "完成": "Finish", "下一步": "Next",
    "环境管家": "Environment Manager",
    "检测 KVM / libvirt 运行环境；缺失项可一键安装或修复，检测结果与修改前一致":
        "Check the KVM / libvirt runtime environment; missing items can be installed or repaired in one click; results match the pre-change state",
    "尚未检测": "Not Checked", "重新检测": "Recheck",
    "一键安装缺失项": "Install Missing Items",
    "我已重启，重新检测": "I've Rebooted, Recheck", "稍后再说": "Later",
    "正在检测环境…": "Checking environment…",
    "正在准备环境检测…": "Preparing environment check…",
    "九项检测覆盖 CPU 虚拟化、KVM 内核模块、/dev/kvm 设备、组件包、libvirtd 服务、用户组权限、default 网络、default 存储池与 Win11 固件支持；检测不修改系统，安装/修复/卸载需管理员授权。":
        "The nine checks cover CPU virtualization, the KVM kernel module, /dev/kvm, component packages, libvirtd service, user group permissions, the default network, the default storage pool and Win11 firmware support; checks do not modify the system, while install/repair/uninstall require administrator authorization.",
    "卸载环境": "Uninstall Environment",
    "彻底删除 default 池内全部卷（池目录保留，不可恢复）":
        "Delete all volumes in the default pool (pool directory kept; irreversible)",
    "同时清除 libvirt 配置（/etc/libvirt）": "Also remove libvirt configuration (/etc/libvirt)",
    "卸载": "Uninstall",
    "CPU": "CPU", "核": "cores", "内存": "Memory", "磁盘": "Disk",
    "MiB": "MiB", "GiB": "GiB",
    "网络": "Network", "default（NAT）": "default (NAT)", "显示": "Display",
    "CPU 与内存范围按宿主资源与所选系统自动限制（Windows 98/XP/11 有额外下限/上限）；典型配置固定使用默认网络与显卡。":
        "CPU and memory ranges are limited by host resources and the selected OS (Windows 98/XP/11 add extra minimums/maximums); Typical config uses the default network and video model.",
    "（%1）": " (%1)", "、": ", ",
    "一键安装清单（%1）": "One-Click Install List (%1)",
    "一键修复": "One-Click Repair", "修复软件包": "Repair Packages",
    "卸载环境…": "Uninstall Environment…",
    "若检测到缺失，将在此显示安装进度、错误原因与修复建议；需要管理员权限时由系统 polkit 弹窗授权（最多 2 次：装包、加组/服务）。":
        "If anything is missing, installation progress, errors and repair suggestions appear here; administrator authorization is requested through the system polkit dialog (up to 2 times: packages, groups/services).",
    "取消安装": "Cancel Installation",
    "收起日志": "Hide Log", "查看日志": "View Log", "暂无日志": "No logs yet",
    "环境管家 (%1/%2)": "Environment Manager (%1/%2)",
    "未分类": "Uncategorized", "虚拟机名称": "VM Name",
    "字母、数字、点、下划线、连字符": "Letters, digits, dot, underscore, hyphen",
    "所属文件夹": "Folder", "存储位置": "Storage Location",
    "磁盘格式": "Disk Format",
    "存储位置默认跟随设置的默认池（缺失时回退 default 或首个可用池）；创建前会校验名称唯一性与可用空间。":
        "The storage location follows the configured default pool (falling back to default or the first available pool); name uniqueness and free space are validated before creation.",
    "ISO 文件": "ISO File", "从 ISO 库选择": "Choose from ISO Library",
    "稍后安装操作系统": "Install the operating system later",
    "已识别：%1": "Detected: %1",
    "支持本地 .iso 文件；若文件对 qemu 用户不可读，创建时会自动导入所选存储池。":
        "Local .iso files are supported; if the file is not readable by the qemu user, it is imported into the selected pool on creation.",
    "固件：%1": "Firmware: %1",
    "创建后启动虚拟机": "Start the virtual machine after creation",
    "点击「完成」开始创建；校验失败会停留在对应步骤并显示原因（名称重复、空间不足或系统限制）。":
        "Click Finish to create; validation failures stay on the relevant step with the reason (duplicate name, insufficient space or OS limits).",
    "选择配置类型": "Choose Configuration Type",
    "典型配置只需填写关键项即可创建；自定义配置可额外调整显卡、磁盘格式、固件与网络等选项。":
        "Typical needs only the key items; Custom additionally exposes video model, disk format, firmware and network options.",
    "典型（推荐）": "Typical (Recommended)",
    "仅配置关键项：安装介质、系统类型、名称和位置、CPU/内存/磁盘。":
        "Key items only: installation media, OS type, name and location, CPU/memory/disk.",
    "自定义（高级）": "Custom (Advanced)",
    "在典型配置基础上，额外显示显卡型号、磁盘格式与网络适配器等高级项。":
        "Everything in Typical plus video model, disk format and network adapter options.",
})

# P5 补充：九卡片 QML 侧英文映射（标题/三态/通过项复述/修复建议/动作标签）
M.update({
    "CPU 虚拟化": "CPU Virtualization",
    "KVM 内核模块": "KVM Kernel Module",
    "/dev/kvm 设备": "/dev/kvm Device",
    "组件包": "Component Packages",
    "libvirtd 服务": "libvirtd Service",
    "用户组权限": "User Group Permissions",
    "default 网络": "default Network",
    "default 存储池": "default Storage Pool",
    "Win11 就绪度": "Win11 Readiness",
    "正常": "Normal", "注意": "Warning", "需处理": "Action Needed",
    "硬件虚拟化已启用": "Hardware virtualization is enabled",
    "kvm 模块已加载": "kvm module is loaded",
    "/dev/kvm 可读写": "/dev/kvm is readable and writable",
    "所需组件均已安装": "All required packages are installed",
    "服务正在运行": "Service is running",
    "当前用户已在 libvirt 组": "Current user is in the libvirt group",
    "NAT 网络已激活": "NAT network is active",
    "存储池已激活": "Storage pool is active",
    "OVMF 与 vTPM 已就绪": "OVMF and vTPM are ready",
    "需在 BIOS/UEFI 中开启 CPU 虚拟化（VT-x / AMD-V），本应用无法代改。":
        "Enable CPU virtualization (VT-x / AMD-V) in BIOS/UEFI; this app cannot change it.",
    "当前无硬件虚拟化，虚拟机只能以 TCG 软件模拟运行，性能明显下降。":
        "No hardware virtualization is available; VMs can only run in slow TCG software emulation.",
    "KVM 内核模块未加载：可尝试重载 kvm 模块，或重启后再检测。":
        "The KVM kernel module is not loaded: reload the kvm module or reboot and recheck.",
    "虚拟化能力存在但 /dev/kvm 不存在：请确认虚拟化设备已透传，或宿主机已开启嵌套虚拟化；这不是用户组权限问题。":
        "Virtualization is available but /dev/kvm is missing: check that the virtualization device is passed through or that nested virtualization is enabled on the host; this is not a user group issue.",
    "当前用户不在 libvirt/kvm 组：加入后需重启系统才能生效。":
        "The current user is not in the libvirt/kvm groups: joining requires a system reboot to take effect.",
    "权限已写入，但当前会话尚未生效：请重启系统。":
        "Permissions were written, but this session is not effective yet: please reboot the system.",
    "缺少 KVM 组件包：可用一键安装补齐。":
        "Missing KVM component packages: use One-Click Install to add them.",
    "软件包处于半配置状态：需修复包系统后再继续。":
        "Packages are in a half-configured state: repair the package system before continuing.",
    "libvirtd 不可连接：可尝试启动服务；仍失败请查看服务日志。":
        "libvirtd is not reachable: try starting the service; if it still fails, check the service log.",
    "default 网络缺失或未激活：可自动定义、启动并设为自启。":
        "The default network is missing or inactive: it can be defined, started and set to autostart automatically.",
    "default 存储池缺失或未激活：可自动定义、启动并设为自启。":
        "The default storage pool is missing or inactive: it can be defined, started and set to autostart automatically.",
    "缺少 ovmf / swtpm：补齐后可创建 Win11 虚拟机。":
        "Missing ovmf / swtpm: install them to create Windows 11 VMs.",
    "一键安装": "One-Click Install", "修复软件包": "Repair Packages",
    "加入用户组": "Join User Groups", "重启生效": "Reboot to Apply",
    "启动服务": "Start Service", "自动补齐": "Auto Configure",
})

# P6 新增（控制台工具栏 / 画面浮层 / 状态栏）
M.update({
    "ISO…": "ISO…", "CAD": "CAD", "适应": "Fit", "全屏": "Full Screen",
    "截图": "Screenshot", "外部显示": "External Display", "断开": "Disconnect",
    "已适应窗口": "Fitted to window",
    "已切换到 1:1 显示；可用鼠标滚轮缩放": "Switched to 1:1 display; use the mouse wheel to zoom",
    "控制台服务不可用": "Console service unavailable",
    "已断开显示（虚拟机电源未改变）": "Display disconnected (VM power unchanged)",
    "按 Ctrl+Alt 释放鼠标和键盘 · 点击画面后键盘输入转发到客户机 · 滚轮缩放":
        "Press Ctrl+Alt to release mouse and keyboard · click the display to forward keyboard input to the guest · scroll to zoom",
    "请确认": "Please Confirm", "确定": "OK",
    "控制台未连接": "Console not connected",
    "正在连接 %1…": "Connecting to %1…",
    "SPICE %1": "SPICE %1",
})


# P8（真机端对 + 英文标签统一）：Env 汇总/宿主/失败详情、SPICE 错误、主页/侧栏英文精简
M.update({
    "九项检测全部正常": "All nine checks passed",
    "九项检测：正常 %1 · 注意 %2 · 需处理 %3": "Checks: %1 OK · %2 attention · %3 need action",
    "%1 / %2 项就绪": "%1 / %2 ready",
    "CPU %1 线程": "CPU: %1 threads",
    "内存 %1 GiB": "Memory: %1 GiB",
    "宿主资源未知": "Host resources unknown",
    "libvirt 尚未连接": "libvirt is not connected yet",
    "等待 libvirt 快照": "Waiting for libvirt snapshot",
    "SPICE 认证失败": "SPICE authentication failed",
    "SPICE 连接错误": "SPICE connection error",
    "SPICE 显示模块未编译（缺少 spice-client-glib-2.0），可改用外部 virt-viewer 显示":
        "SPICE display module is not compiled in (missing spice-client-glib-2.0); use external virt-viewer instead",
    "使用向导选择 ISO 并创建虚拟机": "Create a VM from an ISO image",
    "从备份目录导入已有虚拟机": "Import an existing VM from a backup",
    "管理可用的安装镜像": "Manage available ISO images",
    "环境缺失 %1 项，创建虚拟机前需要修复。":
        "%1 environment item(s) missing; fix before creating a VM.",
    "环境管家 (%1/%2)": "Env (%1/%2)",
    "新建虚拟机": "New VMs",
    "强制关机": "Force Shut Down",
    "强制重启": "Force Reboot",
    "客户机系统": "Guest OS",
})


# P9（入口接线）：关于对话框 + 导入虚拟机对话框
M.update({
    "关于 KVM 助手": "About KVM Assistant",
    "版本 %1": "Version %1",
    "deepin 上的 KVM 虚拟机助手：环境检查、虚拟机生命周期管理、向导安装、存储池与 ISO 镜像管理。":
        "KVM virtual machine assistant for deepin: environment checks, VM lifecycle management, guided installation, storage pools and ISO image management.",
    "许可证：GPL-3.0-or-later": "License: GPL-3.0-or-later",
    "主页：%1": "Homepage: %1",
    "关闭": "Close",
    "从备份目录导入": "Import from Backup Directory",
    "备份磁盘会复制到所选存储池，并生成新的 UUID、MAC 与磁盘路径；恢复后需手动开机。":
        "Backup disks are copied to the selected storage pool with new UUID, MAC and disk paths; start the VM manually after restoring.",
    "备份目录": "Backup Directory",
    "/path/to/backup": "/path/to/backup",
    "检查备份": "Inspect Backup",
    "来源虚拟机": "Source VM",
    "%1 · %2 块磁盘%3": "%1 · %2 disk(s)%3",
    " · UEFI": " · UEFI",
    "新名称": "New Name",
    "导入后的虚拟机名称": "Name of the imported VM",
    "目标存储池": "Target Storage Pool",
    "请选择或输入备份目录": "Select or enter a backup directory",
    "备份目录无效": "Invalid backup directory",
    "开始导入": "Start Import",
    "强制关机、强制重启、放弃保存状态前需二次确认":
        "Require confirmation before force shutdown, force reboot and discarding saved state",
})


# P10（首选项补全）：常规/显示/ISO 与下载/存储/关于 五分类全部设置项
M.update({
    "配置后端不可用，此处修改不会保存。":
        "Configuration backend unavailable; changes here will not be saved.",
    "ISO 与下载": "ISO and Downloads",
    "存储": "Storage",
    "行为": "Behavior",
    "自动续装": "Auto Resume",
    "重启系统后自动续装环境":
        "Resume environment setup automatically after system restart",
    "默认使用内置 SPICE 控制台；缺少 SPICE 组件时自动回退外部 virt-viewer。":
        "Uses the built-in SPICE console by default; falls back to external virt-viewer when SPICE components are missing.",
    "外部查看器": "External Viewer",
    "自动打开显示": "Open Display Automatically",
    "创建或开机后自动打开显示":
        "Automatically open the display after creation or power-on",
    "标签页模式": "Tabbed Mode",
    "开启后集中管理已打开的显示窗口，点标签把对应窗口置前；关闭标签即关闭该显示。virt-viewer 仍是独立窗口，无法嵌入主窗口。":
        "Manage open display windows in one place; click a tab to bring its window to front and close the tab to close that display. virt-viewer remains a separate window and cannot be embedded.",
    "单窗口标签页模式（集中管理已打开的显示）":
        "Single-window tabbed mode (manage open displays together)",
    "ISO 镜像库的扫描目录与下载加速；路径为空时使用默认目录。":
        "Scan directories and download acceleration for the ISO library; empty paths use the default directory.",
    "ISO 目录": "ISO Directories",
    "起始目录": "Start Directory",
    "未设置（使用主目录）": "Not set (use home directory)",
    "扫描目录": "Scan Directories",
    "每行一个目录，例如 /home/user/ISO；保存时自动去空、去重并规范化。":
        "One directory per line, e.g. /home/user/ISO; blank entries are removed, duplicates dropped and paths normalized on save.",
    "每行一个目录，例如 /home/user/ISO": "One directory per line, e.g. /home/user/ISO",
    "保存目录设置": "Save Directory Settings",
    "ISO 目录设置已保存。": "ISO directory settings saved.",
    "保存失败：配置后端不可用或只读，设置未生效。":
        "Save failed: configuration backend unavailable or read-only; settings were not applied.",
    "预取加速": "Prefetch Acceleration",
    "安装或升级前用 aria2 预取软件包（会多一次授权）":
        "Prefetch packages with aria2 before install or upgrade (requires one extra authorization)",
    "默认存储池用于新建虚拟机与 ISO 导入；不存在时回退 default 或首个可用池。":
        "The default storage pool is used for new VMs and ISO imports; falls back to default or the first available pool if missing.",
    "默认存储池": "Default Storage Pool",
    "保存默认池": "Save Default Pool",
    "默认存储池已保存。": "Default storage pool saved.",
    "应用": "Application",
    "许可证": "License",
})


# P11（VM 标签摘要与运行态主按钮）
M.update({
    "%1 块 · %2 GiB": "%1 disk(s) · %2 GiB",
    "%1 个快照": "%1 snapshot(s)",
    "无快照": "No snapshots",
    "虚拟机运行中": "Virtual machine is running",
    "虚拟机已暂停": "Virtual machine is paused",
    "虚拟机已保存状态": "Virtual machine is saved",
})


# P12（第 6 项）：快照克隆、库右键完整动作、快捷键对话框、状态栏动态值
M.update({
    "更换 ISO…": "Change ISO…",
    "重命名…": "Rename…",
    "备注…": "Note…",
    "删除…": "Delete…",
    "快照控制器不可用": "Snapshot controller unavailable",
    "克隆会复制磁盘（保留内部快照），新域使用新 UUID、MAC 与磁盘路径；克隆后需手动开机。":
        "Cloning copies the disks (internal snapshots are preserved); the new domain uses a new UUID, MAC and disk paths. Start it manually after cloning.",
    "NAT": "NAT",
    "仅主机": "Host-Only",
    "按 Ctrl+Alt 将鼠标和键盘释放回本机":
        "Press Ctrl+Alt to release mouse and keyboard back to the host",
    "虚拟机已崩溃": "Virtual machine has crashed",
    "硬盘: %1": "Disk: %1",
    "就绪": "Ready",
    "异常": "Error",
    "USB: %1": "USB: %1",
    "有设备": "Connected",
    "无设备": "None",
    "显示: %1": "Display: %1",
    "重命名虚拟机": "Rename Virtual Machine",
    "克隆虚拟机": "Clone Virtual Machine",
    "删除虚拟机": "Delete Virtual Machine",
    "虚拟机操作": "Virtual Machine Action",
    "为 %1 设置新的名称。": "Set a new name for %1.",
    "为 %1 记录备注（随配置保存）。": "Add a note for %1 (saved with the configuration).",
    "将 %1 的磁盘与配置导出到目录（需先关机）。":
        "Export the disks and configuration of %1 to a directory (power off first).",
    "删除虚拟机 %1 后不可恢复。": "Deleting virtual machine %1 cannot be undone.",
    "磁盘卷": "Disk Volumes",
    "同时删除磁盘卷（不可恢复）": "Also delete disk volumes (cannot be undone)",
    "虚拟机日志 - %1": "Virtual Machine Log - %1",
    "虚拟机日志": "Virtual Machine Log",
    "读取 /var/log/libvirt/qemu/%1.log 需要系统授权（polkit）。":
        "Reading /var/log/libvirt/qemu/%1.log requires system authorization (polkit).",
    "正在读取日志…（可能需要授权）": "Reading log… (authorization may be required)",
    "暂无日志内容": "No log content",
})


# P13（剩余小项）：显示后端设置、工具栏快照下拉、环境 chip、客机工具/高级日志入口
M.update({
    "发送快捷键、查看日志、打开控制台与探测快照能力。":
        "Send hotkeys, view logs, open the console and probe snapshot capabilities.",
    "日志": "Logs",
    "读取 /var/log/libvirt/qemu/%1.log（需要系统授权）":
        "Reads /var/log/libvirt/qemu/%1.log (requires system authorization)",
    "显示与引导选项请在 硬件 页签调整。":
        "Adjust display and boot options on the Hardware tab.",
    "已切换为外部显示后端，请点击工具栏“外部显示”打开 virt-viewer":
        "Switched to the external display backend; click “External Display” in the toolbar to open virt-viewer",
    "拍摄快照…": "Take Snapshot…",
    "显示后端": "Display Backend",
    "控制台后端": "Console Backend",
    "选择内置 SPICE 控制台或外部 virt-viewer；缺少 SPICE 组件时自动回退外部。":
        "Choose the built-in SPICE console or external virt-viewer; falls back to external when SPICE components are missing.",
    "内置控制台": "Built-in Console",
    "显示后端已保存。": "Display backend saved.",
    "外部 virt-viewer": "External virt-viewer",
    "外部程序": "External Program",
    "留空则从 PATH 查找 virt-viewer": "Leave empty to find virt-viewer in PATH",
    "保存外部程序": "Save External Program",
    "外部查看器路径已保存。": "External viewer path saved.",
    "当前使用外部显示后端，请点击工具栏“外部显示”打开 virt-viewer":
        "Using the external display backend; click “External Display” in the toolbar to open virt-viewer",
    "工具盘已缓存": "Tools ISO cached",
    "未缓存": "Not cached",
    "尚未下载 Windows 客机工具盘：请将 spice-guest-tools.iso 放入缓存目录，或 Linux 客机改用下方安装命令。":
        "Windows guest tools ISO is not available yet: place spice-guest-tools.iso in the cache directory, or use the Linux install command below.",
    "配置控制器不可用": "Config controller unavailable",
    "已将客机工具盘挂载到当前虚拟机光驱。":
        "Guest tools ISO mounted to the current VM's CD-ROM.",
    "刷新状态": "Refresh Status",
    "已刷新工具盘缓存状态。": "Tools cache status refreshed.",
    "未找到工具盘缓存。": "No cached tools ISO found.",
    "Linux 客机工具": "Linux Guest Tools",
    "安装命令": "Install Command",
    "复制命令": "Copy Command",
    "Linux 安装命令已复制到剪贴板，请在客机终端中粘贴执行并重启客机。":
        "Linux install command copied to clipboard; paste and run it in the guest terminal, then reboot the guest.",
    "未找到本机缓存的 Windows 客机工具盘":
        "No cached Windows guest tools ISO found on this host",
})


# P14（菜单栏补全 / 标签右键菜单 / 全屏隐藏 chrome / 关闭确认）
M.update({
    "退出 KVM 助手": "Exit KVM Assistant",
    "退出": "Exit",
    "以下虚拟机仍在运行：%1。关闭窗口不会关闭虚拟机，确定退出吗？":
        "The following virtual machines are still running: %1. Closing the window will not stop them. Exit anyway?",
    "以下虚拟机仍在运行：%1。退出应用不会关闭虚拟机，确定退出吗？":
        "The following virtual machines are still running: %1. Exiting the app will not stop them. Exit anyway?",
    "新建文件夹…": "New Folder…",
    "使用文档": "Documentation",
    "新建文件夹": "New Folder",
    "在库中新建一个文件夹，用于归类虚拟机。":
        "Create a folder in the library to organize virtual machines.",
    "文件夹名称": "Folder Name",
    "例如：工作": "e.g. Work",
    "新建": "Create",
    "关闭标签": "Close Tab",
    "关闭其他标签": "Close Other Tabs",
    "关闭全部标签": "Close All Tabs",
    "在库中定位": "Locate in Library",
})

# P15（中优先级收尾）：主题模式/启动行为/下载目录、CD/DVD 复用 ISO 弹层、客机工具下载/检查更新
M.update({
    "浏览…": "Browse…",
    "从 ISO 库选择": "Choose from ISO Library",
    "“浏览…”以上次使用的 ISO 目录作为起始位置；也可从 ISO 库选择已扫描或池内的镜像。":
        "“Browse…” starts from the last used ISO directory; you can also choose a scanned or pooled image from the ISO library.",
    "选择 ISO 镜像": "Choose ISO Image",
    "ISO 镜像 (*.iso)": "ISO Images (*.iso)",
    "所有文件 (*)": "All Files (*)",
    "已将「%1」插入到「%2」的光驱": "Inserted “%1” into the CD-ROM of “%2”",
    "ISO 控制器不可用": "ISO controller unavailable",
    "主题": "Theme",
    "主题模式": "Theme Mode",
    "默认跟随桌面亮/暗主题；也可强制使用亮色或暗色。":
        "Follows the desktop light/dark theme by default; you can also force light or dark.",
    "主题模式已保存。": "Theme mode saved.",
    "亮色": "Light",
    "暗色": "Dark",
    "启动行为": "Startup Behavior",
    "恢复上次会话会重新打开上次的 VM 标签与工具标签（已不存在的 VM 自动跳过）。":
        "Restoring the last session reopens the previous VM and tool tabs (missing VMs are skipped).",
    "总是显示主页": "Always Show Home",
    "启动行为已保存。": "Startup behavior saved.",
    "恢复上次会话": "Restore Last Session",
    "显示行为": "Display Behavior",
    "开启后开机或创建虚拟机会自动打开对应的 VM 标签并显示内嵌控制台；外部 virt-viewer 仍从工具栏“外部显示”打开。":
        "When enabled, starting or creating a VM automatically opens its VM tab with the embedded console; external virt-viewer is still opened via “External Display” in the toolbar.",
    "下载目录": "Download Directory",
    "Windows 客机工具盘等下载文件的保存目录；留空使用默认缓存目录。":
        "Directory for downloaded files such as the Windows guest tools ISO; leave empty to use the default cache directory.",
    "未设置（使用默认缓存目录）": "Not set (use default cache directory)",
    "重新下载工具盘": "Redownload Tools ISO",
    "下载工具盘": "Download Tools ISO",
    "正在从 spice-space.org 下载官方安装包并生成工具盘…":
        "Downloading official installers from spice-space.org and building the tools ISO…",
    "检查更新": "Check for Updates",
    "正在检查工具更新…": "Checking for tools updates…",
    "（无补充组）": "(no supplementary groups)",
    "当前登录用户：%1": "Current user: %1",
    "会话补充组 GID：%1": "Session supplementary GIDs: %1",
    "libvirt 组：已在 /etc/group=%1，本会话生效=%2":
        "libvirt group: in /etc/group=%1, effective in session=%2",
    "kvm 组：已在 /etc/group=%1，本会话生效=%2":
        "kvm group: in /etc/group=%1, effective in session=%2",
    "诊断：当前用户尚未写入 libvirt/kvm 组，请重新执行加组（需授权）。":
        "Diagnosis: the current user is not yet in the libvirt/kvm groups; run Join User Groups again (authorization required).",
    "诊断：组已写入，但本进程启动时的补充组快照不含这些组。请重启系统后重新打开本应用——会话期间新加入的组不会自动刷新到已运行的进程。":
        "Diagnosis: the groups were written, but the supplementary group snapshot from process start does not include them. Reboot the system and reopen this app — groups added during a session do not refresh in running processes.",
    "诊断：libvirt/kvm 组已在本会话生效。若仍提示，请点击「重新检测」继续配置。":
        "Diagnosis: the libvirt/kvm groups are effective in this session. If the hint remains, click Recheck to continue.",
    "CPU 未提供 vmx/svm 虚拟化标志": "CPU does not expose vmx/svm virtualization flags",
    "kvm_intel / kvm_amd 未加载": "kvm_intel / kvm_amd not loaded",
    "设备文件不存在，无法硬件加速": "Device file missing; hardware acceleration unavailable",
    "存在但当前用户不可读写": "Exists but not readable/writable by the current user",
    "已加入组，当前会话未生效": "Group joined, not effective in current session",
    "当前用户不在 libvirt/kvm 组": "Current user is not in the libvirt/kvm group",
    "尚未定义": "Not defined yet",
    "已定义但未激活": "Defined but inactive",
    "已激活，未设开机自启": "Active, autostart disabled",
    "缺少 %1": "Missing %1",
    "无法连接 libvirt": "Unable to connect to libvirt",
})

# P16（ISO 选择与更换流程 + QEMU 最小只读授权）：IsoMediaPanel / MediaPickerPopup / MediaStep 及少量补齐项
M.update({
    "%1 MiB": "%1 MiB",
    "%1 核": "%1 cores",
    "%1 块磁盘": "%1 disk(s)",
    "无磁盘": "No disks",
    "安装镜像": "Install image",
    "%1 块网卡": "%1 NIC(s)",
    "无网卡": "No NICs",
    "名称、位置、备注": "Name, location, notes",
    "关机方式 · 自启": "Power off / autostart",
    "%1 个快照": "%1 snapshot(s)",
    "共享目录": "Shared folders",
    "自动安装 · 增强会话": "Auto install / enhanced session",
    "固件 · 引导": "Firmware / boot",
    "SPICE": "SPICE",
    "内嵌显示 · %1": "Embedded display · %1",
    "鼠标键盘已捕获 · Ctrl+Alt 释放": "Mouse/keyboard captured · Ctrl+Alt to release",
    "已暂停": "Paused",
    "运行中": "Running",
    "已保存状态": "Saved State",
    "已关机": "Shut Down",
    "虚拟机": "Virtual Machine",
    "刷新": "Refresh",
    "工具": "Tools",
    "已保存": "Saved",
    "已崩溃": "Crashed",
    "本地文件": "Local file",
    "本地文件 · 仅本次": "Local file · This session only",
    "搜索 ISO 文件名或来源…": "Search ISO name or source…",
    "无法识别拖入的文件": "Unable to recognize the dropped file",
    "仅支持 .iso 镜像文件": "Only .iso image files are supported",
    "选择 ISO 镜像": "Select ISO Image",
    "ISO 镜像 (*.iso)": "ISO Images (*.iso)",
    "所有文件 (*)": "All Files (*)",
    "移除": "Remove",
    "拖拽 ISO 文件到此处，或点击浏览本地文件":
        "Drag an ISO file here, or click to browse for a local file",
    "仅用于本次，不加入 ISO 库；也可直接从下方 ISO 库选择":
        "Used for this session only; not added to the ISO Library. You can also pick from the ISO Library below.",
    "浏览文件…": "Browse Files…",
    "仅授予 QEMU 用户只读权限，不复制文件，不加入 ISO 库。":
        "Grants read-only access to the QEMU user only; does not copy the file or add it to the ISO Library.",
    "正在申请授权…": "Requesting permission…",
    "允许 QEMU 读取此文件（需管理员授权）":
        "Allow QEMU to Read This File (admin authorization required)",
    "允许 QEMU 读取此文件": "Allow QEMU to Read This File",
    "将弹出系统授权窗口": "A system authorization dialog will appear",
    "从 ISO 库选择": "Choose from ISO Library",
    "仅显示库中已有镜像 · 单击即可选用":
        "Only images already in the library are shown · Click to select",
    "ISO 库": "ISO Library",
    "已挂载": "Mounted",
    "未找到匹配的 ISO 镜像": "No matching ISO images found",
    "ISO 库中暂无镜像；可点击“浏览文件…”选择本地 ISO":
        "No images in the ISO Library yet; click “Browse Files…” to select a local ISO",
    "授权失败": "Authorization failed",
    "更换 ISO 镜像": "Change ISO Image",
    "QEMU 当前无法读取此文件，需要授予只读访问权限。":
        "QEMU cannot read this file. Read-only access is required.",
    "请先允许 QEMU 读取该文件，或改选 ISO 库中的镜像。":
        "Allow QEMU to read this file first, or choose an image from the ISO Library.",
    "ISO 库仅展示库中已有镜像；浏览的本地文件仅本次使用，不写入库。":
        "The ISO Library shows only images already in it; browsed local files are used for this session only and are not added to the library.",
    "使用此 ISO": "Use This ISO",
    "本次仅创建空磁盘；创建完成后可在虚拟机设置中挂载 ISO。":
        "An empty disk will be created; you can attach an ISO later in the virtual machine settings.",
    "浏览或拖入的本地 ISO 仅用于本次，不加入 ISO 库；若 QEMU 无法读取，将仅申请该文件的最小只读权限，不复制文件。":
        "Browsed or dropped local ISOs are used for this session only and are not added to the ISO Library. If QEMU cannot read the file, only minimal read-only access to that file will be requested; the file will not be copied.",
    "设置修改会立即保存": "Settings changes are saved immediately",
    "关闭": "Close",
    "语言、主题、确认与启动": "Language, theme, confirmations and startup",
    "显示后端与外部程序": "Display backend and external programs",
    "扫描目录与下载设置": "Scan directories and download settings",
    "版本与许可证": "Version and license",
    "虚拟机已保存运行状态，恢复后可继续使用。":
        "The virtual machine has a saved state and can be resumed later.",
    "虚拟机处于异常状态，请打开设置或查看日志排查。":
        "The virtual machine is in an error state. Open settings or check the logs.",
    "正在读取虚拟机状态…": "Reading virtual machine state…",
    "此虚拟机当前处于关机状态。启动后将在内嵌控制台中显示画面。":
        "This virtual machine is powered off. The embedded console will display its screen once started.",
})

# P17（向导硬件步骤：名称校验提示、内存单位、网络选择）
M.update({
    "GB": "GB",
    "（未激活）": " (inactive)",
    "= %1 MiB": "= %1 MiB",
    "CPU 与内存范围按宿主资源与所选系统自动限制（Windows 98/XP/11 有额外下限/上限）；网络可选本机已定义的虚拟网络，显卡在自定义配置中可选。":
        "CPU and memory ranges are limited automatically by host resources and the selected OS (Windows 98/XP/11 have extra lower/upper limits); choose from virtual networks defined on this host; the video model is configurable in custom mode.",
    "例如 win11-lab": "e.g. win11-lab",
    "仅支持英文字母、数字、点、下划线和连字符（不支持中文和空格）":
        "Only letters, digits, dots, underscores and hyphens are allowed (no Chinese characters or spaces)",
})

# P18（设置界面重构：网络适配器三卡片 + 高级折叠区、移除顶部提醒条、各子页文案统一）
M.update({
    "修改多个字段后点击保存会合并为一次保存；运行中的冷修改（内存/处理器/显卡/引导顺序）保存后需重启生效；磁盘增删改、克隆、备份导出与快照探测需关机后进行，运行中已置灰。":
        "Multiple field changes are combined into one save; cold changes on a running VM (memory/processor/video/boot order) take effect after rebooting; adding/removing/resizing disks, cloning, backup export and snapshot probing require the VM to be shut down and are disabled while running.",
    "当前配置": "Current Configuration",
    "运行状态": "Running State",
    "范围 256 MB 至宿主物理内存；支持切换 MB/GB 显示单位，实际大小不变。":
        "Range: 256 MB to host physical memory; switch between MB/GB display units without changing the actual size.",
    "可分配范围 1 至宿主核心数 %1；多于 1 核时需客户机系统支持多核。":
        "Range: 1 to %1 host cores; more than 1 core requires guest OS multi-core support.",
    "调整启动设备顺序；冷修改保存后需重启虚拟机生效。":
        "Adjust the boot device order; this cold change takes effect after saving and rebooting the virtual machine.",
    "默认硬盘优先，系统安装完成后会自动从硬盘启动；如需重新从 ISO 安装，请把 CD/DVD 上移到硬盘之前。开机自启开关在 选项 › 电源管理 设置。":
        "Hard disk is preferred by default, so after installation the system boots from disk automatically. To reinstall from an ISO, move CD/DVD above the hard disk. Configure autostart in Options › Power Management.",
    "选择显卡型号；冷修改保存后需重启虚拟机生效。":
        "Choose the video model; this cold change takes effect after saving and rebooting the virtual machine.",
    "选择 ISO 镜像并挂载到光驱；挂载/弹出会立即生效，无需保存。":
        "Select an ISO image to mount in the optical drive; mounting/ejecting takes effect immediately without saving.",
    "磁盘增删改需在关机状态下进行；运行中相关操作已置灰。":
        "Adding, removing, or resizing disks requires the virtual machine to be shut down; these actions are disabled while running.",
    "正在添加磁盘…": "Adding disk…",
    "正在扩容磁盘…": "Resizing disk…",
    "正在迁移磁盘…": "Migrating disk…",
    "正在挂载 ISO…": "Mounting ISO…",
    "正在弹出光驱…": "Ejecting disc…",
    "正在移除磁盘…": "Removing disk…",
    "扩容后需在客户机内扩展分区/文件系统（Linux：growpart + resize2fs/xfs_growfs；Windows：磁盘管理）。":
        "After resizing, extend the partition/filesystem inside the guest (Linux: growpart + resize2fs/xfs_growfs; Windows: Disk Management).",
    "“浏览…”以上次使用的 ISO 目录作为起始位置；也可从 ISO 库选择已扫描或池内的镜像；本地文件仅本次使用，不写入 ISO 库。":
        "“Browse…” starts from the last used ISO directory; you can also choose a scanned or pooled image from the ISO library; local files are used for this session only and are not added to the ISO Library.",
    # 网络适配器（三卡片 + 摘要 + 表头 + 高级区）
    "已接入": "Connected",
    "未接入": "Not connected",
    "已连接": "Connected",
    "仅主机": "Host-Only",
    "选择虚拟机如何上网；修改会立即生效，无需点击保存。":
        "Choose how the virtual machine connects; changes take effect immediately without saving.",
    "正在读取网络配置…": "Reading network configuration…",
    "已接入 NAT，可上网": "Connected to NAT — internet access available",
    "已接入 NAT，正在获取 IP 地址": "Connected to NAT — obtaining IP address",
    "仅接入仅主机网络（不能上外网）": "Host-Only network only (no internet access)",
    "尚未接入任何网络，虚拟机无法上网":
        "Not connected to any network; the virtual machine cannot access the internet",
    "IP 地址：%1": "IP address: %1",
    "IP 地址：-": "IP address: -",
    "可上网": "Online",
    "未联网": "Offline",
    "能上网，适合大多数场景；外部机器访问不到虚拟机。":
        "Internet access, suitable for most cases; not reachable from external machines.",
    "重新接入 NAT": "Reconnect NAT",
    "接入 NAT（推荐）": "Connect NAT (recommended)",
    "仅主机（Host-Only）": "Host-Only",
    "仅与宿主机互通，不能上外网；适合隔离测试。":
        "Communicates with the host only, no internet access; suitable for isolated testing.",
    "重新接入仅主机": "Reconnect Host-Only",
    "接入仅主机": "Connect Host-Only",
    "桥接": "Bridged",
    "二期": "Phase 2",
    "局域网内可见；宿主仅无线网卡，桥接入口暂未开放。":
        "Visible on the LAN; the host has only a wireless NIC, so bridging is not yet available.",
    "暂不可用": "Unavailable",
    "虚拟机已关机：接入状态与网卡配置会写入，IP 地址需开机后获取。":
        "The virtual machine is shut down: connection state and adapter settings are written; the IP address appears after powering on.",
    "型号": "Model",
    "MAC 地址": "MAC Address",
    "没有网卡：请在下方「高级设置」中添加，或直接选择上方的上网方式。":
        "No adapters: add one under \"Advanced\" below, or choose a connection mode above.",
    "▾ 高级设置：添加 / 移除网卡": "▾ Advanced: add / remove adapters",
    "▸ 高级设置：添加 / 移除网卡": "▸ Advanced: add / remove adapters",
    "多网卡 / 指定 MAC 时使用": "For multiple adapters or a specific MAC",
    "自动（按客户机系统选择）": "Auto (by guest OS)",
    "连接网络": "Connect to Network",
    "NAT 网络（default）· 能上网": "NAT network (default) · internet access",
    "仅主机（hostonly0）· 不能上外网": "Host-Only (hostonly0) · no internet access",
    "添加网卡": "Add Adapter",
    "正在添加网卡…": "Adding adapter…",
    "移除所选（%1）": "Remove Selected (%1)",
    "移除所选网卡": "Remove Selected Adapter",
    "正在移除网卡…": "Removing adapter…",
    "网卡操作会立即生效；运行中新增网卡若热插失败，会在下次开机后生效。":
        "Adapter changes take effect immediately; if hot-plugging fails on a running VM, the new adapter takes effect after the next boot.",
    # 第 2 批窗口装饰：标题栏按钮 ToolTip / 无障碍名称
    "最小化": "Minimize",
    "最大化": "Maximize",
    "还原": "Restore",
    # 第 4 批控件状态与可访问性：数值步进按钮 / 折叠帮助无障碍名称
    "增加": "Increase",
    "减少": "Decrease",
    "展开说明": "Show Help",
    "收起说明": "Hide Help",
    # 第 4 批：快照树节点折叠/展开无障碍名称
    "折叠": "Collapse",
    "展开": "Expand",
    # 第 6 批：原生输入控件无障碍名称新增源串（单位/排序/串口控制台）
    "排序方式": "Sort By",
    "内存单位": "Memory Unit",
    "单位": "Unit",
    "串口输出": "Serial Output",
    "串口命令": "Serial Command",
    "串口控制台": "Serial Console",
    "输入命令后回车发送到客户机串口…":
        "Type a command and press Enter to send it to the guest serial port…",
    # 2.0.21 网络编辑器与私有网络
    "hostonly0（仅主机）": "hostonly0 (Host-Only)",
    "私有网络 %1（%2）": "Private network %1 (%2)",
    "网络编辑器…": "Network Editor…",
    "网络编辑器": "Network Editor",
    "NAT 网络（正常上网）": "NAT Network (Internet access)",
    "仅主机网络（只和本机互通）": "Host-Only Network (host only)",
    "私有网络 · %1": "Private Network · %1",
    "其它网络 · %1": "Other Network · %1",
    "虚拟机通过主机共享上网，可访问互联网，外部设备访问不到虚拟机。默认建议 192.168.1.0/24；若与主机网络冲突会自动改用不冲突网段。":
        "The virtual machine shares the host's internet connection and can access the internet; external devices cannot reach it. Default suggestion: 192.168.1.0/24; if it conflicts with a host network, a non-conflicting subnet is used automatically.",
    "虚拟机只能和这台电脑互通，不能访问外网。默认建议 192.168.10.0/24。":
        "The virtual machine can communicate only with this computer and cannot access the internet. Default suggestion: 192.168.10.0/24.",
    "接入同一私有网络的虚拟机之间可互相通信，不能访问外部网络，也不能被局域网其它设备访问。":
        "Virtual machines connected to the same private network can communicate with each other, but cannot access external networks or be reached by other devices on the LAN.",
    "不是 KVM 助手管理的网络，仅展示，不可修改。":
        "This network is not managed by KVM Assistant; it is shown for reference only and cannot be modified.",
    "尚未创建": "Not Created",
    "未激活": "Inactive",
    "未设自启": "Autostart Off",
    "删除私有网络「%1」后，接入该网络的虚拟机将无法互相通信。确定删除吗？":
        "After deleting private network \"%1\", virtual machines connected to it will no longer be able to communicate with each other. Delete it?",
    "在这里设置 NAT 与仅主机网络的网段，也可以创建只供虚拟机之间互相通信的私有网络。修改后立即生效，正在运行的虚拟机网卡会自动重连。":
        "Configure the subnets of the NAT and Host-Only networks here, or create private networks that only let virtual machines communicate with each other. Changes take effect immediately; adapters of running virtual machines reconnect automatically.",
    "建议网段：%1": "Suggested subnet: %1",
    "网段": "Subnet",
    "%1 的网段": "Subnet for %1",
    "例如 192.168.10.0/24": "e.g. 192.168.10.0/24",
    "内置网络不可删除；如需恢复默认建议网段，请把网段改为建议值后点「保存」。":
        "Built-in networks cannot be deleted; to restore the suggested default subnet, change the subnet to the suggested value and click \"Save\".",
    "新建私有网络": "New Private Network",
    "私有网络不能访问外网，只用于多台虚拟机之间互相通信；创建后可在每台虚拟机的「设置 › 网络适配器」中把网卡连接到这个网络。":
        "Private networks cannot access the internet and are only used for communication between virtual machines. After creating one, connect a virtual machine's adapter to it in Settings › Network Adapters.",
    "私有网络名称": "Private network name",
    "例如：lab-net": "e.g. lab-net",
    "私有网络网段": "Private network subnet",
    "例如：192.168.20.0/24": "e.g. 192.168.20.0/24",
    "建议网段": "Suggest Subnet",
    "创建私有网络": "Create Private Network",
    "删除私有网络": "Delete Private Network",
    "私有网络 %1（%2）· 仅虚拟机之间互通，不能上外网":
        "Private network %1 (%2) · VM-to-VM only, no internet access",
    "私有网络": "Private Network",
    "管理网络…": "Manage Networks…",
    "这里只解释每种网络是什么意思，供给上方网卡选连接方式时参考；网段和私有网络请在「管理网络…」中设置。":
        "This section explains what each network type means for choosing an adapter connection mode above; configure subnets and private networks in \"Manage Networks…\".",
})

text = TS.read_text(encoding="utf-8")

def fill(m):
    block = m.group(0)
    src = re.search(r"<source>(.*?)</source>", block, re.S)
    if not src or src.group(1) not in M:
        return block
    tr = M[src.group(1)]
    # 统一覆盖：无论空 unfinished、带旧译文的 unfinished 还是已翻译，均写入规范译文（幂等）。
    if re.search(r"<translation[^>]*>.*?</translation>", block, re.S):
        block = re.sub(r"<translation[^>]*>.*?</translation>",
                       lambda _m: "<translation>%s</translation>" % tr, block, count=1, flags=re.S)
    else:
        block = re.sub(r"<translation[^>]*/>",
                       lambda _m: "<translation>%s</translation>" % tr, block, count=1)
    return block

new = re.sub(r"<message>.*?</message>", fill, text, flags=re.S)
TS.write_text(new, encoding="utf-8")

total = new.count("<message")
unfinished = new.count('type="unfinished"')
translated = len(re.findall(r"<translation>[^<]+</translation>", new))
print("messages=%d translated=%d unfinished=%d" % (total, translated, unfinished))
