import 'package:flutter/material.dart';
import 'dart:async';

import 'package:flutter_riverpod/flutter_riverpod.dart';
import '../models/frame.dart';
import '../services/ble_service.dart';
import '../services/transport.dart';
import '../services/http_transport.dart';
import '../services/mqtt_transport.dart';
import 'lighting_page.dart';
import 'environment_page.dart';
import 'appliance_page.dart';
import 'gateway_peripherals_page.dart';
import 'settings_page.dart';

// ── Providers ──────────────────────────────────────────────────────────

final bleServiceProvider = Provider<BleService>((ref) => BleService());

final connectionProvider = StreamProvider<bool>((ref) {
  return ref.watch(bleServiceProvider).connectionStream;
});

final framesProvider = StreamProvider<Frame>((ref) {
  return ref.watch(bleServiceProvider).frameStream;
});

/// 当前活跃的传输通道 (BLE/HTTP/MQTT)
final activeTransportProvider = StateProvider<TransportType?>((ref) => null);

/// HTTP 传输实例
final httpTransportProvider = Provider<HttpTransport>((ref) => HttpTransport());

/// MQTT 传输实例
final mqttTransportProvider = Provider<MqttTransport>((ref) => MqttTransport());

/// 连接状态 (多通道统一)
final transportStateProvider = StreamProvider<TransportState>((ref) {
  final type = ref.watch(activeTransportProvider);
  if (type == TransportType.http) {
    return ref.watch(httpTransportProvider).stateStream;
  }
  if (type == TransportType.mqtt) {
    return ref.watch(mqttTransportProvider).stateStream;
  }
  // BLE 通过 connectionProvider 单独处理
  return const Stream.empty();
});

/// 节点信息
class NodeInfo {
  final int addr;
  final NodeType type;
  final int batteryPercent;
  final DateTime lastSeen;
  NodeInfo({
    required this.addr,
    required this.type,
    this.batteryPercent = 100,
    required this.lastSeen,
  });
}

/// 节点管理
final nodesProvider = StateNotifierProvider<NodesNotifier, Map<int, NodeInfo>>((
  ref,
) {
  final ble = ref.watch(bleServiceProvider);
  final http = ref.watch(httpTransportProvider);
  final mqtt = ref.watch(mqttTransportProvider);
  return NodesNotifier(ble, http, mqtt);
});

class NodesNotifier extends StateNotifier<Map<int, NodeInfo>> {
  late final StreamSubscription<Frame> _bleSub;
  late final StreamSubscription<Frame> _httpSub;
  late final StreamSubscription<Frame> _mqttSub;

  NodesNotifier(BleService ble, HttpTransport http, MqttTransport mqtt)
    : super({}) {
    _bleSub = ble.frameStream.listen(_handleFrame);
    _httpSub = http.frameStream.listen(_handleFrame);
    _mqttSub = mqtt.frameStream.listen(_handleFrame);
  }

  void _handleFrame(Frame frame) {
    if (frame.cmd == MaintCmd.nodeReg.value) {
      final reg = NodeRegistration.parse(frame.data);
      if (reg != null) {
        state = {
          ...state,
          reg.nodeAddr: NodeInfo(
            addr: reg.nodeAddr,
            type: reg.nodeType,
            lastSeen: DateTime.now(),
          ),
        };
      }
    } else if (frame.cmd == MaintCmd.heartbeatAck.value) {
      final hb = NodeHeartbeat.parse(frame.data);
      if (hb != null && state.containsKey(hb.nodeAddr)) {
        state = {
          ...state,
          hb.nodeAddr: NodeInfo(
            addr: hb.nodeAddr,
            type: state[hb.nodeAddr]!.type,
            batteryPercent: hb.batteryPercent,
            lastSeen: DateTime.now(),
          ),
        };
      }
    } else if (frame.cmd == MaintCmd.nodeOffline.value) {
      if (frame.data.isNotEmpty) {
        final updated = Map<int, NodeInfo>.from(state);
        updated.remove(frame.data[0]);
        state = updated;
      }
    } else if (frame.srcAddr != FrameConstants.gatewayAddr &&
        !state.containsKey(frame.srcAddr)) {
      NodeType? type;
      if (frame.cmd == UpCmd.lightStateReport.value) {
        type = NodeType.lighting;
      } else if (frame.cmd == UpCmd.sensorReadReply.value ||
          frame.cmd == UpCmd.tempHumiReport.value) {
        type = NodeType.environment;
      } else if (frame.cmd == UpCmd.relayStateReport.value) {
        type = NodeType.appliance;
      } else if (frame.cmd == UpCmd.securityStateReport.value) {
        type = NodeType.security;
      }
      if (type != null) {
        state = {
          ...state,
          frame.srcAddr: NodeInfo(
            addr: frame.srcAddr,
            type: type,
            lastSeen: DateTime.now(),
          ),
        };
      }
    }
  }

  @override
  void dispose() {
    _bleSub.cancel();
    _httpSub.cancel();
    _mqttSub.cancel();
    super.dispose();
  }
}

final securityStateProvider = StateNotifierProvider<SecurityStateNotifier, SecurityState?>((ref) {
  final ble = ref.watch(bleServiceProvider);
  final http = ref.watch(httpTransportProvider);
  final mqtt = ref.watch(mqttTransportProvider);
  return SecurityStateNotifier(ble, http, mqtt);
});

class SecurityStateNotifier extends StateNotifier<SecurityState?> {
  late final StreamSubscription<Frame> _bleSub;
  late final StreamSubscription<Frame> _httpSub;
  late final StreamSubscription<Frame> _mqttSub;

  SecurityStateNotifier(BleService ble, HttpTransport http, MqttTransport mqtt)
      : super(null) {
    _bleSub = ble.frameStream.listen(_handleFrame);
    _httpSub = http.frameStream.listen(_handleFrame);
    _mqttSub = mqtt.frameStream.listen(_handleFrame);
  }

  void _handleFrame(Frame frame) {
    if (frame.cmd == UpCmd.securityStateReport.value) {
      final parsed = SecurityState.parse(frame.srcAddr, frame.data);
      if (parsed != null) {
        state = parsed;
      }
    } else if (frame.cmd == MaintCmd.nodeOffline.value &&
        frame.data.isNotEmpty &&
        state?.nodeAddr == frame.data[0]) {
      state = null;
    }
  }

  @override
  void dispose() {
    _bleSub.cancel();
    _httpSub.cancel();
    _mqttSub.cancel();
    super.dispose();
  }
}

// ── HomePage ───────────────────────────────────────────────────────────

class HomePage extends ConsumerStatefulWidget {
  const HomePage({super.key});

  @override
  ConsumerState<HomePage> createState() => _HomePageState();
}

class _HomePageState extends ConsumerState<HomePage> {
  bool _isScanning = false;
  String _connectionStatus = '已断开';
  TransportType? _activeTransport;

  @override
  void initState() {
    super.initState();
    ref.read(bleServiceProvider).connectionStream.listen((connected) {
      if (mounted) {
        setState(() {
          _connectionStatus = connected ? '已连接 (BLE)' : '已断开';
        });
        if (connected) {
          ref.read(bleServiceProvider).sendFrame(FrameBuilder.heartbeatQuery());
        }
      }
    });
  }

  /// BLE 扫描连接
  Future<void> _scanAndConnectBle() async {
    setState(() => _isScanning = true);
    final ble = ref.read(bleServiceProvider);
    final device = await ble.scanForGateway();
    if (device != null) {
      final ok = await ble.connect(device);
      if (ok) {
        ble.sendFrame(FrameBuilder.heartbeatQuery());
        setState(() {
          _activeTransport = TransportType.ble;
          _connectionStatus = '已连接 (BLE)';
        });
        ref.read(activeTransportProvider.notifier).state = TransportType.ble;
      }
    }
    if (mounted) setState(() => _isScanning = false);
  }

  /// HTTP 连接
  Future<void> _connectHttp(String ip, int port) async {
    setState(() {
      _connectionStatus = '连接中...';
      _isScanning = true;
    });

    final httpT = ref.read(httpTransportProvider);
    final ok = await httpT.connect({'ip': ip, 'port': port});

    if (ok) {
      setState(() {
        _activeTransport = TransportType.http;
        _connectionStatus = '已连接 (HTTP)';
      });
      ref.read(activeTransportProvider.notifier).state = TransportType.http;
    } else {
      setState(() => _connectionStatus = '连接失败');
    }
    if (mounted) setState(() => _isScanning = false);
  }

  /// MQTT 连接
  Future<void> _connectMqtt(Map<String, dynamic> params) async {
    setState(() {
      _connectionStatus = '连接中...';
      _isScanning = true;
    });

    final mqtt = ref.read(mqttTransportProvider);
    final ok = await mqtt.connect(params);

    if (ok) {
      setState(() {
        _activeTransport = TransportType.mqtt;
        _connectionStatus = '已连接 (MQTT)';
      });
      ref.read(activeTransportProvider.notifier).state = TransportType.mqtt;
    } else {
      setState(() => _connectionStatus = '连接失败');
    }
    if (mounted) setState(() => _isScanning = false);
  }

  /// 发送帧 (根据当前通道自动选择)
  Future<bool> _sendFrame(Frame frame) async {
    if (_activeTransport == TransportType.http) {
      return ref.read(httpTransportProvider).sendFrame(frame);
    }
    if (_activeTransport == TransportType.mqtt) {
      return ref.read(mqttTransportProvider).sendFrame(frame);
    }
    // 默认 BLE
    return ref.read(bleServiceProvider).sendFrame(frame);
  }

  /// 打开设置页
  Future<void> _openSettings() async {
    final result = await Navigator.push<Map<String, dynamic>>(
      context,
      MaterialPageRoute(
        builder: (_) => SettingsPage(
          bleService: ref.read(bleServiceProvider),
        ),
      ),
    );
    if (result == null) return;

    final type = result['type'] as TransportType;
    if (type == TransportType.http) {
      await _connectHttp(result['ip'] as String, result['port'] as int);
    } else if (type == TransportType.ble) {
      await _scanAndConnectBle();
    } else if (type == TransportType.mqtt) {
      await _connectMqtt(result);
    }
  }

  @override
  Widget build(BuildContext context) {
    final nodes = ref.watch(nodesProvider);
    final securityState = ref.watch(securityStateProvider);
    final securityOnline = nodes.values.any((n) => n.type == NodeType.security) ||
        securityState != null;
    final securityAlert = securityState?.alarmActive ?? false;
    final securitySubtitle = _securitySubtitle(securityState, securityOnline);

    return Scaffold(
      appBar: AppBar(
        title: const Text(
          'SmartEdge 智能家居',
          style: TextStyle(fontWeight: FontWeight.w600),
        ),
        actions: [
          // 连接状态
          Padding(
            padding: const EdgeInsets.only(right: 8),
            child: Row(
              children: [
                Container(
                  width: 8,
                  height: 8,
                  decoration: BoxDecoration(
                    shape: BoxShape.circle,
                    color: _connectionStatus.contains('已连接')
                        ? Colors.green
                        : _connectionStatus.contains('连接')
                        ? Colors.orange
                        : Colors.red,
                  ),
                ),
                const SizedBox(width: 4),
                Text(
                  _connectionStatus,
                  style: const TextStyle(fontSize: 11, color: Colors.grey),
                ),
              ],
            ),
          ),
          // 设置按钮
          IconButton(
            icon: const Icon(Icons.settings),
            onPressed: _openSettings,
          ),
        ],
      ),
      body: SafeArea(
        child: Column(
          children: [
            // 快速连接栏
            if (!_connectionStatus.contains('已连接'))
              Padding(
                padding: const EdgeInsets.all(12),
                child: Row(
                  children: [
                    // BLE 快速连接
                    Expanded(
                      child: SizedBox(
                        height: 48,
                        child: FilledButton.icon(
                          onPressed: _isScanning ? null : _scanAndConnectBle,
                          icon: _isScanning
                              ? const SizedBox(
                                  width: 18,
                                  height: 18,
                                  child: CircularProgressIndicator(
                                    strokeWidth: 2,
                                  ),
                                )
                              : const Icon(Icons.bluetooth, size: 18),
                          label: Text(_isScanning ? '...' : 'BLE'),
                        ),
                      ),
                    ),
                    const SizedBox(width: 8),
                    // HTTP 快速连接 (默认IP)
                    Expanded(
                      child: SizedBox(
                        height: 48,
                        child: OutlinedButton.icon(
                          onPressed: _isScanning
                              ? null
                              : () => _connectHttp('192.168.4.1', 80),
                          icon: const Icon(Icons.wifi, size: 18),
                          label: const Text('LAN'),
                        ),
                      ),
                    ),
                    const SizedBox(width: 8),
                    // 设置
                    SizedBox(
                      height: 48,
                      child: OutlinedButton(
                        onPressed: _openSettings,
                        child: const Icon(Icons.tune, size: 18),
                      ),
                    ),
                  ],
                ),
              ),

            // 在线节点
            if (_connectionStatus.contains('已连接'))
              Padding(
                padding: const EdgeInsets.symmetric(
                  horizontal: 16,
                  vertical: 4,
                ),
                child: Row(
                  children: [
                    const Icon(Icons.device_hub, size: 14, color: Colors.grey),
                    const SizedBox(width: 4),
                    Text(
                      '节点: ${nodes.length}',
                      style: const TextStyle(fontSize: 12, color: Colors.grey),
                    ),
                    const Spacer(),
                    Text(
                      _activeTransport?.shortName ?? '',
                      style: TextStyle(
                        fontSize: 11,
                        color: Theme.of(context).colorScheme.primary,
                      ),
                    ),
                  ],
                ),
              ),

            // 模块网格
            Expanded(
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 12),
                child: GridView.count(
                  crossAxisCount: 2,
                  mainAxisSpacing: 10,
                  crossAxisSpacing: 10,
                  childAspectRatio: 1.1,
                  children: [
                    _ModuleCard(
                      icon: Icons.lightbulb,
                      label: '照明',
                      color: const Color(0xFFFFD60A),
                      onTap: () => _navigate(const LightingPage()),
                    ),
                    _ModuleCard(
                      icon: Icons.eco,
                      label: '环境',
                      color: const Color(0xFF30D158),
                      onTap: () => _navigate(const EnvironmentPage()),
                    ),
                    _ModuleCard(
                      icon: Icons.tv,
                      label: '家电',
                      color: const Color(0xFF5E5CE6),
                      onTap: () => _navigate(const AppliancePage()),
                    ),
                    _ModuleCard(
                      icon: Icons.memory,
                      label: '网关',
                      color: const Color(0xFF64D2FF),
                      onTap: () => _navigate(const GatewayPeripheralsPage()),
                    ),
                    _ModuleCard(
                      icon: Icons.security,
                      label: '安防',
                      subtitle: securitySubtitle,
                      color: const Color(0xFFFF453A),
                      highlighted: securityOnline,
                      alert: securityAlert,
                      onTap: () {
                        _sendFrame(FrameBuilder.sensorRead(FrameConstants.groupSecurity));
                      },
                    ),
                  ],
                ),
              ),
            ),

            // 场景
            if (_connectionStatus.contains('已连接'))
              Padding(
                padding: const EdgeInsets.all(12),
                child: Row(
                  children: [
                    _SceneButton(
                      label: '回家',
                      sceneId: SceneId.homeMode,
                      send: _sendFrame,
                    ),
                    const SizedBox(width: 6),
                    _SceneButton(
                      label: '离家',
                      sceneId: SceneId.awayMode,
                      send: _sendFrame,
                    ),
                    const SizedBox(width: 6),
                    _SceneButton(
                      label: '睡眠',
                      sceneId: SceneId.sleepMode,
                      send: _sendFrame,
                    ),
                    const SizedBox(width: 6),
                    _SceneButton(
                      label: '观影',
                      sceneId: SceneId.movieMode,
                      send: _sendFrame,
                    ),
                  ],
                ),
              ),
          ],
        ),
      ),
    );
  }

  void _navigate(Widget page) {
    Navigator.push(context, MaterialPageRoute(builder: (_) => page));
  }

  String _securitySubtitle(SecurityState? state, bool online) {
    if (!online || state == null) return '节点离线';
    if (state.alarmActive) {
      final reasons = <String>[];
      if (state.doorOpen) reasons.add('门开');
      if (state.smokeAlarm) reasons.add('烟雾');
      if (state.waterAlarm) reasons.add('水浸');
      if (state.buttonAlarm) reasons.add('按钮');
      return reasons.isEmpty ? '报警中' : '报警: ${reasons.join('/')}';
    }
    return '${state.armed ? '已布防' : '未布防'} · 门${state.doorOpen ? '开' : '关'} · 正常';
  }
}

class _ModuleCard extends StatelessWidget {
  final IconData icon;
  final String label;
  final String? subtitle;
  final Color color;
  final VoidCallback onTap;
  final bool highlighted;
  final bool alert;
  const _ModuleCard({
    required this.icon,
    required this.label,
    this.subtitle,
    required this.color,
    required this.onTap,
    this.highlighted = false,
    this.alert = false,
  });

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      onTap: onTap,
      child: Container(
        decoration: BoxDecoration(
          color: color.withValues(alpha: 0.12),
          borderRadius: BorderRadius.circular(16),
          border: Border.all(
            color: color.withValues(alpha: highlighted || alert ? 0.85 : 0.25),
            width: highlighted || alert ? 2 : 1,
          ),
        ),
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            Icon(icon, size: 44, color: color),
            const SizedBox(height: 8),
            Text(
              label,
              style: TextStyle(
                color: color,
                fontSize: 15,
                fontWeight: FontWeight.w600,
              ),
            ),
            if (subtitle != null) ...[
              const SizedBox(height: 4),
              Padding(
                padding: const EdgeInsets.symmetric(horizontal: 8),
                child: Text(
                  subtitle!,
                  textAlign: TextAlign.center,
                  maxLines: 2,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: alert ? Colors.redAccent : Colors.grey,
                    fontSize: 11,
                    fontWeight: alert ? FontWeight.w600 : FontWeight.w400,
                  ),
                ),
              ),
            ],
          ],
        ),
      ),
    );
  }
}

class _SceneButton extends StatelessWidget {
  final String label;
  final SceneId sceneId;
  final Future<bool> Function(Frame) send;
  const _SceneButton({
    required this.label,
    required this.sceneId,
    required this.send,
  });

  @override
  Widget build(BuildContext context) {
    return Expanded(
      child: OutlinedButton(
        onPressed: () => send(FrameBuilder.sceneExec(sceneId.value)),
        style: OutlinedButton.styleFrom(
          padding: const EdgeInsets.symmetric(vertical: 10),
          shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(8)),
        ),
        child: Text(label, style: const TextStyle(fontSize: 12)),
      ),
    );
  }
}
