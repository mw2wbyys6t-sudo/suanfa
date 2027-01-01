# NexusTransfer · 万物互传

> 基于数据结构与算法的跨平台智能文件传输与设备互联系统（C++20 / Qt 6 / QML / OpenSSL / SQLite）

NexusTransfer 是一款**真正能在设备之间完成加密文件传输**的桌面软件：局域网 UDP 广播自动发现设备 → TLS 1.2+ 加密点对点连接 → 6 位数字配对码建立信任 → 单文件 / 多文件 / 完整文件夹 / 文本 传输 → 分块 + Merkle 校验 + 断点续传 + 抢占式调度（优先级 + 等待老化）。软件内置「算法可视化中心」，订阅**真实业务运行中的算法事件**，逐帧回放自研数据结构与算法的执行过程。

![设备中心](docs/images/01-devices.png)
![排序算法可视化](docs/images/05-viz-sort.png)

## 目录

- [核心特性](#核心特性)
- [快速开始](#快速开始)
- [界面预览](#界面预览)
- [项目结构](#项目结构)
- [自研数据结构与算法（真实业务应用）](#自研数据结构与算法真实业务应用)
- [实测性能摘要](#实测性能摘要)
- [自动化测试](#自动化测试)
- [文档索引](#文档索引)
- [客观限制与未实现功能](#客观限制与未实现功能)

## 核心特性

**设备互联**
- UDP 广播局域网设备发现（2 秒周期宣告，携带设备身份、端口、证书指纹与已验证链路）
- TLS 1.2+（OpenSSL）加密 P2P 连接；自签名证书 + SHA-256 指纹信任（TOFU）+ 6 位数字比较配对
- 设备指纹不一致会被直接拒绝（防冒充）；未完成信任认证的连接不能发送任何业务消息
- 邻接表设备拓扑图 + Dijkstra 最短路径规划（权重 = RTT + 带宽代价）

**文件传输**
- 单文件、多文件、完整文件夹（保留目录结构与空目录）、文本 / 剪贴板内容
- 固定大小分块（默认 1 MiB，可配置 64 KB–16 MB），每块独立编号、偏移与 SHA-256
- 分块哈希组成 **Merkle 树**，整文件 SHA-256 双重校验；校验失败可定位损坏分块并仅重传这些分块
- **断点续传**：位图（Bitmap）持久化到 SQLite；暂停、断线、程序重启后仅传输缺失分块；源文件变化会被检测并中止（防新旧数据混合）
- 基于**优先队列（二叉堆）**的调度：多任务并发上限、滑动窗口（在途未确认分块上限）、超时重传、失败重试、任务优先级动态调整、**等待老化防饥饿**、令牌桶动态限速
- 重复文件检测（SHA-256 索引，命中则跳过重传）；同名冲突自动重命名，**绝不覆盖**已有文件
- 接收先写入 `.nxpart` 临时文件，校验通过后才合并到最终路径；路径穿越 / 符号链接 / 保留名 / 非法字符全部拒绝
- 所有接收默认需要用户授权（自动接收为显式开关）

**界面与可视化**
- Qt 6 + QML 原创界面：深色 / 浅色双主题、统一设计令牌、响应式布局、操作反馈、空状态、加载状态、Toast
- 6 大页面：设备中心、文件传输、任务管理、文件与历史、算法可视化、系统设置
- 算法可视化中心 12 个面板：排序、查找、优先队列调度、双向链表、栈、循环队列、目录多叉树、Merkle 树、拓扑图 + Dijkstra、分块位图、实时事件流、复杂度速查表；支持暂停 / 单步 / 进度拖动 / 倍速
- 无界面 CLI 客户端（`nexustransfer-cli`）与 GUI 共用同一传输引擎，支持脚本化管道

## 快速开始

### 依赖

Ubuntu 24.04 / Debian 系（已验证环境）：

```bash
sudo apt-get install -y build-essential cmake ninja-build \
  qt6-base-dev qt6-declarative-dev qt6-qpa-plugins libqt6sql6-sqlite \
  qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts \
  qml6-module-qtquick-window qml6-module-qtquick-templates qml6-module-qtqml-workerscript \
  qml6-module-qtquick-shapes qml6-module-qtquick-dialogs \
  libssl-dev libgtest-dev fonts-noto-cjk
```

其他平台：需要 Qt 6.4+（Core / Network / Sql / Concurrent / Gui / Qml / Quick / QuickControls2）、OpenSSL 3、CMake 3.21+、C++20 编译器。macOS / Windows 上代码未做平台特有处理（路径、线程、Qt API 均跨平台），但**仅在 Linux 上完成编译与运行验证**。

### 构建

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

产物位于 `build/`：

| 可执行文件 | 说明 |
| --- | --- |
| `nexustransfer` | Qt Quick / QML 桌面客户端 |
| `nexustransfer-cli` | 无界面命令行客户端 |
| `nx_tests` | GoogleTest 自动化测试（52 个用例） |
| `nx_bench` | 自研数据结构 / 算法基准测试 |
| `nx_bench_engine` | 真实 TLS 回环传输基准测试 |

### 运行

```bash
# 图形客户端（默认数据目录 ~/.local/share/NexusTransfer）
./build/nexustransfer

# 指定数据目录 / 自动截图（用于界面验证与答辩素材）
./build/nexustransfer --data-dir /tmp/nx_demo --shots /tmp/shots

# 无界面接收端（常驻，自动接收，仅打印日志）
./build/nexustransfer-cli --serve --auto-accept --auto-pair --name 笔记本-B \
    --accept-dir /tmp/B/recv --port 45655

# 无界面发送端（交互式或管道脚本；EOF 后等待进行中的任务完成再退出）
printf 'connect 127.0.0.1 45655\nsleep 1500\nsend online ./demo.bin\n' | \
  ./build/nexustransfer-cli --auto-pair --name 工作站-A --data-dir /tmp/A
```

CLI 常用命令：`info / devices / connect <ip> <port> / send <peer> <path>... / senddir <peer> <dir> / text <peer> <文本> / tasks / pause|resume|cancel <task> / prio <task> 0-3 / history / stats / rate <bytes/s> / concurrent <n> / auto on|off / quit`。

### 测试与基准

```bash
QT_QPA_PLATFORM=offscreen ./build/nx_tests            # 52 个自动化测试（含真实 TLS 双节点集成测试）
./build/nx_bench docs/benchmark/bench_core.csv        # 纯算法基准
QT_QPA_PLATFORM=offscreen ./build/nx_bench_engine docs/benchmark/bench_engine.csv  # 传输引擎基准
python3 scripts/make_charts.py docs/benchmark         # 重新生成 SVG 图表
```

## 界面预览

| 文件传输 | 文件与历史（真实排序 / 查找算法） |
| --- | --- |
| ![文件传输](docs/images/02-transfer.png) | ![历史](docs/images/04-history.png) |
| **优先队列调度可视化** | **Merkle 树构建与损坏定位** |
| ![堆](docs/images/07-viz-heap.png) | ![Merkle](docs/images/11-viz-merkle.png) |
| **拓扑图** | **浅色主题** |
| ![拓扑](docs/images/12-viz-graph.png) | ![浅色](docs/images/17-devices-light.png) |

更多截图见 [docs/images](docs/images)（共 17 张，由真实运行窗口离屏抓取）。

## 项目结构

```text
NexusTransfer/
├── CMakeLists.txt                 # 顶层构建（nx_core / nx_engine / nx_app / GUI / CLI / tests / bench）
├── src/
│   ├── core/                      # 纯 C++20：事件总线、SHA-256/Base64、JSON、类型
│   ├── data_structures/           # 自研：ArrayList、DoublyLinkedList、LinkedQueue、
│   │                              #       CircularQueue、PriorityQueue(二叉堆)、Stack、HashMap、
│   │                              #       Bitmap、MerkleTree、FileTree(多叉树)、Graph(邻接表)
│   ├── algorithms/                # 自研：插入/快速(三路划分)/归并排序、顺序/二分/下界查找
│   ├── protocol/                  # 应用层协议帧编解码（NXT1 帧、64 字节分块头、UUID）
│   ├── security/                  # 设备身份（OpenSSL 自签名证书）、TLS 配置、指纹
│   ├── network/                   # UDP 发现、TLS P2P 连接（心跳/RTT/帧缓冲）、TLS 监听
│   ├── storage/                   # SQLite：设备、任务断点、历史、文件索引、文本、设置
│   ├── engine/                    # TransferNode 传输引擎（调度/分块/续传/校验/配对/拓扑）
│   ├── application/               # AppController（业务与 QML 桥）、VizController、ThemeController
│   ├── ui/                        # main.cpp + QML（components / pages / viz）
│   └── cli/                       # 无界面 CLI
├── tests/
│   ├── unit/                      # GoogleTest：核心数据结构/算法、协议、安全、引擎集成
│   ├── benchmark/                 # bench_main.cpp（算法）、bench_engine.cpp（真实回环传输）
│   └── test_helpers.hpp
├── scripts/make_charts.py         # 由基准 CSV 生成 SVG 性能曲线（仅标准库）
└── docs/                          # 需求、架构、协议、UML、复杂度、测试与性能报告、说明书等
```

## 自研数据结构与算法（真实业务应用）

| 数据结构 / 算法 | 业务中的真实用途 |
| --- | --- |
| 泛型双向链表 `DoublyLinkedList<T>` | 最近连接设备顺序（头插 / 移动到头部）、传输历史内存链表、目录树 DFS 显式栈 |
| 动态数组 `ArrayList<T>` | 栈 / 二叉堆 / 哈希桶数组 / 排序与二分查找的底层存储 |
| 链式队列 `LinkedQueue<T>` | 等待发送任务就绪队列、目录树 BFS |
| 循环队列 `CircularQueue<T>` | 分块环形缓冲（环形队列可视化演示取模回绕） |
| 优先队列 `PriorityQueue<T>`（二叉堆） | 传输任务调度：按「基础优先级 + 等待老化」选择任务；每 tick 用 `build()` 重建以应用老化；支持任意位置删除（取消）、调优先级 |
| 顺序栈 `Stack<T>` | 目录浏览器后退 / 前进导航、迭代扫描与 DFS 显式栈 |
| 哈希表 `HashMap<K,V>`（链地址法 + 质数桶） | `fileId → taskId` 分块路由（每块 O(1) 查任务）、设备注册表、历史 SHA-256 / 文件名索引、图顶点 `id → 下标` |
| 哈希查找 | 历史记录哈希模式检索；去重索引（SQLite 哈希索引） |
| 顺序查找 / 二分查找（lowerBound） | 历史记录线性检索与排序后前缀检索（界面实时显示比较次数） |
| 插入 / 快速 / 归并排序 + 自适应选择 | 历史记录按时间 / 名称 / 大小 / 状态 / 速度 / 方向排序（界面显示算法、比较次数、移动次数、耗时） |
| 位图 `Bitmap` | 断点续传核心：每一位对应一个分块，持久化到 SQLite，双方交换位图后只传缺失块 |
| Merkle 树（SHA-256） | 邀约携带分块哈希叶子与根；接收端逐块校验 + 整文件校验；损坏分块定位与重传 |
| 多叉目录树 `FileTree` | 文件夹传输：扫描构建 → 序列化为清单 → 接收端反序列化恢复目录结构（含空目录）；目录大小递归统计、DFS/BFS |
| 图（邻接表）+ BFS/DFS/Dijkstra | 设备拓扑：顶点=设备，边=真实 TLS 验证过的连接；权重由 RTT / 带宽换算；最短路径规划 |

详见 [数据结构设计说明](docs/03-数据结构设计说明.md) 与 [数据结构与业务映射表](docs/13-数据结构与业务映射表.md)。

## 实测性能摘要

> 以下数据全部来自本仓库基准程序在当前容器（2 vCPU、Ubuntu 24.04、-O3 Release）上的真实输出，原始数据见 [docs/benchmark](docs/benchmark)。

**排序（随机数据，耗时 ms）**

| 算法 | n=1,000 | n=5,000 | n=20,000 | n=100,000 |
| --- | ---: | ---: | ---: | ---: |
| 插入排序 | 2.285 | 55.741 | — | — |
| 快速排序（三路划分） | 0.197 | 1.117 | 6.603 | 32.672 |
| 归并排序 | 0.204 | 1.220 | 6.172 | 34.675 |

![排序](docs/images/chart_sort_random.svg)

**查找（1000 次随机查询平均 μs）**

| n | 顺序查找 | 二分查找 | 哈希查找 |
| ---: | ---: | ---: | ---: |
| 1,000 | 2.73 (508 次比较) | 0.17 (9.0) | 0.10 (1.0) |
| 100,000 | 252.16 (49,596) | 0.27 (15.7) | 0.39 (1.0) |
| 1,000,000 | 2,601.16 (502,396) | 0.44 (18.9) | 0.62 (1.0) |

**真实 TLS 回环传输（32 MiB）**

| 分块大小 | 耗时 | 吞吐 |
| ---: | ---: | ---: |
| 64 KB | 2886 ms | 11.1 MB/s |
| 256 KB | 1096 ms | 29.2 MB/s |
| 1 MB | 819 ms | 39.1 MB/s |
| 4 MB | 873 ms | 36.7 MB/s |

- 滑动窗口（256 KB 分块）：窗口 2 → 5.9 MB/s，4 → 11.1，8 → 18.0，32 → 24.5 MB/s
- 256 MiB 大文件：6021 ms（42.5 MB/s），进程峰值 RSS 112.7 MB（未见随文件线性增长）
- 断点续传：暂停在 48/96 块后恢复，最终仅补齐缺失分块，内容一致
- 限速 2 MiB/s 发送 8 MiB：3641 ms 完成（含初始令牌突发），实际 2.20 MB/s

完整分析见 [性能测试报告](docs/10-性能测试报告.md)。

## 自动化测试

`nx_tests` 共 52 个用例（`--gtest_brief=1` 全绿）：

- **核心结构与算法**（数据结构正确性、堆性质、哈希冲突与扩容、位图、Merkle 证明、FileTree 序列化、Dijkstra 与 Floyd-Warshall 随机对拍、排序多形态正确性、**Tracer 事件回放一致性**、查找比较次数、事件总线节流）
- **协议**（帧往返、粘包拆包逐字节喂入、非法帧拒绝、20000 次随机 fuzz 不崩溃、分块负载校验）
- **安全**（路径穿越 / 符号链接 / 保留名 / 超长路径拒绝、完整性校验与损坏定位、身份证书生成与重载、发现报文解析与资源上限）
- **引擎集成（真实回环 TLS 双节点）**：配对与信任、手动配对双向确认与拒绝、单文件校验、批量 + 零字节文件 + 文本、文件夹（空目录恢复）、暂停 / 恢复（跳过已有分块）、取消清理、拒绝邀约、**接收端重启后续传**、**源文件被修改中止**、限速、优先级、重复文件去重跳过、同名冲突不覆盖、未连接防护。

测试报告见 [测试报告](docs/09-测试报告.md)。

## 文档索引

| 文档 | 内容 |
| --- | --- |
| [01 软件需求规格说明书](docs/01-需求规格说明书.md) | 角色、用例、功能与非功能需求、边界与约束 |
| [02 系统架构设计](docs/02-系统架构设计.md) | 分层架构、模块职责、依赖规则、关键设计决策 |
| [03 数据结构设计说明](docs/03-数据结构设计说明.md) | 11 种自研结构的存储布局、接口、内存管理、复杂度 |
| [04 核心算法与流程图](docs/04-核心算法与流程图.md) | 分块 / 续传 / 调度 / 校验 / 配对 流程与状态机 |
| [05 网络通信协议说明](docs/05-网络通信协议说明.md) | 帧格式、22 种消息、分块负载、时序与异常处理 |
| [06 UML 类图](docs/06-UML类图.md) | 模块类图、任务 / 连接状态机、交互时序 |
| [07 算法伪代码](docs/07-算法伪代码.md) | 关键算法伪代码汇总 |
| [08 复杂度分析](docs/08-复杂度分析.md) | 时间复杂度 / 空间复杂度总表与推导 |
| [09 测试报告](docs/09-测试报告.md) | 测试策略、52 个用例清单与结论 |
| [10 性能测试报告](docs/10-性能测试报告.md) | 全部实测数据、曲线、分析与优化建议 |
| [11 用户使用说明书](docs/11-用户使用说明书.md) | 安装、配对、传输、可视化、设置、常见问题 |
| [12 演示与答辩资料](docs/12-演示与答辩资料.md) | 演示脚本、答辩要点、可能提问与回答 |
| [13 数据结构与业务映射表](docs/13-数据结构与业务映射表.md) | 每个结构 / 算法 → 代码位置 → 业务调用点 |
| [14 已实现与未实现清单](docs/14-已实现与未实现清单.md) | 客观功能清单与限制说明 |

## 客观限制与未实现功能

- **平台**：源码按跨平台编写，但当前仅在本环境（Linux x86_64）完成编译、测试与运行验证；Windows / macOS 未实际构建，Android / iOS 客户端未开发。
- **网络范围**：仅支持同一局域网直连；**跨互联网传输、信令、NAT 穿透、中继转发未实现**。
- **多跳中继**：拓扑图与 Dijkstra 仅提供路径规划与展示，**未实现真实的多跳数据中继**。
- **安全模型**：使用自签名证书 + 指纹固定（TOFU）+ 数字配对码；未接入 CA/PKI，未做证书吊销检查；PIN 码由被连接方生成、双方界面比对。
- **分块策略**：固定分块大小（可配置）；「按网络状态自适应调整分块」未实现。
- **剪贴板**：提供文本发送 / 接收与记录，未实现系统剪贴板自动同步。
- **调度**：非抢占式（运行中的任务不会被更高优先级任务中断）；优先级仅影响等待队列。
- **界面自动化**：GUI 通过离屏截图与真实数据流人工核对验证，未编写 UI 自动化测试；`nx_tests` 覆盖引擎与算法层。
- **单连接**：同一对设备仅维护一条 TLS 连接；未实现连接池与多路复用。
