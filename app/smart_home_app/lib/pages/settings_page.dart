import 'dart:async';

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/frame.dart';
import '../services/ble_service.dart';
import '../services/transport.dart';

class SettingsPage extends ConsumerStatefulWidget {
  final BleService bleService;

  const SettingsPage({
    super.key,
    required this.bleService,
  });

  @override
  ConsumerState<SettingsPage> createState() => _SettingsPageState();
}

class _SettingsPageState extends ConsumerState<SettingsPage> {
  TransportType _selectedType = TransportType.ble;
  StreamSubscription<Frame>? _frameSub;
  StreamSubscription<bool>? _connectionSub;
  Timer? _statusPollTimer;
  bool _bleConnected = false;
  bool _sendingConfig = false;
  String _provisionStatus = '等待 BLE 连接';
  GatewayStatus? _gatewayStatus;
  GatewayConfigAck? _lastAck;

  final _ipController = TextEditingController(text: '192.168.4.1');
  final _portController = TextEditingController(text: '80');
  final _wifiSsidController = TextEditingController();
  final _wifiPskController = TextEditingController();
  final _mqttBrokerController = TextEditingController(text: 'tcp://broker:1883');
  final _mqttReportTopicController = TextEditingController(text: 'gateway/ws63/report');
  final _mqttCommandTopicController = TextEditingController(text: 'gateway/ws63/cmd/#');
  final _mqttClientIdController = TextEditingController(text: 'ws63_gateway');
  final _mqttUsernameController = TextEditingController();
  final _mqttPasswordController = TextEditingController();
  int _qos = 1;

  @override
  void initState() {
    super.initState();
    _bleConnected = widget.bleService.isConnected;
    _frameSub = widget.bleService.frameStream.listen(_handleFrame);
    _connectionSub = widget.bleService.connectionStream.listen((connected) {
      if (!mounted) return;
      setState(() {
        _bleConnected = connected;
        if (connected && _provisionStatus == '等待 BLE 连接') {
          _provisionStatus = 'BLE 已连接，可以配网';
        } else if (!connected) {
          _provisionStatus = 'BLE 已断开';
        }
      });
    });
  }

  @override
  void dispose() {
    _frameSub?.cancel();
    _connectionSub?.cancel();
    _statusPollTimer?.cancel();
    _ipController.dispose();
    _portController.dispose();
    _wifiSsidController.dispose();
    _wifiPskController.dispose();
    _mqttBrokerController.dispose();
    _mqttReportTopicController.dispose();
    _mqttCommandTopicController.dispose();
    _mqttClientIdController.dispose();
    _mqttUsernameController.dispose();
    _mqttPasswordController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('连接与配网')),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          _sectionTitle('控制通道'),
          const SizedBox(height: 12),
          ...TransportType.values.map(_transportTile),
          const SizedBox(height: 20),
          if (_selectedType == TransportType.http) _httpSettings(),
          if (_selectedType == TransportType.mqtt) _mqttConnectSettings(),
          if (_selectedType == TransportType.ble) _bleProvisioning(),
          const SizedBox(height: 20),
          SizedBox(
            width: double.infinity,
            height: 48,
            child: FilledButton.icon(
              onPressed: _connect,
              icon: const Icon(Icons.link),
              label: Text('使用 ${_selectedType.shortName} 控制'),
            ),
          ),
        ],
      ),
    );
  }

  Widget _sectionTitle(String text) {
    return Text(
      text,
      style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w700),
    );
  }

  Widget _transportTile(TransportType type) {
    final selected = _selectedType == type;
    return Card(
      color: selected ? Theme.of(context).colorScheme.primaryContainer : null,
      child: InkWell(
        borderRadius: BorderRadius.circular(12),
        onTap: () => setState(() => _selectedType = type),
        child: ListTile(
          leading: Icon(
            selected ? Icons.radio_button_checked : Icons.radio_button_unchecked,
            color: selected ? Theme.of(context).colorScheme.primary : null,
          ),
          title: Text(
            type.displayName,
            style: TextStyle(fontWeight: selected ? FontWeight.w700 : null),
          ),
          subtitle: Text(_transportDesc(type)),
          trailing: Icon(
            _transportIcon(type),
            color: selected ? Theme.of(context).colorScheme.primary : null,
          ),
        ),
      ),
    );
  }

  Widget _httpSettings() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        _sectionTitle('局域网 HTTP'),
        const SizedBox(height: 8),
        _textField(_ipController, '网关 IP 地址', Icons.wifi, hint: '192.168.4.1'),
        const SizedBox(height: 8),
        _textField(_portController, '端口', Icons.numbers, hint: '80', keyboardType: TextInputType.number),
      ],
    );
  }

  Widget _mqttConnectSettings() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        _sectionTitle('App 直连 MQTT'),
        const SizedBox(height: 8),
        _textField(_mqttBrokerController, 'MQTT Broker', Icons.cloud, hint: 'tcp://broker:1883'),
        const SizedBox(height: 8),
        _textField(_mqttReportTopicController, '上报 Topic', Icons.topic),
        const SizedBox(height: 8),
        _textField(_mqttCommandTopicController, '命令 Topic', Icons.send),
        const SizedBox(height: 8),
        _textField(_mqttClientIdController, 'Client ID', Icons.badge),
        const SizedBox(height: 8),
        _textField(_mqttUsernameController, '用户名', Icons.person),
        const SizedBox(height: 8),
        _textField(_mqttPasswordController, '密码', Icons.lock, obscureText: true),
      ],
    );
  }

  Widget _bleProvisioning() {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        _sectionTitle('手机 BLE 配网'),
        const SizedBox(height: 8),
        _statusCard(),
        const SizedBox(height: 12),
        Row(
          children: [
            Expanded(
              child: OutlinedButton.icon(
                onPressed: _sendingConfig ? null : _ensureBleConnected,
                icon: const Icon(Icons.bluetooth_searching),
                label: const Text('连接网关'),
              ),
            ),
            const SizedBox(width: 8),
            Expanded(
              child: OutlinedButton.icon(
                onPressed: _bleConnected ? _queryGatewayStatus : null,
                icon: const Icon(Icons.info_outline),
                label: const Text('查询状态'),
              ),
            ),
          ],
        ),
        const SizedBox(height: 12),
        _configCard(
          title: 'WiFi 配网',
          icon: Icons.router,
          description: '只写入 SSID 和密码，网关会先连接 WiFi，不要求 MQTT 参数。',
          children: [
            _textField(_wifiSsidController, 'WiFi SSID', Icons.router),
            const SizedBox(height: 8),
            _textField(_wifiPskController, 'WiFi 密码', Icons.password, obscureText: true),
            const SizedBox(height: 12),
            SizedBox(
              width: double.infinity,
              height: 46,
              child: FilledButton.icon(
                onPressed: (_bleConnected && !_sendingConfig) ? _sendWifiConfig : null,
                icon: _sendingConfig
                    ? const SizedBox(
                        width: 18,
                        height: 18,
                        child: CircularProgressIndicator(strokeWidth: 2),
                      )
                    : const Icon(Icons.wifi),
                label: Text(_sendingConfig ? '正在发送...' : '发送 WiFi 配置'),
              ),
            ),
          ],
        ),
        const SizedBox(height: 12),
        _configCard(
          title: 'MQTT 服务器',
          icon: Icons.cloud,
          description: '单独写入 Broker、Client ID、Topic 等参数，会保留已保存的 WiFi 配置。',
          children: [
            _textField(_mqttBrokerController, 'MQTT Broker', Icons.cloud, hint: 'tcp://broker:1883'),
            const SizedBox(height: 8),
            _textField(_mqttClientIdController, 'Client ID', Icons.badge),
            const SizedBox(height: 8),
            _textField(_mqttUsernameController, 'MQTT 用户名', Icons.person),
            const SizedBox(height: 8),
            _textField(_mqttPasswordController, 'MQTT 密码', Icons.lock, obscureText: true),
            const SizedBox(height: 8),
            _textField(_mqttReportTopicController, '上报 Topic', Icons.topic),
            const SizedBox(height: 8),
            _textField(_mqttCommandTopicController, '命令 Topic', Icons.send),
            const SizedBox(height: 8),
            DropdownButtonFormField<int>(
              initialValue: _qos,
              decoration: const InputDecoration(
                labelText: 'MQTT QoS',
                border: OutlineInputBorder(),
                prefixIcon: Icon(Icons.speed),
              ),
              items: const [
                DropdownMenuItem(value: 0, child: Text('QoS 0')),
                DropdownMenuItem(value: 1, child: Text('QoS 1')),
                DropdownMenuItem(value: 2, child: Text('QoS 2')),
              ],
              onChanged: (value) => setState(() => _qos = value ?? 1),
            ),
            const SizedBox(height: 12),
            SizedBox(
              width: double.infinity,
              height: 46,
              child: FilledButton.icon(
                onPressed: (_bleConnected && !_sendingConfig) ? _sendMqttConfig : null,
                icon: _sendingConfig
                    ? const SizedBox(
                        width: 18,
                        height: 18,
                        child: CircularProgressIndicator(strokeWidth: 2),
                      )
                    : const Icon(Icons.cloud_upload),
                label: Text(_sendingConfig ? '正在发送...' : '发送 MQTT 配置'),
              ),
            ),
          ],
        ),
      ],
    );
  }

  Widget _configCard({
    required String title,
    required IconData icon,
    required String description,
    required List<Widget> children,
  }) {
    return Card(
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(icon, size: 20),
                const SizedBox(width: 8),
                Text(title, style: const TextStyle(fontSize: 15, fontWeight: FontWeight.w700)),
              ],
            ),
            const SizedBox(height: 6),
            Text(description, style: Theme.of(context).textTheme.bodySmall),
            const SizedBox(height: 12),
            ...children,
          ],
        ),
      ),
    );
  }

  Widget _statusCard() {
    final status = _gatewayStatus;
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: Theme.of(context).colorScheme.surfaceContainerHighest,
        borderRadius: BorderRadius.circular(12),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(_bleConnected ? Icons.bluetooth_connected : Icons.bluetooth_disabled, size: 18),
              const SizedBox(width: 8),
              Expanded(child: Text(_provisionStatus)),
            ],
          ),
          if (_lastAck != null) ...[
            const SizedBox(height: 8),
            Text('ACK: ${_lastAck!.statusText}，分片 ${_lastAck!.seq + 1}，应用=${_lastAck!.applied ? "是" : "否"}'),
          ],
          if (status != null) ...[
            const Divider(height: 18),
            _statusLine('已配置', status.configured),
            _statusLine('WiFi 在线', status.wifiOnline),
            _statusLine('MQTT 在线', status.mqttOnline),
            _statusLine('BLE 在线', status.bleConnected),
            _statusLine('手势模式', status.gestureAutoEnabled),
            Text('QoS: ${status.qos}'),
            if (status.wifiSsid.isNotEmpty) Text('SSID: ${status.wifiSsid}'),
            if (status.wifiIp.isNotEmpty) Text('IP: ${status.wifiIp}'),
            if (status.mqttBroker.isNotEmpty) Text('Broker: ${status.mqttBroker}'),
            if (status.mqttClientId.isNotEmpty) Text('Client ID: ${status.mqttClientId}'),
          ],
        ],
      ),
    );
  }

  Widget _statusLine(String label, bool on) {
    return Row(
      children: [
        Icon(on ? Icons.check_circle : Icons.cancel, size: 16, color: on ? Colors.green : Colors.grey),
        const SizedBox(width: 6),
        Text('$label: ${on ? "是" : "否"}'),
      ],
    );
  }

  Widget _textField(
    TextEditingController controller,
    String label,
    IconData icon, {
    String? hint,
    bool obscureText = false,
    TextInputType? keyboardType,
  }) {
    return TextField(
      controller: controller,
      obscureText: obscureText,
      keyboardType: keyboardType,
      decoration: InputDecoration(
        labelText: label,
        hintText: hint,
        border: const OutlineInputBorder(),
        prefixIcon: Icon(icon),
      ),
    );
  }

  String _transportDesc(TransportType type) {
    switch (type) {
      case TransportType.ble:
        return '近距离直连，支持手机给网关写入 WiFi/MQTT 配置';
      case TransportType.mqtt:
        return 'App 直接连接云端或局域网 Broker';
      case TransportType.http:
        return '同一 WiFi 下访问网关内置 HTTP API';
    }
  }

  IconData _transportIcon(TransportType type) {
    switch (type) {
      case TransportType.ble:
        return Icons.bluetooth;
      case TransportType.mqtt:
        return Icons.cloud;
      case TransportType.http:
        return Icons.wifi;
    }
  }

  void _handleFrame(Frame frame) {
    if (!mounted) return;

    if (frame.cmd == GatewayCmd.gatewayConfigAck.value) {
      final ack = GatewayConfigAck.parse(frame.data);
      if (ack == null) return;
      setState(() {
        _lastAck = ack;
        _provisionStatus = ack.applied ? '配置已保存，网关正在连接 WiFi/MQTT' : '收到分片 ${ack.seq + 1}: ${ack.statusText}';
      });
      if (ack.applied) {
        _startGatewayStatusPolling();
      }
    } else if (frame.cmd == GatewayCmd.gatewayStatusReply.value) {
      final status = GatewayStatus.parse(frame.data);
      if (status == null) return;
      setState(() {
        _gatewayStatus = status;
        if (status.wifiOnline && (status.mqttOnline || status.mqttBroker.isEmpty)) {
          _provisionStatus = '网关已联网${status.wifiIp.isNotEmpty ? "，IP ${status.wifiIp}" : ""}';
          _statusPollTimer?.cancel();
          _statusPollTimer = null;
        } else {
          _provisionStatus = '网关状态已更新，正在等待联网结果';
        }
      });
    }
  }

  void _startGatewayStatusPolling() {
    var remaining = 10;
    _statusPollTimer?.cancel();
    unawaited(_queryGatewayStatus(silent: true));
    _statusPollTimer = Timer.periodic(const Duration(seconds: 2), (timer) {
      if (!mounted || !_bleConnected || remaining-- <= 0) {
        timer.cancel();
        if (_statusPollTimer == timer) {
          _statusPollTimer = null;
        }
        return;
      }
      unawaited(_queryGatewayStatus(silent: true));
    });
  }

  Future<void> _ensureBleConnected() async {
    setState(() => _provisionStatus = '正在扫描 SmartEdge 网关...');
    final device = await widget.bleService.scanForGateway();
    if (device == null) {
      setState(() => _provisionStatus = '未找到 SmartEdge 网关');
      return;
    }
    final ok = await widget.bleService.connect(device);
    if (!mounted) return;
    if (ok) {
      await widget.bleService.requestMtu();
      setState(() {
        _bleConnected = true;
        _provisionStatus = 'BLE 已连接，可以发送配置';
      });
    } else {
      setState(() => _provisionStatus = 'BLE 连接失败');
    }
  }

  Future<void> _queryGatewayStatus({bool silent = false}) async {
    final ok = await widget.bleService.sendFrame(FrameBuilder.gatewayStatusQuery());
    if (!mounted) return;
    if (silent) return;
    setState(() {
      _provisionStatus = ok ? '已发送状态查询' : '状态查询发送失败';
    });
  }

  Future<void> _sendWifiConfig() async {
    final ssid = _wifiSsidController.text.trim();
    if (ssid.isEmpty) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(content: Text('WiFi SSID 不能为空')),
      );
      return;
    }

    await _sendGatewayConfig(
      GatewayProvisioningConfig(
        wifiSsid: ssid,
        wifiPsk: _wifiPskController.text,
      ),
      'WiFi',
    );
  }

  Future<void> _sendMqttConfig() async {
    final broker = _mqttBrokerController.text.trim();
    final clientId = _mqttClientIdController.text.trim();
    if (broker.isEmpty || clientId.isEmpty) {
      ScaffoldMessenger.of(context).showSnackBar(
        const SnackBar(content: Text('MQTT Broker、Client ID 不能为空')),
      );
      return;
    }

    await _sendGatewayConfig(
      GatewayProvisioningConfig(
        mqttBroker: broker,
        mqttClientId: clientId,
        mqttUsername: _mqttUsernameController.text,
        mqttPassword: _mqttPasswordController.text,
        reportTopic: _mqttReportTopicController.text,
        commandTopic: _mqttCommandTopicController.text,
        qos: _qos,
      ),
      'MQTT',
    );
  }

  Future<void> _sendGatewayConfig(GatewayProvisioningConfig config, String label) async {
    setState(() {
      _sendingConfig = true;
      _lastAck = null;
      _provisionStatus = '正在编码 $label 配置...';
    });

    try {
      final frames = FrameBuilder.gatewayConfigFragments(config);
      for (var i = 0; i < frames.length; i++) {
        final ok = await widget.bleService.sendFrame(frames[i]);
        if (!ok) {
          throw StateError('第 ${i + 1} 片发送失败');
        }
        if (!mounted) return;
        setState(() => _provisionStatus = '已发送 $label 分片 ${i + 1}/${frames.length}');
        await Future<void>.delayed(const Duration(milliseconds: 150));
      }
      if (mounted) {
        setState(() => _provisionStatus = '$label 配置分片已全部发送，等待网关 ACK');
      }
    } catch (e) {
      if (mounted) {
        setState(() => _provisionStatus = '$label 配置失败: $e');
      }
    } finally {
      if (mounted) {
        setState(() => _sendingConfig = false);
      }
    }
  }

  void _connect() {
    Navigator.pop(context, <String, dynamic>{
      'type': _selectedType,
      'ip': _ipController.text.trim().isEmpty ? '192.168.4.1' : _ipController.text.trim(),
      'port': int.tryParse(_portController.text.trim()) ?? 80,
      'broker': _mqttBrokerController.text.trim(),
      'reportTopic': _mqttReportTopicController.text.trim(),
      'commandTopic': _mqttCommandTopicController.text.trim(),
      'clientId': _mqttClientIdController.text.trim(),
      'username': _mqttUsernameController.text.trim(),
      'password': _mqttPasswordController.text.trim(),
    });
  }
}
