import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../services/transport.dart';
import 'home_page.dart';

class GatewayPeripheralsPage extends ConsumerStatefulWidget {
  const GatewayPeripheralsPage({super.key});

  @override
  ConsumerState<GatewayPeripheralsPage> createState() => _GatewayPeripheralsPageState();
}

class _GatewayPeripheralsPageState extends ConsumerState<GatewayPeripheralsPage> {
  Map<String, dynamic> _status = {};
  String _lastResult = '等待操作';
  bool _busy = false;

  bool get _httpReady =>
      ref.read(activeTransportProvider) == TransportType.http &&
      ref.read(httpTransportProvider).isConnected;

  @override
  void initState() {
    super.initState();
    Future.microtask(_refreshStatus);
  }

  Future<void> _run(String label, Future<Map<String, dynamic>?> Function() action) async {
    if (!_httpReady) {
      setState(() => _lastResult = '请先在设置里连接网关 HTTP/LAN');
      return;
    }

    setState(() {
      _busy = true;
      _lastResult = '$label...';
    });

    final result = await action();
    if (!mounted) return;
    setState(() {
      _busy = false;
      _lastResult = result == null ? '$label 失败' : '$label OK: ${_brief(result)}';
    });
    await _refreshStatus(silent: true);
  }

  Future<void> _refreshStatus({bool silent = false}) async {
    if (!_httpReady) {
      if (!silent && mounted) {
        setState(() => _lastResult = 'HTTP 未连接，网关本机外设需要 LAN 接口');
      }
      return;
    }

    final result = await ref.read(httpTransportProvider).fetchStatus();
    if (!mounted || result == null) return;
    setState(() => _status = result);
  }

  String _brief(Map<String, dynamic> data) {
    final parts = <String>[];
    for (final key in ['status', 'name', 'ready', 'active', 'present', 'on']) {
      if (data.containsKey(key)) parts.add('$key=${data[key]}');
    }
    return parts.isEmpty ? 'ok' : parts.join(', ');
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('网关外设'),
        actions: [
          IconButton(
            tooltip: '刷新状态',
            onPressed: _busy ? null : _refreshStatus,
            icon: const Icon(Icons.refresh),
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          _connectionTip(),
          const SizedBox(height: 12),
          _statusGrid(),
          const SizedBox(height: 20),
          _sectionTitle('本机外设控制'),
          _actionTile(
            icon: Icons.sd_card,
            color: Colors.blue,
            title: 'SD 卡模块',
            subtitle: '执行一次 SPI CMD0 探测',
            onTap: () => _run('SD 探测', ref.read(httpTransportProvider).probeSd),
          ),
          _actionTile(
            icon: Icons.waving_hand,
            color: Colors.orange,
            title: 'PAJ7620U2 手势',
            subtitle: '读取一次手势寄存器',
            onTap: () => _run('手势读取', ref.read(httpTransportProvider).readGesture),
          ),
          _actionTile(
            icon: Icons.graphic_eq,
            color: Colors.purple,
            title: 'PWM 功放',
            subtitle: 'GPIO1 输出测试音',
            onTap: () => _run(
              'PWM 测试',
              () => ref.read(httpTransportProvider).playAudio(),
            ),
          ),
          _actionTile(
            icon: Icons.notifications_active,
            color: Colors.red,
            title: '蜂鸣器',
            subtitle: 'GPIO0 PWM 蜂鸣测试',
            onTap: () => _run(
              '蜂鸣器',
              () => ref.read(httpTransportProvider).beep(),
            ),
          ),
          const SizedBox(height: 20),
          _sectionTitle('三色灯'),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            children: [
              _colorChip('红', Colors.red, 120, 0, 0),
              _colorChip('绿', Colors.green, 0, 120, 0),
              _colorChip('蓝', Colors.blue, 0, 0, 120),
              _colorChip('暖白', Colors.amber, 90, 65, 24),
              ActionChip(
                avatar: const Icon(Icons.power_settings_new, size: 18),
                label: const Text('关闭'),
                onPressed: _busy
                    ? null
                    : () => _run(
                          '三色灯关闭',
                          () => ref.read(httpTransportProvider).setTricolor(on: false),
                        ),
              ),
            ],
          ),
          const SizedBox(height: 20),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(12),
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  if (_busy)
                    const SizedBox(
                      width: 18,
                      height: 18,
                      child: CircularProgressIndicator(strokeWidth: 2),
                    )
                  else
                    const Icon(Icons.info_outline, size: 18),
                  const SizedBox(width: 10),
                  Expanded(child: Text(_lastResult)),
                ],
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _connectionTip() {
    return DecoratedBox(
      decoration: BoxDecoration(
        color: _httpReady
            ? Colors.green.withValues(alpha: 0.10)
            : Colors.orange.withValues(alpha: 0.10),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(
          color: _httpReady
              ? Colors.green.withValues(alpha: 0.30)
              : Colors.orange.withValues(alpha: 0.30),
        ),
      ),
      child: Padding(
        padding: const EdgeInsets.all(12),
        child: Row(
          children: [
            Icon(_httpReady ? Icons.lan : Icons.warning_amber, size: 18),
            const SizedBox(width: 8),
            Expanded(
              child: Text(
                _httpReady
                    ? '已连接网关 HTTP，可直接控制本机外设'
                    : '本页需要 HTTP/LAN 连接，BLE 模式不会直连这些本机接口',
                style: const TextStyle(fontSize: 12),
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _statusGrid() {
    final items = [
      ('SD', _yesNo(_status['sd_ready'] ?? _status['sd_present'])),
      ('PAJ', _yesNo(_status['gesture_ready'])),
      ('PWM', _yesNo(_status['audio_pwm_ready'])),
      ('蜂鸣器', _yesNo(_status['buzzer_busy'], busyText: '忙')),
      ('三色灯', _yesNo(_status['tricolor_on'] ?? _status['rgb_on'])),
      ('手势', '${_status['gesture_last'] ?? '-'}'),
    ];

    return GridView.count(
      crossAxisCount: 3,
      shrinkWrap: true,
      physics: const NeverScrollableScrollPhysics(),
      childAspectRatio: 1.7,
      mainAxisSpacing: 8,
      crossAxisSpacing: 8,
      children: [
        for (final item in items)
          DecoratedBox(
            decoration: BoxDecoration(
              color: Theme.of(context).colorScheme.surfaceContainerHighest,
              borderRadius: BorderRadius.circular(12),
            ),
            child: Column(
              mainAxisAlignment: MainAxisAlignment.center,
              children: [
                Text(item.$1, style: const TextStyle(fontSize: 11, color: Colors.grey)),
                const SizedBox(height: 4),
                Text(item.$2, style: const TextStyle(fontWeight: FontWeight.w600)),
              ],
            ),
          ),
      ],
    );
  }

  String _yesNo(Object? value, {String busyText = '开'}) {
    if (value is bool) return value ? busyText : '关';
    if (value is num) return value != 0 ? busyText : '关';
    return '-';
  }

  Widget _sectionTitle(String text) {
    return Padding(
      padding: const EdgeInsets.only(bottom: 8),
      child: Text(text, style: const TextStyle(fontSize: 18, fontWeight: FontWeight.w600)),
    );
  }

  Widget _actionTile({
    required IconData icon,
    required Color color,
    required String title,
    required String subtitle,
    required VoidCallback onTap,
  }) {
    return Card(
      child: ListTile(
        leading: CircleAvatar(
          backgroundColor: color.withValues(alpha: 0.14),
          child: Icon(icon, color: color),
        ),
        title: Text(title),
        subtitle: Text(subtitle),
        trailing: const Icon(Icons.chevron_right),
        onTap: _busy ? null : onTap,
      ),
    );
  }

  Widget _colorChip(String label, Color color, int r, int g, int b) {
    return ActionChip(
      avatar: CircleAvatar(backgroundColor: color, radius: 9),
      label: Text(label),
      onPressed: _busy
          ? null
          : () => _run(
                '三色灯$label',
                () => ref.read(httpTransportProvider).setTricolor(
                      on: true,
                      r: r,
                      g: g,
                      b: b,
                    ),
              ),
    );
  }
}
