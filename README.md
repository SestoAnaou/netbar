# NetBar 网吧计时计费系统

基于 Qt 6 C++ 的三端项目：Qt Widgets UI 端、控制台服务端、控制台 AI 端。数据库使用 SQLite，三端通过“4 字节大端长度 + JSON”协议通信。

## 功能

- 左侧导航与统一 QSS 主题（深色电竞 + 轻玻璃：深蓝黑渐变背景、青紫光斑、半透明卡片），营业总览展示收入、时长、在线人数、机位利用率和余额预警。
- 机位卡按状态显示边框与光晕：计费中 2.4s 呼吸灯、余额不足 1s 闪烁，悬停上移 2px；页面切换 200ms 淡入，统计数字 600ms OutCubic 滚动。
- 已接入项目 Logo、区域等距插图、设施与硬件图标、AI 头像，以及会员和报表空状态插图；包间窄卡片会自动切换紧凑布局。
- 可缩放网吧平面图：大厅、两个包间、中央走道、大门、收银台、卫生间、储物间和休息区分散布置。
- 12 个机位按实际空间显示，支持计费动态提示、余额预警，点击后查看区域、CPU、GPU、内存和价格，并完成上机、充值和结算。
- 会员开户、搜索、充值、余额扣款；散客现金或扫码模拟支付。
- 按日、月、机位聚合订单数、收入和上机时长，提供收入趋势、机位排行、支付方式图表及 CSV 导出。
- 余额不足非阻塞通知、自动下机、服务端断线数据保留，重启后补算停机期间费用。
- 对话式 AI 助手支持历史消息、快捷问题、失败重试和回答复制；用户气泡按内容宽度显示，AI 回复逐字输出并支持 Markdown 标题、加粗、列表、引用和代码块排版；UI 将问题及报表发给服务端，由服务端转发给 AI 端调用 DeepSeek API。
- AI 页面默认折叠 DeepSeek API Key、Base URL 和模型设置。Key 只保存在 UI 内存并随每次请求传递，服务端与 AI 端均不持久化，关闭 UI 后需重新填写。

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

AI 端使用 DeepSeek 的 `/chat/completions` 接口。通常无需在命令行填写密钥，直接启动：

```bash
./netbar_ai
```

然后在 UI 的「AI 助手」页面展开「DeepSeek 接口设置」临时填写：

- API Key：密码框输入，仅本次 UI 运行有效，不写入文件、数据库或 Git 配置。
- Base URL：默认 `https://api.deepseek.com`，远程接口必须使用 HTTPS，本机模拟服务可使用 HTTP。
- 模型：默认 `deepseek-flash`，可按账号可用模型修改。

每次提问时，UI 将 Key 随请求发给服务端，服务端仅透传，AI 端用于本次 `Authorization: Bearer` 请求后即丢弃。留空 Key 时，AI 端才回退到以下环境变量，便于命令行开发和自动化测试。出于安全考虑，使用环境变量 Key 时，Base URL 固定为 AI 端启动时配置的地址，不接受请求改写；只有显式填写临时 Key 时才能使用请求指定的 Base URL。

```bash
export NETBAR_AI_API_KEY="你的 API 密钥"
export NETBAR_AI_BASE_URL="https://api.deepseek.com"
export NETBAR_AI_MODEL="deepseek-flash"
./netbar_ai
```

- `NETBAR_AI_PORT` 默认值：`9100`
- `.env.example` 只提供变量名和占位符；程序不会自动读取 `.env`。
- 不在日志中输出请求头或密钥；上游错误信息若包含密钥，会被脱敏。
- AI 回复中的链接仅用于展示，聊天窗口不会自动打开本地或外部链接。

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

测试覆盖：上机、重复占用拦截、会员和散客结算、余额提醒与自动下机、停机补算、日/月/机位报表、上机时长与支付方式聚合、连接状态、AI 问答链路、临时密钥优先、环境变量兜底及固定 Base URL、远程 HTTPS 限制、日志脱敏和图表 UI 离屏启动。运行前需确保本机 `9000`、`9100` 端口空闲。

## 上传 GitHub 前的安全说明

仓库中的 `.gitignore` 已排除 `.env`、数据库、日志、构建目录和本地 IDE 配置，只提交 `.env.example` 占位示例。上传前仍应检查源码、测试、README 和截图中不存在真实 Key，并在 GitHub 开启 Secret scanning 与 Push protection。若真实 Key 曾被提交，仅删除文件不够，应立即吊销并更换，同时清理 Git 历史。

当前未实现登录和权限验证，因此服务端与 AI 端均只监听本机地址。不要直接将端口暴露到局域网或公网。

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

金额统一以整数“分”存储，时间统一使用秒级时间戳。
