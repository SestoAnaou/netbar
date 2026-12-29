# NetBar 网吧计时计费系统

基于 Qt 6 C++ 的三端项目：Qt Widgets UI 端、控制台服务端、控制台 AI 端。数据库使用 SQLite，三端通过“4 字节大端长度 + JSON”协议通信。

## 功能

- 左侧导航与统一 QSS 主题，营业总览展示收入、时长、在线人数、机位利用率和余额预警。
- 已接入项目 Logo、区域等距插图、设施与硬件图标、AI 头像，以及会员和报表空状态插图；包间窄卡片会自动切换紧凑布局。
- 可缩放网吧平面图：大厅、两个包间、中央走道、大门、收银台、卫生间、储物间和休息区分散布置。
- 12 个机位按实际空间显示，支持计费动态提示、余额预警，点击后查看区域、CPU、GPU、内存和价格，并完成上机、充值和结算。
- 会员开户、搜索、充值、余额扣款；散客现金或扫码模拟支付。
- 按日、月、机位聚合订单数、收入和上机时长，提供收入趋势、机位排行、支付方式图表及 CSV 导出。
- 余额不足非阻塞通知、自动下机、服务端断线数据保留，重启后补算停机期间费用。
- 对话式 AI 助手支持历史消息、快捷问题、失败重试和回答复制；UI 将问题及报表发给服务端，由服务端转发给 AI 端调用大模型 API。

## 工程结构

```text
NetBar/
├── CMakeLists.txt
├── common/protocol.h       # 三端共用通信协议与粘包处理
├── assets/                # Qt 资源清单与界面图片
├── client/                # Qt Widgets UI 端
├── server/                # 计费、数据库与 AI 转发
├── ai/                    # 大模型 API 调用
└── tests/integration.py   # 三端集成测试
```

## 平面布局与默认机位配置

| 机位 | 区域 | CPU | GPU | 内存 | 默认单价（15 分钟） |
| --- | --- | --- | --- | --- | --- |
| 1—4 | 大厅·标准区 | i5-12400F | RTX 3060 | 16 GB | 1.00 元 |
| 5—8 | 大厅·电竞区 | i5-13400F | RTX 4060 | 16 GB | 1.50 元 |
| 9—10 | 包间 A | i7-13700F | RTX 4070 | 32 GB | 2.00 元 |
| 11—12 | 包间 B | i7-14700F | RTX 4070 Super | 32 GB | 2.50 元 |

大厅位于中央，包间位于右侧；卫生间、储物间和休息区位于左侧，大门与收银台靠近下方入口，区域之间通过走道连接。平面图使用 Qt 图形视图绘制，可随窗口等比例适配，也可通过顶部“放大 / 缩小 / 适应窗口”按钮或鼠标滚轮缩放，放大后拖拽移动视图。

图片统一位于 `assets/images/`，通过 `assets/resources.qrc` 编译进 UI 可执行文件，运行时不依赖原图所在目录。替换图片时保持文件名不变并重新编译即可。

服务端启动时会自动为旧数据库补充配置字段和新增机位，保留已有会员、账单、上机记录及原机位价格。

构建目标：

| 目标 | 程序类型 | Qt 模块 |
| --- | --- | --- |
| `netbar_client` | 桌面程序 | Core、Network、Widgets、Charts |
| `netbar_server` | 控制台程序 | Core、Network、Sql |
| `netbar_ai` | 控制台程序 | Core、Network |

## 构建

用 Qt Creator 打开根目录 `CMakeLists.txt`，选择 Qt 6 套件后构建整个项目。

也可使用命令行（将 Qt 路径替换为本机路径）：

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/macos
cmake --build build -j 4
```

## 运行

建议按 AI 端、服务端、UI 端的顺序启动。AI 端不是基础计费功能的依赖，未启动时仅 AI 问答不可用。

### 1. AI 端

AI 端使用 OpenAI 兼容的 `/chat/completions` 接口，通过环境变量配置：

```bash
export NETBAR_AI_API_KEY="你的 API 密钥"
export NETBAR_AI_BASE_URL="https://api.openai.com/v1"
export NETBAR_AI_MODEL="你的模型名称"
./netbar_ai
```

- `NETBAR_AI_BASE_URL` 默认值：`https://api.openai.com/v1`
- `NETBAR_AI_MODEL` 默认值：`gpt-4o-mini`
- `NETBAR_AI_PORT` 默认值：`9100`
- 密钥只从环境变量读取，不写入源码或数据库。

### 2. 服务端

```bash
./netbar_server
```

默认监听本机 `9000` 端口，每 900 秒（15 分钟）为一个计费单元。演示时可传入较短单元：

```bash
./netbar_server 10
```

数据库文件为服务端当前工作目录下的 `netbar.db`。在 Qt Creator 中运行时，可在“运行设置”中指定工作目录。

### 3. UI 端

```bash
./netbar_client
```

UI 自动连接本机 `9000` 端口，断线后每 2 秒重试。机位页面每 5 秒刷新一次。

## 集成测试

测试会启动三端和本地模拟大模型 API，使用临时目录中的数据库，不会修改正式 `netbar.db`，也不会请求真实大模型服务。

```bash
python3 tests/integration.py
```

如果构建产物不在默认目录，可传入构建目录：

```bash
python3 tests/integration.py /path/to/build
```

测试覆盖：上机、重复占用拦截、会员和散客结算、余额提醒与自动下机、停机补算、日/月/机位报表、上机时长与支付方式聚合、连接状态、AI 问答链路和图表 UI 离屏启动。运行前需确保本机 `9000`、`9100` 端口空闲。

## 技术点对应代码

| 技术点 | 位置 |
| --- | --- |
| 时间轮 | `server/timewheel.h`，负责余额提醒和自动下机 |
| 有序计费队列 | `server/billing.cpp` 的 `m_queue`、`chargeDue()` |
| 事务一致性 | `server/billing.cpp` 的 `stop()` |
| 报表聚合 | `server/billing.cpp` 的 `report` 命令 |
| 粘包与拆包 | `common/protocol.h` |
| AI 异步转发 | `server/server.cpp` |
| 大模型 API 调用 | `ai/aiserver.cpp` |

金额统一以整数“分”存储，时间统一使用秒级时间戳。当前未实现登录和权限验证，因此服务端与 AI 端均只监听本机地址。
