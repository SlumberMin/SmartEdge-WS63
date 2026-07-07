# SmartEdge WS63 全屋智能控制系统

基于 WS63E/WS63 的全屋智能无感交互与多设备同步控制系统。项目以主网关为中心，通过 SLE 接入照明、环境、家电和安防节点，并提供本地触摸屏、实体按键、手势、BLE、HTTP、MQTT 和 Flutter App 等多种控制入口，实现多设备状态同步、场景联动和现场演示闭环。

> 本仓库只包含 SmartEdge 项目代码：固件 sample 与 Flutter App。完整官方 fbb_ws63 SDK、烧录产物、语音/图片资源、视频素材和设计报告不包含在本仓库中。

## 核心特性

| 特性 | 说明 |
| --- | --- |
| 中心网关架构 | WS63E 网关负责本地 UI、状态汇聚、协议转换、场景调度和多链路接入。 |
| SLE 多节点组网 | 照明、环境、家电、安防节点通过统一地址体系接入网关。 |
| 统一应用层帧协议 | 控制、状态、同步、维护和告警消息使用统一帧结构，便于多端一致解析。 |
| 多入口协同控制 | 触摸、按键、PAJ 手势、BLE、HTTP、MQTT 和 App 统一进入网关控制模型。 |
| 实物演示闭环 | 支持网关显示、节点执行、传感采集、状态上报、移动端同步和场景反馈。 |
| Flutter 移动端 | App 支持 BLE 近场连接、HTTP 局域网控制、MQTT 配置与状态展示。 |

## 系统架构

```mermaid
flowchart LR
    App["Flutter App<br/>BLE / HTTP / MQTT"] --> GW["WS63E 主网关<br/>LCD 触摸 / 按键 / 手势 / 雷达<br/>WiFi / BLE / SLE"]
    Browser["局域网浏览器<br/>HTTP API"] --> GW
    Cloud["MQTT Broker / 云端入口"] <--> GW

    GW <--> Light["智能照明节点<br/>主灯亮度 / 色温<br/>WS2812 灯带 / OLED"]
    GW <--> Env["环境监测节点<br/>温湿度 / 光照 / 气压<br/>紫外线 / PM2.5 / OLED"]
    GW <--> Appliance["智能家电节点<br/>红外学习/发射<br/>继电器 / RS485 / 按键"]
    GW <--> Security["智能门窗安防节点<br/>门磁 / 烟雾 / 水浸<br/>紧急按钮 / 蜂鸣告警"]

    GW --> Scene["统一场景逻辑<br/>回家 / 离家 / 睡眠 / 观影 / 告警"]
    Scene --> Light
    Scene --> Appliance
    Scene --> Security
```

## 功能模块

| 模块 | 代码位置 | 功能 |
| --- | --- | --- |
| 主网关 | `firmware/smartedge_ws63/gateway_ui` | LCD UI、触摸、按键、PAJ 手势、雷达存在检测、SLE 网关、BLE 配网、HTTP/MQTT、SD/FatFs、主题与语音资源入口。 |
| 照明节点 | `firmware/smartedge_ws63/iiczm` | 主灯开关、亮度、冷暖色温、WS2812 灯带、OLED 状态显示、本地按键控制。 |
| 环境节点 | `firmware/smartedge_ws63/envir` | DHT20、BH1750、BMP180、GUVA-S12SD、DC01 PM2.5 数据采集与 OLED 多页显示。 |
| 家电节点 | `firmware/smartedge_ws63/jdkzjd` | 红外学习/发射、四路继电器、本地按键、RS485 演示发送。 |
| 安防节点 | `firmware/smartedge_ws63/security` | 门磁、烟雾、水浸、自复位按钮、蜂鸣器报警与安防状态上报。 |
| 移动端 App | `app/smart_home_app` | 设备状态展示、照明/家电/环境控制、BLE 配网、HTTP/MQTT 控制入口。 |

## 仓库结构

```text
SmartEdge-WS63/
├── firmware/
│   └── smartedge_ws63/        # WS63E/WS63 固件 sample
│       ├── gateway_ui/        # 主网关
│       ├── iiczm/             # 智能照明节点
│       ├── envir/             # 环境监测节点
│       ├── jdkzjd/            # 家电控制节点
│       ├── security/          # 门窗/安防节点
│       └── csrc/              # U8G2/OLED 相关源码
└── app/
    └── smart_home_app/        # Flutter 移动端
```

## 固件构建

本仓库不是完整 SDK，固件代码需要放入官方 fbb_ws63 SDK 中编译：

1. 获取并准备官方 fbb_ws63 SDK。
2. 将 `firmware/smartedge_ws63` 复制到 SDK 的 `src/application/samples/smartedge_ws63`。
3. 在 SDK 根目录进入 `src`，按需要通过 Kconfig 选择固件角色：
   - `SMARTEDGE_SUPPORT_GATEWAY`
   - `SMARTEDGE_SUPPORT_LIGHTING_NODE`
   - `SMARTEDGE_SUPPORT_ENVIRONMENT_NODE`
   - `SMARTEDGE_SUPPORT_APPLIANCE_NODE`
   - `SMARTEDGE_SUPPORT_SECURITY_NODE`
4. 执行 clean build：

```powershell
python build.py -c ws63-liteos-app -j4
```

构建成功时应看到类似输出：

```text
######### Build target:ws63_liteos_app success
packet success!
```

生成的 `.fwpkg` 位于 SDK 输出目录中，烧录时应使用最终 `.fwpkg` 文件，不要误用中间 `.bin` 文件。

## App 运行

Flutter App 位于 `app/smart_home_app`：

```powershell
cd app/smart_home_app
flutter pub get
flutter analyze --no-pub
flutter run
```

App 主要依赖：

| 依赖 | 用途 |
| --- | --- |
| `flutter_blue_plus` | BLE 扫描、连接、配网和状态查询。 |
| `http` | 局域网 HTTP 控制和状态读取。 |
| `mqtt_client` | MQTT 连接、命令下发和状态同步。 |
| `flutter_riverpod` | App 状态管理。 |
| `fl_chart` | 数据展示扩展。 |

## 统一帧协议摘要

网关、节点和移动端围绕同一应用层帧结构工作：

| 字段 | 长度 | 含义 |
| --- | --- | --- |
| 帧头 | 1 B | 固定为 `0xAA`。 |
| 源地址 | 1 B | 发送方地址。 |
| 目标地址 | 1 B | 接收方、设备组或广播地址。 |
| 命令字 | 1 B | 控制、上报、同步、维护或告警类型。 |
| 数据长度 | 1 B | 数据体长度，最大 247 B。 |
| 数据体 | 0-247 B | 命令参数或状态数据。 |
| 校验 | 1 B | 从帧头到数据体的 8 位累加和。 |

地址规划：

| 地址 | 含义 |
| --- | --- |
| `0x00` | 主网关 |
| `0x01-0x0F` | 节点单播地址 |
| `0x10` | 照明组 |
| `0x11` | 环境组 |
| `0x12` | 家电组 |
| `0x13` | 安防组 |
| `0xFF` | 广播 |

控制闭环：

```text
本地 UI / 按键 / 手势 / App / HTTP / MQTT
        ↓
网关统一解析控制意图
        ↓
封装应用层帧并通过 SLE 下发节点
        ↓
节点执行并返回 ACK / 状态帧
        ↓
网关刷新 LCD、App、HTTP/MQTT 状态
```

## 当前完成度与测试数据

| 项目 | 当前结果 |
| --- | --- |
| 系统组成 | 1 个主网关 + 照明、环境、家电、安防四类业务节点 + Flutter App。 |
| 节点容量 | 网关并发连接上限按 8 个 SLE 节点配置，地址规划覆盖 15 个节点号。 |
| 协议帧长 | 数据体最大 247 B，单帧总长度最大 253 B。 |
| 本地显示 | 网关使用 240 x 296 LCD 展示首页、仪表盘、节点状态和控制反馈。 |
| 状态上报周期 | 照明、家电约 1.5 s；环境采样 1000 ms，完整上报约 2.4-2.8 s；安防状态 3 s、心跳 10 s。 |
| 控制处理 | 现场记录中 SLE 接收/回调处理耗时多为 0-10 ms，节点收到命令后执行并返回 ACK。 |
| 上报成功率 | 环境 384/385 次成功，照明 404/404 次成功，家电 423/423 次成功，合计约 99.92%。 |
| 断链恢复 | 现场记录中一次 SLE 断开后约 20 s 恢复连接。 |

## 注意事项

- 本仓库不内置 WiFi 密码、MQTT 密钥或云端账号信息，相关配置需通过 Kconfig、App 配网或运行时配置填写。
- 本仓库不包含完整 fbb_ws63 SDK，固件不能在本仓库中独立完成编译。
- SD 卡主题、语音 PCM、壁纸、固件包和比赛视频素材不放入仓库。
- 通信距离和功耗需要在固定距离、RSSI 记录和外接功耗仪条件下单独测试，本仓库 README 不写入无采样依据的数值。
- 若继续扩展节点类型，应保持统一帧协议、地址规划和 App/HTTP/MQTT 字段一致。

