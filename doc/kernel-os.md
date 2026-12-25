# WOS 操作系统内核

WOS 是纯 W 语言实现、面向 x86-64 的操作系统内核，采用 **三层架构**
（执行体 Executive / 内核原语 Kernel / 硬件适配 HAL），主入口 `kstart.w` 通过 `import`
文本级内联合并 31 个模块（hal 14 / kernel 8 / exec 9 三个子目录）。
含窗口管理器 GUI（可编译开关），用户态含 init/shell/wnet/wcfg/wlog 五个进程。
由 wlang `-native` 编译为 **Multiboot v1 可引导 flat 映像**（固定 VMA 0x100000），
无 C 运行时依赖。目标运行环境：**VMware Workstation 16/17**（Ubuntu Server 64 位模板）。

---

## 目录结构

```
src/kernel/
├── os/                          WOS 操作系统
│   ├── kernel/kstart.w          ← 内核主入口（kmain + 启动序列 + syscall 分发总表）
│   ├── kernel/hal/              ← HAL 硬件兼容层（14 模块）
│   │     serial / intr / console / ps2 / mouse / fb / irp / ide /
│   │     pci / e1000 / ahci / smp / exc / irq
│   ├── kernel/kernel/           ← 内核原语层（纯原语工具，8 模块）
│   │     pool / support / sched / sync / timer / kmem / str / ipc
│   ├── kernel/exec/             ← 执行体（9 模块：6 管理器 + 扩展）
│   │     proc / mem / fs / net / config / io      ← 六个管理器
│   │     wosar / gui / gui_cfg                    ← WOSA 加载 + 窗口管理器 + 编译开关
│   └── user/                    ← 用户态
│       ├── stdlib/              ← 系统调用门 + 高层库
│       │     w.w（系统调用门 = ntdll）
│       │     wos.w（高层库 = kernel32）
│       │     wos_gui.w（GUI 高层库）
│       └── init / shell / wnet / wcfg / wlog      ← 五个服务进程（.wosa 应用）
│
└── compiler/                    W 语言编译器（独立项目，见 kernel-assemble.md）
    ├── src/                     C++ 编译器（前端 + 后端 + 优化 passes）
    │   ├── frontend/            lexer / parser / ast / typecheck
    │   ├── backend/             codegen（x86_64 / arm64_linux / c runtime）
    │   └── passes/              优化 passes（cse / fold / inline / licm ...）
    ├── src_w/                   W 自举编译器（parser.w）
    ├── stdlib/                  W 通用标准库（21 个 .w + 1 个 C shim）
    └── test_wlang/              W 语言测试文件
```

---

## 三层架构

```
┌──────────────────────────────────────────────────────────────────┐
│  EXECUTIVE 执行体    Ring 0    进程/线程 / 内存 / 文件 / 网络 /   │
│                               配置 / IO 管理（六个管理器，仅 API）│
├──────────────────────────────────────────────────────────────────┤
│  KERNEL 内核原语     Ring 0    对象池 / 链表 / 输出 / 调度 / 同步 │
│                               定时器 / 物理内存 / 字符串 / IPC    │
├──────────────────────────────────────────────────────────────────┤
│  HAL 硬件适配层       Ring 0    所有硬件驱动（统一 HAL API）       │
└──────────────────────────────────────────────────────────────────┘

层间单向调用:  Executive ──▶ Kernel 原语 ──▶ HAL
禁止反向依赖。nginx 只是网络管理模块引申出的接口。
进程/线程如何实现由执行体规定；syscall 分发入口由总文件 kstart.w 规定。
```

### 各层模块

**HAL 硬件兼容层**（所有硬件驱动必须通过 HAL API 暴露）：

| 模块 | HAL API | 硬件/端口 |
|------|---------|----------|
| 串口 COM1 | `hal_serial_putc/serial_getc` | 0x3F8 115200 8N1 |
| PIT 定时器 | `hal_pit_init`, `hal_pic_eoi` | IRQ0 / IRQ2 |
| PIC 中断控制器 | `hal_pic_enable_irq/disable_irq` | 0x20/0x21/0xA0/0xA1 |
| GDT / IDT / TSS | `load_gdt`, `init_idt`, `load_tss` | — |
| IDE PIO | `hal_ide_read_sector/write_sector` | 0x1F0/0x3F6, LBA48 |
| AHCI SATA | `hal_ahci_read_sector` | PCI class 0x0106, HBA DMA |
| PS/2 键盘 | `hal_kbd_irq_register/kbd_getc` | 0x60/0x64, IRQ1, 扫描码集合1 |
| PS/2 鼠标 | `mouse_init/mouse_get_x/mouse_get_y/mouse_get_btn/mouse_has_event/mouse_clear_event` | 0x60/0x64, IRQ12, 标准 3 字节数据包 |
| VESA 帧缓冲 | `fb_putpixel/fb_fill_rect/fb_draw_rect/fb_putchar_at` | 引导器 0x80000 信息结构 |
| PCI 枚举 | `hal_pci_cfg_read32` | 0xCF8/0xCFC |
| e1000 千兆网卡 | `hal_e1000_send/poll` | PCI 0x8086:0x100E, MMIO BAR0 |
| ACPI + MADT | `hal_acpi_madt_get` | RSD PTR 0xE0000-0xFFFFF 扫描 |
| LAPIC | `hal_lapic_init_cpu` | MSR 0x1B, LAPIC Timer |
| IOAPIC | `hal_ioapic_redirect` | IOAPIC 重定向表 0-23 |
| SMP 从核启动 | ✅ | trampoline 机器码已落地（物理 0x1000）；INIT+SIPI+SIPI 唤醒序列；AP 进入 64-bit 后 idle loop |

**Kernel 内核原语层**（纯原语工具，不含管理逻辑）：

| 模块 | API | 说明 |
|------|-----|------|
| pool | `wp_alloc/wp_free/wp_inuse/wp_get_count`, `wl_alloc/wl_free/wl_head/wl_add_tail/wl_add_head/wl_del/wl_first/wl_empty` | 通用整型下标分配器（对象池）+ Linux 风格环形双向链表 |
| support | `kputs/kput_hex/kput_dec` | 全局输出原语 + 引导栈/任务栈 |
| sched | `sched_init/sched_pick/sched_schedule/sched_tick/sched_yield/sched_sleep/sched_wakeup/ctx_switch/context_to/task_exit` | 时间片 + 就绪队列 + 上下文切换（协作式抢占，中断仅减时间片，切换在 yield/idle 执行） |
| sync | `spin_lock/spin_unlock/spin_trylock`, `atomic_add/sub/inc/dec/read/set`, `sem_init/sem_post/sem_wait`, `mutex_lock/mutex_unlock/mutex_trylock`, `wq_init/wq_wait/wq_wake_one/wq_wake_all` | 自旋锁 / 原子操作 / 信号量 / 互斥锁 / 等待队列（cli 保护临界区） |
| timer | `timer_init/timer_sleep_ticks/timer_sleep_ms/timer_tick` | 定时器队列原语，睡眠唤醒由 timer_tick 驱动 |
| kmem | `pmm_init/pmm_alloc/pmm_free`, `kmem_init/kmalloc/kfree` | 物理页框分配器（位图，4KB 页）+ 内核堆分配器（首次适配） |
| str | `kstrlen/kstrcmp/kstrcpy/kstrcat/kmemset/kmemzero/kmemcpy` | 字符串/内存工具原语（k 前缀避免与内建冲突） |
| ipc | `mq_init/mq_open/mq_send/mq_recv/mq_count_of` | 消息队列原语（64 队列 × 8 槽 × 128 字节环形缓冲，供执行体 IO 管理器使用） |

**Executive 执行体**（六个管理模块，仅暴露 API 供用户层调用；调度机制在内核原语层，syscall 分发入口在总文件 kstart.w）：

| 模块（文件） | 主要 API | 说明 |
|------|-----|------|
| 进程/线程管理（proc.w） | `task_create`, `task_entry_launch`, `CMD_*` 分派, `app_run/launch` | 任务生命周期 + 命令号统一入口 + WOSA 应用加载（进程/线程如何实现由执行体规定；调度机制在内核原语层） |
| 内存管理（mem.w） | `mmu_setup`, `mmu_new_pt`, `fork`, `pf_handler`, `cow_alloc_page` | 四级页表恒等映射 + 用户态页表 + COW 写时复制 |
| 文件系统（fs.w） | `vfs_mount_root/open/read/write/close`, `e2_mount/read/write` | VFS 分派 + ext2（1024B 块，一级间接块，多块组位图布局） |
| 网络管理（net.w） | `tcp_init/listen/connect/accept/send/recv`, `udp_handle`, `arp_handle` | TCP 状态机 + socket[64] |
| 配置管理（config.w） | `kcfg_set/kcfg_find`, `db_create/insert/select/delete` | 键值配置 + 通用表（16 表 × 64 行 × 256B CSV） |
| IO 管理（io.w） | `blk_read/blk_write`, `bc_get/flush/tick`, `dm_drv_register/dm_begin/dm_dispatch` | 块设备抽象 + LRU 缓存 + WOS-DM v1 驱动间通信 |
| （衍生接口）nginx | `task_nginx`, `nginx_route_add/status` | 网络管理引申接口：TCP 80 HTTP 静态服务 |
| （衍生接口）Shell | `shell_ls/cat/exec`, `task_shell` | help/ls/cat/apprun/fs-test/net-init |
| 窗口管理器（gui.w） | `gui_init/gui_pump/gui_dispatch`，`gui_win_create/destroy/move/resize/raise/set_title`，`gui_fill/rect/line/text`，`gui_ev_pack/push/pop/has` | 单根窗口树（Z 序）+ 全量重合成 + 鼠标命中测试 + 异步事件队列；`SYS_GUI_*` 48..57 |
| GUI 编译开关（gui_cfg.w） | `GUI_ENABLED` | 桌面版=1；服务器版由构建脚本 `-NoGUI` 置 0 |
| WOSA 映像内嵌（wosar.w） | 十六进制字面量内嵌映像 | 构建时由 `kernel_os_build.ps1` [2/4] 步将 `*.wosa` 编为字面量（基于 `exec/wosar.tpl` 模板），开机时一次性解码写入磁盘（seed_apps_to_disk），运行时纯文件系统加载 |

### kmain 启动序列（严格三层依赖）

```
serial_init()            ← HAL 先开串口（调试通道）
→ mmu_setup()            ← Executive: 内存管理器恒等映射
→ vga_init()             ← HAL
→ pmm_init()             ← Kernel(kmem.w): 物理页框分配器（位图）
→ kmem_init()            ← Kernel(kmem.w): 内核堆分配器（首次适配）
→ timer_init()           ← Kernel(timer.w): 定时器队列
→ mq_init()              ← Kernel(ipc.w): 消息队列
→ ide_init()             ← HAL: 探测 IDE
→ ahci_init()            ← HAL: 探测 AHCI
→ kbd_init()             ← HAL: 注册 IRQ1 键盘
→ mouse_init()           ← HAL: 注册 IRQ12 鼠标（标准 3 字节数据包 + 环形缓冲）
→ fb_init()              ← HAL: VESA 帧缓冲
→ gui_init()             ← Executive(gui.w): 窗口管理器初始化（GUI_ENABLED 才生效）
→ load_gdt()             ← HAL
→ setup_clock()          ← HAL: PIT 100Hz + IDT + PIC
→ exc_init()             ← HAL(exc.w): 异常向量注册
→ irq_init()             ← HAL(irq.w): 中断请求分发
→ acpi_init()            ← HAL: RSD PTR → MADT
→ lapic_init()           ← HAL: BSP LAPIC + Timer
→ ioapic_init()          ← HAL: 重定向 IRQ1/IRQ14
→ tcp_init()             ← Executive(net.w): 网络栈
→ cow_init()             ← Executive(mem.w): COW 物理页引用计数表
→ syscall_init()         ← kstart.w 总文件: int 0x80 分发表 + TSS RSP0
→ sched_init()           ← Kernel: 调度器原语（64 任务池 + IDLE）
→ appexec_init()         ← Executive(proc.w): WOSA 应用加载器初始化
→ e1000_init()           ← HAL
→ enable_irq()           ← HAL: 开 PIC 中断
→ （smp_start_aps() 已实现：trampoline 机器码部署到物理 0x1000，INIT+SIPI+SIPI 唤醒从核，AP 进入 64-bit idle loop）
→ boot_fs_init()         ← 开机初始化文件系统（挂载 ext2 根）
→ app_launch("init", PROC_SERVICE)  ← PID 1：系统第一个用户态进程，拉起 wnet/wcfg/wlog/shell
→ task_create(CMD_DEMO)  ← Executive(proc.w) 演示进程（串口打印计数器）
→ while(1) {
    cpu_pause()          ← 空闲让出
    sched_schedule()     ← Kernel: 调度器原语（sched_idle_has_work 有工作才调度）
    e1000_send_pkt()     ← HAL: e1000 网卡发送
    e1000_net_poll()     ← HAL: e1000 网卡接收轮询
    proxy_poll()         ← Executive(net.w): 代理轮询
    gui_pump()           ← Executive(gui.w): 鼠标输入泵（GUI_ENABLED 才生效）
}
```

关键点：
- `mmu_setup` 必须在任何硬件驱动之前：CR3 切换后内核地址才可控，后续
  e1000 BAR0 (3-4GB PCI hole)、VGA (0xB8000) 依赖恒等映射。
- `syscall_init` 做两件事：① `isr3(wos_sys_isr, 0x80)` 注册 DPL=3 的系统调用门；
  ② `load_tss()` 设置 RSP0 = 内核中断栈顶，确保 ring3→ring0 时 CPU 自动切栈。
- `cow_init` 在 fork 之前：建立 `page_ref[16384]` 物理页引用计数表。
- `smp_start_aps` 已实现：trampoline 机器码已部署到物理地址 0x1000，INIT+SIPI+SIPI 唤醒序列就绪，AP 进入 64-bit 后初始化 LAPIC 并进入 idle hlt 循环。
- 内核只启动 `init`（PID 1，`PROC_SERVICE`），其余进程（wnet/wcfg/wlog/shell）
  统一由 init 经 `SYS_SPAWN` 拉起并回收僵尸；服务映像由 `kernel_os_build.ps1` [2/4] 步内嵌于 wosar.w。
- `gui_init`/`gui_pump` 由 `GUI_ENABLED` 门控：服务器版（`-NoGUI`）编译为 no-op，
  桌面版才启用窗口管理器与鼠标输入泵。

---

## 已实现功能

| 模块 | 状态 | 说明 |
|------|------|------|
| HAL 串口 / GDT / IDT / TSS / PIC / PIT | ✅ | 115200 8N1 / PIT 100Hz IRQ0 |
| HAL PCI 枚举 | ✅ | 0xCF8/0xCFC 标准配置空间读写 |
| HAL PS/2 键盘 IRQ1 | ✅ | 0x60/0x64 端口 + 扫描码集合1 → ASCII |
| HAL PS/2 鼠标 IRQ12 | ✅ | 0x60/0x64 端口 + 标准 3 字节数据包 + 环形缓冲入队 |
| HAL VESA 帧缓冲 | ✅ | 引导器 0x80000 信息结构 + 8x16 PSF 字体 + 滚屏 |
| HAL IDE PIO + LBA48 | ✅ | 0x1F0/0x3F6 端口，块设备层优先使用 |
| HAL AHCI SATA | ✅ | PCI class 0x0106 + HBA DMA + PRDT |
| HAL e1000/e1000e | ✅ | PCI 0x8086:0x100E, MMIO BAR0, 轮询收发 |
| HAL ACPI + LAPIC + IOAPIC | ✅ | RSD PTR 扫描 + MADT 解析 + BSP LAPIC Timer + IOAPIC 重定向 |
| SMP 从核启动 | ✅ | trampoline 机器码已落地（物理 0x1000）；INIT+SIPI+SIPI 唤醒从核；AP 进入 64-bit idle loop |
| 内核原语 pool (wpool/wlist) | ✅ | 整型下标分配器 + Linux 风格环形链表 |
| 内核原语 support | ✅ | kputs/kput_hex/kput_dec 全局输出 + 引导栈/任务栈 |
| 内核原语调度器 sched | ✅ | 64 任务池 + 时间片轮转 + 就绪队列 + 上下文切换（协作式抢占） |
| 内核原语同步 sync | ✅ | 自旋锁 / 原子操作 / 信号量 / 互斥锁 / 等待队列 |
| 内核原语定时器 timer | ✅ | 定时器队列 + sleep 唤醒（timer_tick 驱动） |
| 内核原语内存 kmem | ✅ | pmm 物理页框位图分配器 + kmalloc/kfree 内核堆 |
| 内核原语字符串 str | ✅ | kstrlen/kstrcmp/kstrcpy/kstrcat/kmemset/kmemzero/kmemcpy |
| 内核原语 IPC | ✅ | mq_open/send/recv 消息队列（64 队列 × 8 槽 × 128B） |
| Executive 内存管理 MMU | ✅ | PML4→PDPT→PD(2MB大页恒等映射低4GB) |
| Executive fork/COW | ✅ | 物理页引用计数 + #PF 写时复制 + 子进程独立页表 |
| Executive 块设备抽象 | ✅ | blk_read 自动路由: AHCI → IDE → RAM 盘 |
| Executive 块缓存 | ✅ | 64 槽 (dev,blk) LRU |
| Executive VFS + ext2 | ✅ | 1024B 块 + 一级间接块 + 多块组位图布局 + inode 哈希 + 多挂载点表 |
| Executive 网络协议栈 | ✅ | ARP/IP/ICMP/UDP/TCP + socket[64] |
| Executive TCP 状态机 | ✅ | LISTEN/SYN/SYN_RCVD/ESTABLISHED/FIN_WAIT |
| HAL VGA 文本控制台 | ✅ | 0xB8000 80x25 与 VESA FB 共存（hal/console.w） |
| int 0x80 系统调用（总文件） | ✅ | DPL=3，分发表 + 用户态 ring3 切换，入口在 kstart.w |
| Executive WOSA 应用加载（proc.w） | ✅ | 32B 头 + flat code，`-app` 一键产出 |
| Executive Shell 命令 | ✅ | help/ls/cat/fs-test/net-init/demo/apprun |
| Executive 通用表引擎 | ✅ | 16 表 × 64 行 × 256B CSV，db_create/insert/select/delete |
| Executive nginx 内核服务 | ✅ | TCP 80 HTTP 静态服务（网络管理引申接口） |
| 真实磁盘 (IDE + AHCI) | ✅ | 启动自动探测 dev1..7，mkfs+vfs_mount 登记到 mtab；`/dev/hdN/path` 路径前缀切换 sb |
| OOM 进程隔离 | ✅ | `pf_handler` not-present/COW 页池耗尽：`task_exit` 杀当前进程，不再整机 hlt |
| 多核 SMP | ✅ | trampoline 机器码已落地（16-bit→32-bit→64-bit 切换序列）；INIT+SIPI+SIPI 唤醒从核；AP 上线后 hlt idle |
| Executive 窗口管理器 gui | ✅ | 单根窗口树（Z 序）+ 全量重合成 + 鼠标命中测试 + 异步事件队列；`SYS_GUI_*` 48..57 |
| 信号机制 signal | ✅ | `SYS_SIGNAL/SYS_SIGRETURN`（46/47）：`kill/signal/sigreturn`，分发末尾统一 `iretq_ret` + `sig_try_deliver` |
| 用户态系统调用门 w.w | ✅ | `SYS_*` 0..57 定义 + 薄封装（屏蔽 int 0x80 细节） |
| 用户态高层库 wos.w / wos_gui.w | ✅ | 服务进程 IPC 队列约定 + GUI 事件/绘制高层封装 |
| init（PID 1）服务拉起 | ✅ | `SYS_SPAWN` 拉起 wnet/wcfg/wlog/shell，回收僵尸，保持系统常驻 |

---

## GUI 子系统分层

GUI 采用「HAL 帧缓冲/鼠标 → 执行体窗口管理器 → 用户态库 → 应用」四段，全部经系统
调用门串联，底层不反向依赖上层：

```
应用 ──▶ wos_gui.w(高层库) ──▶ w.w(SYS_GUI_* 48..57) ──▶ kstart.w 分发
        ──▶ exec/gui.w(窗口管理器/合成器) ──▶ hal/fb.w(帧缓冲绘图，0x00RRGGBB)
                                          └─▶ hal/mouse.w(PS/2 IRQ12 鼠标)
```

- **窗口管理器**（exec/gui.w）：单根窗口树维护 Z 序，创建/销毁/移动/缩放/置顶/设标题；
  绘制为立即模式，`gui_fill/rect/line/text` 生成 160B 命令缓冲，经 `SYS_GUI_DRAW` 交内核。
- **鼠标输入**：hal/mouse.w 在 IRQ12 中断里把 3 字节数据包解析为 dx/dy/按键并入环形缓冲，
  空闲循环 `gui_pump()` 轮询命中测试，命中窗口则打包事件入队，应用经 `SYS_GUI_POLL/EVPOP` 取出。
- **编译开关**：`exec/gui_cfg.w` 的 `GUI_ENABLED` 控制；桌面版=1，服务器版由
  `kernel_os_build.ps1 -NoGUI` 置 0，`gui_init/gui_pump/gui_dispatch` 编译为 no-op。

---

## 用户态进程（服务）

内核只启动 `init`（PID 1），其余进程统一由 init 经 `SYS_SPAWN` 拉起。各进程均为
`-app` 编译出的 WOSA 映像，由 `kernel_os_build.ps1` [2/4] 步内嵌进内核（wosar.w）。

| 进程 | 类型 | 职责 |
|------|------|------|
| init | PID 1（PROC_SERVICE） | 依次拉起 wnet/wcfg/wlog/shell，随后 `wos_wait()` 常驻回收僵尸 |
| wnet | 服务进程 | 网络服务后台常驻，**DNS 归 wnet 管理** |
| wcfg | 服务进程 | 配置服务后台常驻，统一管理 DB/CFG |
| wlog | 服务进程 | 日志服务后台常驻，统一日志汇聚 |
| shell | 前台（PROC_FRONT_TUI） | 交互式前端 shell |

用户态库三层：`w.w`（系统调用门，屏蔽 int 0x80）→ `wos.w`（高层库，含服务进程
IPC 队列约定）→ `wos_gui.w`（GUI 事件/绘制高层封装，桌面版专用）。

---

## IO 管理 · 驱动通信格式（WOS-DM v1）

执行体 IO 管理器除块设备管理外，还承载 **驱动↔驱动** 的通信。内核后续加载驱动后，
驱动之间统一走 `exec/io.w` 定义的自定义消息格式 **WOS-DM v1**，由 `dm_dispatch()`
按目标驱动 ID 路由。它与 `hal/irp.w` 明确分工：

| 层 | 文件 | 职责 |
|----|------|------|
| Executive | `exec/io.w` | WOS-DM 消息：驱动↔驱动点对点通信 |
| HAL | `hal/irp.w` | 块设备 IRP：IO 管理器 → 磁盘驱动 IO 请求路由 |

WOS-DM v1 字段布局（全局寄存器组，同步单消息）：

| 字段 | 说明 |
|------|------|
| `dm_magic` | `0x574F444D`（`'W','O','D','M'`）消息魔数 |
| `dm_ver` | 1（格式版本） |
| `dm_type` | 0=请求 / 1=响应 / 2=通知 |
| `dm_src` / `dm_dst` | 源驱动 ID / 目标驱动 ID |
| `dm_cmd` | 驱动自定义命令号 |
| `dm_arg0` / `dm_arg1` | 参数 0 / 参数 1 |
| `dm_buf` / `dm_len` | 数据缓冲区绝对地址 / 数据长度 |
| `dm_status` | 完成状态码（0=OK，8=无此驱动，9=非法消息） |

API：`dm_drv_register(id, type)` 登记驱动；`dm_begin(type, src, dst, cmd)` 构造消息；
`dm_dispatch()` 校验格式头 + 目标驱动注册状态后路由。

---

## 系统调用约定（int 0x80，DPL=3）

分发表位于 `kstart.w` 总文件；`SYS_GUI_*` 分支路由到 `exec/gui.w` 的 `gui_dispatch`，
其余分支分发到对应执行体/内核原语。信号（46/47）之后的分支统一走
`iretq_ret(ret)` + `sig_try_deliver()` 返回。

| 号 | 名称 | 入参（rdi/rsi/rdx） | 返回（rax） |
|----|------|--------------------|-------------|
| 0 | exit | 无 | 结束当前应用，返回内核 |
| 1 | print | rdi=字符串指针，rsi=长度 | 0 |
| 2 | read | rdi=缓冲，rsi=上限 | 读入字节数 |
| 3 | cfg_get | rdi=键，rsi=目标缓冲，rdx=容量 | 拷贝长度（0=不存在） |
| 4 | cfg_set | rdi=键，rsi=值 | 0=成功 |
| 5 | sleep | rdi=毫秒数（内核原语 timer_sleep_ms） | 0 |
| 6 | db_create | rdi=表名，rsi=列定义（"col1,col2,..."） | 0=成功 |
| 7 | db_insert | rdi=表名，rsi=CSV 行 | 0=成功 |
| 8 | db_select | rdi=表名，rsi=输出缓冲，rdx=容量 | 写入字节数 |
| 9 | db_delete | rdi=表名 | 0=成功 |
| 12 | open | rdi=路径，rsi=标志 | fd（<0 失败） |
| 13 | close | rdi=fd | 0 |
| 14 | fread | rdi=fd，rsi=缓冲，rdx=计数 | 读入字节数 |
| 15 | fwrite | rdi=fd，rsi=缓冲，rdx=计数 | 写入字节数 |
| 16 | lseek | rdi=fd，rsi=偏移，rdx=whence | 新偏移 |
| 17 | create | rdi=路径，rsi=类型 | 0 |
| 18 | unlink | rdi=路径 | 0 |
| 19 | readdir | rdi=fd，rsi=第 k 项，rdx=输出缓冲 | 0 |
| 20 | fstat | rdi=fd | 大小/类型 |
| 21 | stat | rdi=路径 | 大小/类型 |
| 22 | stat_type | 无 | 类型 |
| 23 | truncate | rdi=fd，rsi=大小 | 0 |
| 24 | rename | rdi=旧名，rsi=新名 | 0 |
| 25 | socket | rdi=类型，rsi=协议 | fd |
| 26 | bind | rdi=fd，rsi=端口 | 0 |
| 27 | listen | rdi=fd，rsi=端口 | 0 |
| 28 | accept | rdi=fd | 新 fd |
| 29 | connect | rdi=fd，rsi=IP，rdx=端口 | 0 |
| 30 | send | rdi=fd，rsi=缓冲，rdx=长度 | 发送字节数 |
| 31 | recv | rdi=fd，rsi=缓冲，rdx=上限 | 接收字节数 |
| 32 | sclose | rdi=fd | 0 |
| 33 | spawn | rdi=应用名（另含 PROC_* 类型） | 子 PID |
| 34 | wait | 无 | 回收僵尸 |
| 35 | waitpid | rdi=目标 PID | 回收指定僵尸 |
| 36 | kill | rdi=目标，rsi=信号号 | 0 |
| 37 | yield | 无 | 0 |
| 38 | getpid | 无 | 当前 PID |
| 39 | mq_open | 无 | 队列句柄 |
| 40 | mq_send | rdi=队列，rsi=消息 | 0 |
| 41 | mq_recv | rdi=队列，rsi=缓冲，rdx=容量 | 字节数 |
| 42 | mq_count | rdi=队列 | 待处理数 |
| 43 | proxy_start | rdi=类型，rsi=监听端口，rdx=(目标IP<<16)\|目标端口 | 代理 ID |
| 44 | proxy_stop | rdi=ID | 0 |
| 45 | proxy_stat | rdi=ID | 状态 |
| 46 | signal | rdi=信号号，rsi=handler | 0 |
| 47 | sigreturn | 无 | 恢复用户上下文 |
| 48 | gui_info | rdi=查询项 | 帧缓冲宽/高/启用状态 |
| 49 | gui_win_create | rdi=(x<<16\|y)，rsi=(w<<16\|h)，rdx=标题 | 窗口槽位 |
| 50 | gui_win_destroy | rdi=槽位 | 0 |
| 51 | gui_win_move | rdi=槽位，rsi=(x<<16\|y) | 0 |
| 52 | gui_win_resize | rdi=槽位，rsi=(w<<16\|h) | 0 |
| 53 | gui_win_raise | rdi=槽位 | 0 |
| 54 | gui_win_set_title | rdi=槽位，rsi=标题 | 0 |
| 55 | gui_draw | rdi=槽位，rsi=操作码，rdx=160B 命令缓冲 | 0 |
| 56 | gui_poll | 无 | 事件是否就绪 |
| 57 | gui_ev_pop | 无 | 出队一个事件 |

用户侧封装 `user/stdlib/w.w`：`w_syscall(op,a0,a1,a2)` 屏蔽 `int 0x80` 细节，其上
`w_*` 薄封装与 `wos.w`/`wos_gui.w` 高层库（`wos_println/wos_readline/wos_cfg_*`、
`gui_fill/gui_rect/gui_text` 等）进一步收敛参数打包。

---

## WOSA 应用映像格式

```
[0..3]       'W' 'O' 'S' 'A'
[4..7]       版本号 = 1
[8..15]      入口偏移（相对映像基址，固定 0x80）
[16..23]     映像大小
[24..31]     加载目标虚拟地址（固定 1GB 区 0x40000000）
[0x80..]     flat 代码 + 只读数据（RIP 相对寻址，可整体搬移）
```

加载流程（`proc.w` 进程/线程管理）：

- **种子写入（开机一次性）**：`boot_fs_init` 在 mkfs + mount 后调用 `seed_apps_to_disk()`，
  把 `exec/wosar.w` 的十六进制字面量解码，一次性写入 `/init.wosa`/`/wnet.wosa`/`/shell.wosa`/
  `/wcfg.wosa`/`/wlog.wosa` 到 RAM disk 根目录。hex 的角色从"运行时解码"变为"开机种子数据"。
- **运行时磁盘加载（纯文件系统）**：`app_launch(name)` → `app_load_file_from_fs()` →
  `vfs_open("/name.wosa")` + `vfs_read` → 校验 magic → `fork()`（COW 用户页表）→
  拷入 2MB 对齐物理区 → `mmu_map_user` 映射到 `0x40000000` → `enter_user` 切 ring3。
  加载失败回退到 `hello_wosa` 硬编码兜底。
- **ext2 容量**：一级间接块解锁单文件 268KB（12 直接 + 256 间接），完全覆盖当前所有用户应用大小。

---

## 关键修复记录

### ring3 切换 #GP 异常（两个根因）

1. **带错误码异常未跳过错误码**：`#PF`/`#GP` 等异常会在栈顶多压 8 字节错误码，
   异常返回若直接 `iretq` 会把错误码当作返回地址，栈指针错位触发 #GP。
   修复：新增 `@interrupt_err` 关键字，在 `iretq` 前 `add rsp, 8` 跳过错误码。
2. **PML4 表项 U/S 位为 0**：x86-64 四级页表各级 U/S 位按"与"运算生效，只要 PML4
   表项 U/S=0，即使 PTE 置 U/S=1 用户态也无法访问。修复：PML4 表项由 `pdpt | 0x03`
   改为 `pdpt | 0x07`。

### 调度器饿死 bug

原 `sched_pick()` 按"优先级数值最小优先"选任务，而所有用户态进程默认优先级相同，
导致 tid 较小的 wnet 永远被选中，shell（tid 较大）永远得不到调度、提示符无法显示。
修复：改为从就绪队列取队首的 **FIFO 公平轮转**，同优先级任务轮流获得 CPU。

### 陈旧 WOSA 映像陷阱

自举编译器 `wlang_bootstrap.exe` 每次更新后，**必须重新编译全部用户态应用**
（`init/wnet/shell/wcfg/wlog`）为 `.wosa` 并重新跑 `kernel_os_build.ps1`
（其 [2/4] 步会重新内嵌映像）。曾因 wnet.wosa 停留在
旧编译器版本，旧代码在 `wos_mq_open()` 处死循环，导致启动卡在
`[wnet] booting network service...` 之后。

### shell 函数名拼写

用户态高层库实际定义的是 `wos_priw_len()`，shell.w 曾误用不存在的 `wos_print_len()`
导致链接失败；已统一替换为 `wos_priw_len()`。

---

## 构建

```powershell
# Windows (PowerShell) —— 完整构建顺序（先自举编译器，再一站式内核构建）
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_assemble_build.ps1   # 1. 自举编译器 wlang_bootstrap.exe
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_os_build.ps1        # 2. 一站式（桌面版，含 GUI）
powershell -ExecutionPolicy Bypass -File script/kernel/kernel_os_build.ps1 -NoGUI # 2'. 服务器版（不含 GUI）
```

`kernel_os_build.ps1` 为一站式入口，内部四步（见脚本头注释）：

1. **[1/4] 编译用户态应用**：在 `src/kernel/os/user` 目录下执行
   `wlang_bootstrap.exe <n>.w -app -o output/kernel/os/<n>.wosa`，
   依次编译 `init/wnet/shell/wcfg/wlog` 五个应用。
2. **[2/4] 内嵌 WOSA 映像**：读 `src/kernel/os/kernel/exec/wosar.tpl` 模板，把五个
   `.wosa` 文件编为十六进制字面量、替换模板中的 `__HEX_<NAME>__` 占位符，
   写出 `exec/wosar.w`，突破 ext2 单文件 12KB 上限。
3. **[3/4] 编译内核**：在 `src/kernel/os/kernel` 目录下执行
   `wlang_bootstrap.exe kstart.w -native -o output/kernel/os/kernel.bin`；
   桌面版 GUI_ENABLED=1，`-NoGUI` 时先把 `exec/gui_cfg.w` 的
   `GUI_ENABLED` 置 0、编译后自动恢复原值。
4. **[4/4] 打包 ISO**：把内嵌的纯 Python ISO 生成器临时写到
   `output/kernel/os/_iso_builder.py`，生成 `wosa.iso` 后即删除该临时文件。

- 应用编译与内核编译都依赖 CWD 解析 `import std.*`（`stdlib/<plat>/<rel>.w`
  → `stdlib/<rel>.w` → `<rel>.w`），脚本已自动 `Push-Location` 到对应源码目录，
  手动调用编译器时必须切到正确目录。
- 内核由自举编译器 `wlang_bootstrap` 的 `-native` 裸机后端**直接生成** flat 映像，
  不再依赖外部裸机 C 工具链（`x86_64-elf-gcc` / `clang`）。

产物（`output/kernel/os/`）：

| 文件 | 说明 |
|------|------|
| `kernel.bin` | Multiboot v1 裸 flat 映像（固定 VMA 0x100000），由 `-native` 后端直接生成 |
| `wosa.iso` | El Torito (no-emulation) + ISO9660 可引导光盘，由 `kernel_os_build.ps1` 内嵌的纯 Python 生成器产出（无 WSL / grub-mkrescue 依赖），VMware 挂光驱启动 |

---

## 引导流程（BIOS → El Torito 引导器 → WOS）

`kernel_os_build.ps1` [4/4] 步内嵌的纯 Python 生成器产出 El Torito (no-emulation)
光盘，内置 16 位引导器（`loader.bin`），不依赖 GRUB：

```
BIOS → 读 Boot Catalog → 载入 loader.bin 到 0x7C00
  → 16 位实模式: 开 A20 → INT 13h 扩展读，把 kernel.bin 逐块读入 0x100000
     （经 unreal mode 32 位寻址）
  → 切 32 位保护模式 → jmp 0x100200（Multiboot 32→64 过渡桩，EAX=0x2BADB002）
  → 过渡桩: cli → lgdt → PAE(CR4) → LME(EFER) → CR3 → PG(CR0) → 远跳长模式
  → call kmain（@noReturn，永不返回）
```

kernel.bin 头部仍保留 Multiboot v1 头（`magic=0x1BADB002`），因此理论上也可由
GRUB2 的 `multiboot` 命令加载；当前构建产物默认走上述 El Torito 引导器，
不再包含 grub-mkrescue 打包路径。

```
[0x0000) Multiboot v1 头   magic=0x1BADB002 flags=PAGE_ALIGN|MEMORY_INFO
[0x0100) 引导 GDTR + GDT   （含 64 位代码段 L=1）
[0x0200) 32→64 过渡桩      cli → lgdt → PAE(CR4) → LME(EFER) → CR3 → PG(CR0) → 远跳
[0x1000) PML4   [0x2000) PDPT   [0x3000) PD（前 64MB 恒等映射）
[0x4000) _start（64 位桩）+ 全部代码 + 数据 + 内核栈 + IDT
```

---

## VMware 虚拟机搭建

1. VMware 新建虚拟机 → 客户机 **Linux / Ubuntu 64 位**（借用固件模板）
2. 内存 ≥ 2GB
3. **CD/DVD** 挂载 `wosa.iso`，勾选"启动时连接"
4. 网络适配器：默认 e1000e，NAT（VMnet8）
5. 固件保持 BIOS

启动后直接进入 WOS，无需 GRUB 菜单。

### 串口调试

在 `.vmx` 增加以下配置，把 COM1 输出重定向到文件，便于无控制台时捕获启动日志：

```
serial0.present = "TRUE"
serial0.fileType = "file"
serial0.fileName = "E:\project\os\serial-out.txt"
```

也可用 `vmrun` 命令行无界面启停：`vmrun start <vmx> nogui` / `vmrun stop <vmx> hard`。

---

## Shell 命令

交互式前端 shell（`user/shell.w`，`PROC_FRONT_TUI`），提示符 `wos> `，经
`SYS_READ` 阻塞读一行后由 `sh_exec` 分派：

| 命令 | 说明 |
|------|------|
| `help` | 列出所有命令 |
| `ls` | 列出根目录 `/` 的目录项 |
| `cat <path>` | 读取并打印文件内容 |
| `echo <text>` | 回显文本 |
| `touch <path>` | 创建普通文件（IFT_REG） |
| `mkdir <path>` | 创建目录（IFT_DIR） |
| `rm <path>` | 删除文件/目录 |
| `cfg-set <k> <v>` | 经 wcfg 配置服务写配置 |
| `cfg-get <k>` | 经 wcfg 配置服务读配置 |
| `spawn <app>` | 拉起 `/<app>.wosa` 应用 |
| `sleep <ms>` | 忙等休眠（协作式） |
| `net status` | 经 IPC 查询 wnet 网络服务状态 |
| `net add <path> <content>` | 经 IPC 给 wnet 添加静态路由 |
| `exit` | 退出 shell |

---

## 源码位置

| 内容 | 路径 |
|------|------|
| 内核主入口（kmain + 启动序列） | `src/kernel/os/kernel/kstart.w` |
| HAL 硬件兼容层 | `src/kernel/os/kernel/hal/*.w` |
| 内核原语层 | `src/kernel/os/kernel/kernel/*.w` |
| 执行体（各种管理模块） | `src/kernel/os/kernel/exec/*.w` |
| 用户态系统调用门 | `src/kernel/os/user/stdlib/w.w` |
| 用户态高层库 | `src/kernel/os/user/stdlib/wos.w`、`wos_gui.w` |
| 用户态服务进程 | `src/kernel/os/user/{init,shell,wnet,wcfg,wlog}.w` |
| wlang 编译器源码 | `src/kernel/compiler/` |
| W 语言标准库 | `src/kernel/compiler/stdlib/` |
| 编译器自举编译器（前端+后端+写出器） | `src/kernel/compiler/src_w/frontend/parser.w` |

---

## 硬件兼容性

| 部件 | 实现 | 兼容性 |
|------|------|--------|
| CPU | MMU + 调度器 | x86-64 长模式 / PAE / 四级页表 |
| 串口 COM1 | HAL bootx64 | 0x3F8 115200 8N1 |
| IDE 磁盘 | HAL ide_ata | 0x1F0/0x3F6 PIO + LBA48 |
| AHCI SATA | HAL ahci_sata | PCI class 0x0106 |
| VESA 帧缓冲 | HAL vesa_fb | 引导器 0x80000 信息结构 |
| VGA 文本 | Executive vga | 0xB8000 80x25 |
| PS/2 键盘 | HAL ps2kbd | 0x60/0x64 + IRQ1 |
| PS/2 鼠标 | HAL mouse | 0x60/0x64 + IRQ12，标准 3 字节数据包 |
| 网卡 | HAL pcie1000 | PCI 0x8086:e1000/e1000e |
| 定时器 PIT | HAL bootx64 | 100Hz IRQ0 |
| APIC（BSP+AP） | HAL smp | ACPI MADT + LAPIC + IOAPIC；从核 AP 已唤醒（trampoline 机器码 + INIT/SIPI 序列） |

---

## 对编译器的需求（WOS 内核开发侧）

WOS 内核与用户态应用由自举编译器 `wlang_bootstrap` 的 `-native` / `-app` 后端产出。
以下是当前编译 WOS 时对编译器的硬性要求与已知缺口，后续编译器改造须以此为准。

### 一、硬性要求（必须满足）

| 能力 | 用途 | 当前状态 |
|------|------|----------|
| `-native` 裸机后端 | 生成 flat 内核 `kernel.bin`（固定 VMA 0x100000） | ✅ 已实现 |
| `-app` WOSA 后端 | 生成用户态单文件应用映像 `*.wosa` | ✅ 已实现 |
| `@interrupt` / `@interrupt_err` 注解 | 中断处理函数自动生成 pusha/popa/iretq，带错误码异常跳过 8 字节 | ✅ 已实现 |
| `@noReturn` 注解 | 标记 `kmain` 永不返回 | ✅ 已实现 |
| `enter_user` / `iretq_ret` / `iretq_from` | ring3 切换原语（iretq 帧组装） | ✅ 已实现 |
| `saved_reg(w64 slot)` | 从中断保存区读写用户态寄存器 | ✅ 已实现 |
| `swap_ctx` / `context_to` | 任务上下文切换（固定布局 r15..rsp） | ✅ 已实现 |
| `inb/inw/inl/outb/outw/outl` | x86 端口 IO 原语 | ✅ 已实现 |
| `asm("...")` 内联汇编 | cli/lgdt/invlpg 等特权指令 | ✅ 已实现 |
| `mmu_pmap_lookup/set` / `load_cr3` / `read_cr2/cr3` | 页表操作原语 | ✅ 已实现 |
| 文本级 import 合并 | 31 个模块 import 合并为单一源码 | ✅ 已实现 |
| 全局定长平行数组 | `w64 e2_block[4096*12]` 等编译期定长池 | ✅ 已实现 |

### 二、已知缺口（编译测试重点）

| 缺口 | 影响 | 建议 |
|------|------|------|
| ~~**中断上下文调度**~~ | ✅ **已修复**：`pf_handler` 不再直接调 `task_exit`，改为 `task_exit_zombie`（只标记 zombie + 设置 `resched_pending=1`）；时钟中断 `timer_irq` 统一检测并执行 `sched_schedule` | `sched.w` task_exit_zombie() / `kstart.w` timer_irq() resched_pending 检测 |
| ~~**多组位图 mkfs**~~ | ✅ **已修复**：`e2_mkfs` 已支持多组初始化，为组1..ng-1 初始化 gbmp/ibmp/itable，块位图标记范围覆盖所有组元数据块 | `fs.w` e2_mkfs() 多组循环 |
| ~~**`/dev/hdN` 路径与 create**~~ | ✅ **已修复**：新增 `vfs_parent_sb` 全局变量，在 `vfs_resolve_parent` 中添加 `/dev/hdN` 前缀识别，`vfs_create`/`vfs_unlink`/`vfs_rename` 统一使用挂载表 sb | `fs.w` vfs_resolve_parent() / vfs_parent_sb |
| **C++ 种子编译器不支持 `void` 返回类型** | `wlang_win.exe` 无法编译内核（`void` 函数体），只能用自举编译器 `wlang_bootstrap` | 自举编译器已支持，此为种子编译器限制，不影响 WOS |
| **自举编译器 `src_w/parser.w` 缺失** | 环境曾缺 `src_w/frontend/parser.w` 导致 bootstrap 失败 | 已拆分到 `src_w/frontend/{lexer,emit,codegen_c,backend_elf,backend_pe,module_merge,parser}.w` |

### 三、编译器改造优先级（按 WOS 需求）

1. **原生后端接入 try/catch/chan/go/gc**：当前原生后端 grep 零命中这些特性的 codegen。
   WOS 内核与用户态暂未使用，但用户态高层库后续若要用异常/GC，必须先补原生后端 codegen。
2. **完整寄存器分配器**：当前 push/pop 保证安全但性能低，WOS 热路径（e1000 轮询、TCP 状态机）
   可受益于线性扫描分配器。
3. **完整 SSA 中间表示**：CSE / 全局值编号需要 IR 支撑，当前仅常数折叠 + 死代码消除。
4. **SMP trampoline 生成**：自举编译器需能生成 SIPI+INIT 唤醒从核的 16 位汇编 trampoline，
   当前仅 BSP 单核心运行。

## 工业级完成度评估（2026-12 实测）

**对标**：Linux 内核。**实测规模**：内核 7,448 行 + 用户态 1,691 行 ≈ 9,139 行。**完成度 ~18%**。

**已具备（文档有具体 bug 修复记录，说明真跑过）**：
- x86-64 长模式、四级页表、COW fork、ring3 用户态
- ext2 文件系统（一级间接块）、TCP/IP 简化栈（ARP/IP/ICMP/UDP/TCP 状态机）
- e1000 / IDE / AHCI 驱动、PS/2 键鼠、VESA 帧缓冲、窗口管理器 GUI
- int 0x80 系统调用 0..57、5 个服务进程（init / shell / wnet / wcfg / wlog）
- SMP trampoline（INIT+SIPI 唤醒从核，文档 §18.8 实证 trampoline 已落地物理地址 0x1000）

**致命缺口**：
- **调度器是协作式，非真抢占**（文档 `sched.w` 自述）：中断只减时间片，切换在 yield/idle 执行。Linux 是完全抢占式。
- **SMP 是假对称**：AP 唤醒后进 idle hlt，没真正在多核上调度任务。
- ext2 只一级间接块（单文件上限 268KB）；无二级/三级间接、无页缓存完整性、无 swap、无匿名分页。
- TCP 无拥塞控制 / 重传健壮性 / 窗口缩放。
- 无 panic 恢复、无文件权限模型。
- 当前检出无 `output/kernel/os/kernel.bin` 产物，无法独立复核 VMware 引导。

**对照工业级**：比 xv6（教学 OS）稍强（有 GUI + 网络 + SMP 唤醒），但离 Linux 的真抢占调度、完备虚拟内存、VFS 抽象、数百文件系统，是数量级差距。Linux ≈ 3500 万行，本项目 ≈ 9 千行。