# NetBar 网吧计时计费系统

基于 Qt 6 C++ 的三端项目：Qt Widgets UI 端、控制台服务端、控制台 AI 端。数据库使用 SQLite，三端通过“4 字节大端长度 + JSON”协议通信。

## 功能

- 机位状态查看、会员/散客上机登记、下机结算。
- 会员开户、充值、余额扣款；散客现金或扫码模拟支付。
- 按日、月、机位聚合订单数、收入和上机时长。
- 余额不足提醒、自动下机，服务端重启后补算停机期间费用。
- UI 将问题和所选日期范围内的营业报表发给服务端，由服务端转发给 AI 端，AI 端调用大模型 API 后返回经营分析。

## 工程结构

```text
NetBar/
├── CMakeLists.txt
├── common/protocol.h       # 三端共用通信协议与粘包处理
├── client/                # Qt Widgets UI 端
├── server/                # 计费、数据库与 AI 转发
├── ai/                    # 大模型 API 调用
└── tests/integration.py   # 三端集成测试
```

构建目标：

| 目标 | 程序类型 | Qt 模块 |
| --- | --- | --- |
| `netbar_client` | 桌面程序 | Core、Network、Widgets |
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

测试覆盖：上机、重复占用拦截、会员和散客结算、余额提醒与自动下机、停机补算、日/月/机位报表、AI 问答链路和 UI 离屏启动。运行前需确保本机 `9000`、`9100` 端口空闲。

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
