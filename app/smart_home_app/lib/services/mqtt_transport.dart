import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:mqtt_client/mqtt_client.dart';
import 'package:mqtt_client/mqtt_server_client.dart';

import '../models/frame.dart';
import 'transport.dart';

class MqttTransport implements TransportService {
  static const String defaultReportTopic = 'gateway/ws63/report';
  static const String defaultCommandTopic = 'gateway/ws63/cmd/app';

  MqttServerClient? _client;
  StreamSubscription<List<MqttReceivedMessage<MqttMessage?>>>? _updatesSub;
  final _stateController = StreamController<TransportState>.broadcast();
  final _frameController = StreamController<Frame>.broadcast();
  TransportState _state = TransportState.disconnected;
  String _commandTopic = defaultCommandTopic;
  bool _disconnecting = false;

  @override
  TransportType get type => TransportType.mqtt;

  @override
  Stream<TransportState> get stateStream => _stateController.stream;

  @override
  Stream<Frame> get frameStream => _frameController.stream;

  @override
  TransportState get state => _state;

  @override
  bool get isConnected =>
      _client?.connectionStatus?.state == MqttConnectionState.connected;

  @override
  Future<bool> connect(Map<String, dynamic> params) async {
    final broker = (params['broker'] as String? ?? '').trim();
    if (broker.isEmpty) {
      _setState(TransportState.error);
      return false;
    }

    await disconnect();
    _setState(TransportState.connecting);

    final endpoint = _parseEndpoint(broker);
    final reportTopic = _topicOrDefault(
      params['reportTopic'] as String?,
      defaultReportTopic,
    );
    _commandTopic = _publishTopicOrDefault(
      params['commandTopic'] as String?,
      defaultCommandTopic,
    );
    final username = _emptyToNull(params['username'] as String?);
    final password = _emptyToNull(params['password'] as String?);
    final clientId = _clientId(params['clientId'] as String?);

    final client = MqttServerClient.withPort(
      endpoint.host,
      clientId,
      endpoint.port,
    );
    client.logging(on: false);
    client.setProtocolV311();
    client.keepAlivePeriod = 30;
    client.connectTimeoutPeriod = 5000;
    client.useWebSocket = endpoint.websocket;
    client.secure = endpoint.secure;
    client.onDisconnected = _handleDisconnected;
    client.onConnected = () => _setState(TransportState.connected);

    client.connectionMessage = MqttConnectMessage()
        .withClientIdentifier(clientId)
        .startClean()
        .withWillQos(MqttQos.atLeastOnce);

    try {
      _client = client;
      final status = await client.connect(username, password);
      if (status?.state != MqttConnectionState.connected) {
        client.disconnect();
        _setState(TransportState.error);
        return false;
      }

      _updatesSub = client.updates?.listen(_handleUpdates);
      client.subscribe(reportTopic, MqttQos.atLeastOnce);
      _setState(TransportState.connected);
      await sendFrame(FrameBuilder.heartbeatQuery());
      return true;
    } catch (_) {
      client.disconnect();
      _setState(TransportState.error);
      return false;
    }
  }

  @override
  Future<void> disconnect() async {
    _disconnecting = true;
    await _updatesSub?.cancel();
    _updatesSub = null;
    _client?.disconnect();
    _client = null;
    _disconnecting = false;
    _setState(TransportState.disconnected);
  }

  @override
  Future<bool> sendFrame(Frame frame) async {
    if (!isConnected) return false;

    final payload = _jsonForFrame(frame);
    if (payload == null) return false;

    final builder = MqttClientPayloadBuilder();
    builder.addString(payload);
    final bytes = builder.payload;
    if (bytes == null) return false;

    try {
      _client!.publishMessage(_commandTopic, MqttQos.atLeastOnce, bytes);
      return true;
    } catch (_) {
      _setState(TransportState.error);
      return false;
    }
  }

  void _handleUpdates(List<MqttReceivedMessage<MqttMessage?>> events) {
    for (final event in events) {
      final message = event.payload;
      if (message is! MqttPublishMessage) continue;
      final payload = MqttPublishPayload.bytesToStringAsString(
        message.payload.message,
      );
      _handlePayload(payload);
    }
  }

  void _handlePayload(String payload) {
    try {
      final decoded = jsonDecode(payload);
      final props = _extractProperties(decoded);
      if (props != null) {
        _emitVirtualFrames(props);
      }
    } catch (_) {
      // Ignore non-JSON command responses or broker noise.
    }
  }

  Map<String, dynamic>? _extractProperties(Object? decoded) {
    if (decoded is! Map) return null;
    final map = _stringMap(decoded);

    final properties = map['properties'];
    if (properties is Map) return _stringMap(properties);

    final services = map['services'];
    if (services is List) {
      for (final service in services) {
        if (service is! Map) continue;
        final serviceProps = service['properties'];
        if (serviceProps is Map) return _stringMap(serviceProps);
      }
    }

    return map;
  }

  void _emitVirtualFrames(Map<String, dynamic> p) {
    final env = Uint8List(10);
    _putU16Be(env, 0, _int(p['env_temp_tenths'], fallback: _tempTenths(p)));
    _putU16Be(env, 2, _int(p['env_hum_tenths'], fallback: _humTenths(p)));
    _putU16Be(env, 4, _int(p['env_light_lux'] ?? p['lux']));
    _putU16Be(env, 6, 0);
    _putU16Be(env, 8, 0);
    _frameController.add(
      Frame(
        srcAddr: 0x02,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.sensorReadReply.value,
        data: env,
      ),
    );

    final pm = Uint8List(4);
    _putU16Le(pm, 0, _int(p['pm25_ugm3'] ?? p['pm25']));
    _putU16Le(pm, 2, 0);
    _frameController.add(
      Frame(
        srcAddr: 0x02,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.pm25Report.value,
        data: pm,
      ),
    );

    final uv = Uint8List(3);
    uv[0] = _int(p['uv_index'] ?? p['uv']).clamp(0, 255);
    _putU16Be(uv, 1, _int(p['uv_mv']));
    _frameController.add(
      Frame(
        srcAddr: 0x02,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.uvReport.value,
        data: uv,
      ),
    );

    final pressure = Uint8List(4);
    _putI32Be(pressure, 0, _int(p['pressure_pa'] ?? p['pressure']));
    _frameController.add(
      Frame(
        srcAddr: 0x02,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.pressureReport.value,
        data: pressure,
      ),
    );

    _frameController.add(
      Frame(
        srcAddr: 0x03,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.relayStateReport.value,
        data: Uint8List.fromList([
          _int(p['appliance_relay_mask'] ?? p['relay_mask']).clamp(0, 255),
          _int(p['appliance_last_local_key'] ?? p['last_key']).clamp(0, 255),
          _int(p['appliance_ir_code_len'] ?? p['ir_len']).clamp(0, 255),
          _int(p['appliance_ir_slot_mask'] ?? p['ir_slot_mask']).clamp(0, 255),
        ]),
      ),
    );

    if (_boolInt(p['security_online']) != 0) {
      _frameController.add(
        Frame(
          srcAddr: _int(p['security_node_addr'], fallback: 4).clamp(1, 15).toInt(),
          destAddr: FrameConstants.gatewayAddr,
          cmd: UpCmd.securityStateReport.value,
          data: Uint8List.fromList([
            _boolInt(p['security_door_open']),
            _boolInt(p['security_water_alarm']),
            _boolInt(p['security_smoke_alarm']),
            _boolInt(p['security_button_alarm']),
            _boolInt(p['security_armed']),
            _boolInt(p['security_alarm_active']),
          ]),
        ),
      );
    } else {
      _frameController.add(
        Frame(
          srcAddr: FrameConstants.gatewayAddr,
          destAddr: FrameConstants.gatewayAddr,
          cmd: MaintCmd.nodeOffline.value,
          data: Uint8List.fromList([FrameConstants.nodeAddrMin + 3]),
        ),
      );
    }

    _frameController.add(
      Frame(
        srcAddr: 0x01,
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.lightStateReport.value,
        data: Uint8List.fromList([
          _boolInt(p['light_on']),
          _int(p['light_brightness'] ?? p['brightness']).clamp(0, 100),
          _int(
            p['light_cct'] ?? p['light_cct_percent'] ?? p['cct'],
          ).clamp(0, 100),
          _boolInt(p['light_rgb_on'] ?? p['rgb_on']),
          _int(p['light_rgb_brightness'] ?? p['rgb_brightness']).clamp(0, 100),
          _int(p['light_rgb_r'] ?? p['rgb_r']).clamp(0, 255),
          _int(p['light_rgb_g'] ?? p['rgb_g']).clamp(0, 255),
          _int(p['light_rgb_b'] ?? p['rgb_b']).clamp(0, 255),
          _int(p['light_rgb_effect'] ?? p['rgb_effect']).clamp(0, 255),
        ]),
      ),
    );
  }

  String? _jsonForFrame(Frame frame) {
    if (frame.cmd == DownCmd.lightOn.value) {
      return jsonEncode({'light': 1, 'on': 1});
    }
    if (frame.cmd == DownCmd.lightOff.value) {
      return jsonEncode({'light': 1, 'on': 0});
    }
    if (frame.cmd == DownCmd.lightBright.value) {
      final val = frame.data.isNotEmpty ? frame.data[0] : 80;
      return jsonEncode({'light': 1, 'brightness': val});
    }
    if (frame.cmd == DownCmd.lightCct.value) {
      final val = frame.data.isNotEmpty ? frame.data[0] : 50;
      return jsonEncode({'light': 1, 'cct': val});
    }
    if (frame.cmd == DownCmd.relayCtrl.value) {
      final ch = frame.data.isNotEmpty ? frame.data[0] : 1;
      final on = frame.data.length > 1 ? frame.data[1] : 0;
      return jsonEncode({'relay': ch, 'on': on});
    }
    if (frame.cmd == DownCmd.irSend.value) {
      final marker = frame.data.isNotEmpty ? frame.data[0] : 0;
      final slot = frame.data.length > 1 ? frame.data[1] : 0;
      if (marker == IrConfig.sendLearnedMarker) {
        return jsonEncode({'ir': 1, 'send': 1, 'slot': slot + 1});
      }
    }
    if (frame.cmd == MaintCmd.paramConfig.value) {
      final mode = frame.data.isNotEmpty ? frame.data[0] : 0;
      final slot = frame.data.length > 1 ? frame.data[1] : 0;
      if (mode == IrConfig.learnMode) {
        return jsonEncode({'ir': 1, 'learn': 1, 'slot': slot + 1});
      }
    }
    if (frame.cmd == DownCmd.ws2812Ctrl.value) {
      final on = frame.data.isNotEmpty ? frame.data[0] : 1;
      final brightness = frame.data.length > 1 ? frame.data[1] : 80;
      final r = frame.data.length > 2 ? frame.data[2] : 255;
      final g = frame.data.length > 3 ? frame.data[3] : 180;
      final b = frame.data.length > 4 ? frame.data[4] : 80;
      final effect = frame.data.length > 5 ? frame.data[5] : 0;
      return jsonEncode({
        'ws2812': 1,
        'r': r,
        'g': g,
        'b': b,
        'on': on,
        'effect': effect,
        'brightness': brightness,
      });
    }
    if (frame.cmd == DownCmd.sensorRead.value ||
        frame.cmd == MaintCmd.heartbeatQuery.value) {
      return jsonEncode({'query': 1});
    }
    if (frame.cmd == DownCmd.sceneExec.value) {
      final id = frame.data.isNotEmpty ? frame.data[0] : 0;
      return jsonEncode({'scene': id});
    }
    return null;
  }

  void _handleDisconnected() {
    if (_disconnecting) return;
    _setState(TransportState.error);
  }

  void _setState(TransportState s) {
    _state = s;
    _stateController.add(s);
  }

  void dispose() {
    _updatesSub?.cancel();
    _client?.disconnect();
    _stateController.close();
    _frameController.close();
  }

  static _MqttEndpoint _parseEndpoint(String raw) {
    var value = raw.trim();
    if (!value.contains('://')) {
      value = 'mqtt://$value';
    }
    final uri = Uri.parse(value);
    final scheme = uri.scheme.toLowerCase();
    final host = uri.host.isNotEmpty ? uri.host : raw.trim();
    final secure = scheme == 'ssl' || scheme == 'mqtts' || scheme == 'wss';
    final websocket = scheme == 'ws' || scheme == 'wss';
    final port = uri.hasPort
        ? uri.port
        : websocket
        ? (secure ? 443 : 80)
        : (secure ? 8883 : 1883);
    return _MqttEndpoint(
      host: host,
      port: port,
      secure: secure,
      websocket: websocket,
    );
  }

  static String _clientId(String? value) {
    final v = value?.trim();
    if (v != null && v.isNotEmpty) return v;
    final suffix = DateTime.now().millisecondsSinceEpoch % 100000;
    return 'se_app_$suffix';
  }

  static String _topicOrDefault(String? value, String fallback) {
    final v = value?.trim();
    return (v == null || v.isEmpty) ? fallback : v;
  }

  static String _publishTopicOrDefault(String? value, String fallback) {
    var topic = _topicOrDefault(value, fallback);
    if (topic.endsWith('/#') || topic.endsWith('/+')) {
      topic = '${topic.substring(0, topic.length - 2)}/app';
    } else if (topic.endsWith('#') || topic.endsWith('+')) {
      topic = '${topic.substring(0, topic.length - 1)}app';
    }
    return topic;
  }

  static String? _emptyToNull(String? value) {
    final v = value?.trim();
    return (v == null || v.isEmpty) ? null : v;
  }

  static Map<String, dynamic> _stringMap(Map source) {
    return source.map((key, value) => MapEntry('$key', value));
  }

  static int _int(Object? value, {int fallback = 0}) {
    if (value is int) return value;
    if (value is double) return value.round();
    if (value is String) return int.tryParse(value) ?? fallback;
    return fallback;
  }

  static double _num(Object? value) {
    if (value is num) return value.toDouble();
    if (value is String) return double.tryParse(value) ?? 0;
    return 0;
  }

  static int _boolInt(Object? value) {
    if (value is bool) return value ? 1 : 0;
    return _int(value) != 0 ? 1 : 0;
  }

  static int _tempTenths(Map<String, dynamic> p) {
    return (_num(p['temp'] ?? p['temperature']) * 10).round();
  }

  static int _humTenths(Map<String, dynamic> p) {
    return (_num(p['hum'] ?? p['humidity']) * 10).round();
  }

  static void _putU16Be(Uint8List out, int offset, int value) {
    final v = value.clamp(0, 0xFFFF);
    out[offset] = (v >> 8) & 0xFF;
    out[offset + 1] = v & 0xFF;
  }

  static void _putU16Le(Uint8List out, int offset, int value) {
    final v = value.clamp(0, 0xFFFF);
    out[offset] = v & 0xFF;
    out[offset + 1] = (v >> 8) & 0xFF;
  }

  static void _putI32Be(Uint8List out, int offset, int value) {
    final v = value & 0xFFFFFFFF;
    out[offset] = (v >> 24) & 0xFF;
    out[offset + 1] = (v >> 16) & 0xFF;
    out[offset + 2] = (v >> 8) & 0xFF;
    out[offset + 3] = v & 0xFF;
  }
}

class _MqttEndpoint {
  final String host;
  final int port;
  final bool secure;
  final bool websocket;

  const _MqttEndpoint({
    required this.host,
    required this.port,
    required this.secure,
    required this.websocket,
  });
}
