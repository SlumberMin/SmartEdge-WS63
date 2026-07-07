import 'dart:async';
import 'dart:convert';
import 'dart:typed_data';

import 'package:http/http.dart' as http;

import '../models/frame.dart';
import 'transport.dart';

class HttpTransport implements TransportService {
  String _baseUrl = '';
  final _stateController = StreamController<TransportState>.broadcast();
  final _frameController = StreamController<Frame>.broadcast();
  TransportState _state = TransportState.disconnected;
  Timer? _pollTimer;

  @override
  TransportType get type => TransportType.http;

  @override
  Stream<TransportState> get stateStream => _stateController.stream;

  @override
  Stream<Frame> get frameStream => _frameController.stream;

  @override
  TransportState get state => _state;

  @override
  bool get isConnected => _state == TransportState.connected;

  @override
  Future<bool> connect(Map<String, dynamic> params) async {
    final ip = params['ip'] as String? ?? '192.168.4.1';
    final port = params['port'] as int? ?? 80;
    _baseUrl = 'http://$ip:$port';
    _setState(TransportState.connecting);

    try {
      final resp = await http
          .get(Uri.parse('$_baseUrl/api/status'))
          .timeout(const Duration(seconds: 5));
      if (resp.statusCode == 200) {
        _setState(TransportState.connected);
        _startPolling();
        await _pollStatus();
        return true;
      }
    } catch (_) {
      // Fall through to error state.
    }

    _setState(TransportState.error);
    return false;
  }

  @override
  Future<void> disconnect() async {
    _pollTimer?.cancel();
    _pollTimer = null;
    _setState(TransportState.disconnected);
  }

  @override
  Future<bool> sendFrame(Frame frame) async {
    if (!isConnected) return false;

    final request = _httpRequestForFrame(frame);
    if (request == null) return false;

    try {
      final resp = await http
          .post(
            Uri.parse('$_baseUrl${request.path}'),
            headers: {'Content-Type': 'application/x-www-form-urlencoded'},
            body: request.body,
          )
          .timeout(const Duration(seconds: 3));
      if (resp.statusCode == 200) {
        unawaited(_pollStatus());
        return true;
      }
      return false;
    } catch (_) {
      return false;
    }
  }

  Future<Map<String, dynamic>?> fetchStatus() {
    return _getJson('/api/status');
  }

  Future<Map<String, dynamic>?> probeSd() {
    return _postJson('/api/sd', '');
  }

  Future<Map<String, dynamic>?> readGesture() {
    return _getJson('/api/gesture');
  }

  Future<Map<String, dynamic>?> playAudio({
    int freq = 1200,
    int duration = 180,
  }) {
    return _postJson('/api/audio', 'freq=$freq&duration=$duration');
  }

  Future<Map<String, dynamic>?> beep({
    int freq = 1500,
    int duration = 120,
  }) {
    return _postJson('/api/buzzer', 'freq=$freq&duration=$duration');
  }

  Future<Map<String, dynamic>?> setTricolor({
    required bool on,
    int r = 80,
    int g = 0,
    int b = 0,
  }) {
    return _postJson('/api/tricolor', 'on=${on ? 1 : 0}&r=$r&g=$g&b=$b');
  }

  Future<Map<String, dynamic>?> _getJson(String path) async {
    if (!isConnected || _baseUrl.isEmpty) return null;

    try {
      final resp = await http
          .get(Uri.parse('$_baseUrl$path'))
          .timeout(const Duration(seconds: 3));
      if (resp.statusCode != 200) return null;
      return _decodeMap(resp.body);
    } catch (_) {
      return null;
    }
  }

  Future<Map<String, dynamic>?> _postJson(String path, String body) async {
    if (!isConnected || _baseUrl.isEmpty) return null;

    try {
      final resp = await http
          .post(
            Uri.parse('$_baseUrl$path'),
            headers: {'Content-Type': 'application/x-www-form-urlencoded'},
            body: body,
          )
          .timeout(const Duration(seconds: 3));
      if (resp.statusCode != 200) return null;
      return _decodeMap(resp.body);
    } catch (_) {
      return null;
    }
  }

  Map<String, dynamic>? _decodeMap(String body) {
    try {
      final decoded = jsonDecode(body);
      if (decoded is Map<String, dynamic>) return decoded;
    } catch (_) {
      return null;
    }
    return null;
  }

  _HttpRequest? _httpRequestForFrame(Frame frame) {
    if (frame.cmd == DownCmd.lightOn.value) {
      return const _HttpRequest('/api/light', 'cmd=on');
    }
    if (frame.cmd == DownCmd.lightOff.value) {
      return const _HttpRequest('/api/light', 'cmd=off');
    }
    if (frame.cmd == DownCmd.lightBright.value) {
      final val = frame.data.isNotEmpty ? frame.data[0] : 80;
      return _HttpRequest('/api/light', 'cmd=bright&val=$val');
    }
    if (frame.cmd == DownCmd.lightCct.value) {
      final val = frame.data.isNotEmpty ? frame.data[0] : 50;
      return _HttpRequest('/api/light', 'cmd=cct&val=$val');
    }
    if (frame.cmd == DownCmd.relayCtrl.value) {
      final ch = frame.data.isNotEmpty ? frame.data[0] : 1;
      final on = frame.data.length > 1 ? frame.data[1] : 0;
      return _HttpRequest('/api/relay', 'ch=$ch&on=$on');
    }
    if (frame.cmd == DownCmd.irSend.value) {
      final marker = frame.data.isNotEmpty ? frame.data[0] : 0;
      final slot = frame.data.length > 1 ? frame.data[1] : 0;
      if (marker == IrConfig.sendLearnedMarker) {
        return _HttpRequest('/api/ir', 'cmd=send&slot=$slot');
      }
    }
    if (frame.cmd == MaintCmd.paramConfig.value) {
      final mode = frame.data.isNotEmpty ? frame.data[0] : 0;
      final slot = frame.data.length > 1 ? frame.data[1] : 0;
      if (mode == IrConfig.learnMode) {
        return _HttpRequest('/api/ir', 'cmd=learn&slot=$slot');
      }
    }
    if (frame.cmd == DownCmd.ws2812Ctrl.value) {
      final on = frame.data.isNotEmpty ? frame.data[0] : 1;
      final brightness = frame.data.length > 1 ? frame.data[1] : 80;
      final r = frame.data.length > 2 ? frame.data[2] : 255;
      final g = frame.data.length > 3 ? frame.data[3] : 180;
      final b = frame.data.length > 4 ? frame.data[4] : 80;
      final effect = frame.data.length > 5 ? frame.data[5] : 0;
      return _HttpRequest(
        '/api/rgb',
        'on=$on&brightness=$brightness&r=$r&g=$g&b=$b&effect=$effect',
      );
    }
    if (frame.cmd == DownCmd.sceneExec.value) {
      final id = frame.data.isNotEmpty ? frame.data[0] : 1;
      return _HttpRequest('/api/scene', 'id=$id');
    }
    return null;
  }

  void _startPolling() {
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(const Duration(seconds: 3), (_) => _pollStatus());
  }

  Future<void> _pollStatus() async {
    if (_baseUrl.isEmpty) return;

    try {
      final resp = await http
          .get(Uri.parse('$_baseUrl/api/status'))
          .timeout(const Duration(seconds: 3));
      if (resp.statusCode != 200) {
        _setState(TransportState.error);
        return;
      }

      final decoded = jsonDecode(resp.body);
      if (decoded is! Map<String, dynamic>) return;
      _emitVirtualFrames(decoded);
    } catch (_) {
      // Keep the last connection state. A missed poll should not drop the UI.
    }
  }

  void _emitVirtualFrames(Map<String, dynamic> d) {
    final tempTenths = (_num(d['temp']) * 10).round();
    final humTenths = (_num(d['hum']) * 10).round();
    final lux = _int(d['lux']);
    final env = Uint8List(10);
    _putU16Be(env, 0, tempTenths);
    _putU16Be(env, 2, humTenths);
    _putU16Be(env, 4, lux);
    _putU16Be(env, 6, 0);
    _putU16Be(env, 8, 0);
    _frameController.add(Frame(
      srcAddr: 0x02,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.sensorReadReply.value,
      data: env,
    ));

    final pm = Uint8List(4);
    _putU16Le(pm, 0, _int(d['pm25']));
    _putU16Le(pm, 2, 0);
    _frameController.add(Frame(
      srcAddr: 0x02,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.pm25Report.value,
      data: pm,
    ));

    final uv = Uint8List(3);
    uv[0] = _int(d['uv']).clamp(0, 255);
    _putU16Be(uv, 1, _int(d['uv_mv']));
    _frameController.add(Frame(
      srcAddr: 0x02,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.uvReport.value,
      data: uv,
    ));

    final pressure = Uint8List(4);
    _putI32Be(pressure, 0, _int(d['pressure']));
    _frameController.add(Frame(
      srcAddr: 0x02,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.pressureReport.value,
      data: pressure,
    ));

    _frameController.add(Frame(
      srcAddr: 0x03,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.relayStateReport.value,
      data: Uint8List.fromList([
        _int(d['relay_mask']).clamp(0, 255),
        _int(d['last_key']).clamp(0, 255),
        _int(d['ir_len']).clamp(0, 255),
        _int(d['appliance_ir_slot_mask']).clamp(0, 255),
      ]),
    ));

    if (_boolInt(d['security_online']) != 0) {
      _frameController.add(Frame(
        srcAddr: _int(d['security_node_addr']).clamp(1, 15).toInt(),
        destAddr: FrameConstants.gatewayAddr,
        cmd: UpCmd.securityStateReport.value,
        data: Uint8List.fromList([
          _boolInt(d['security_door_open']),
          _boolInt(d['security_water_alarm']),
          _boolInt(d['security_smoke_alarm']),
          _boolInt(d['security_button_alarm']),
          _boolInt(d['security_armed']),
          _boolInt(d['security_alarm_active']),
        ]),
      ));
    } else {
      _frameController.add(Frame(
        srcAddr: FrameConstants.gatewayAddr,
        destAddr: FrameConstants.gatewayAddr,
        cmd: MaintCmd.nodeOffline.value,
        data: Uint8List.fromList([FrameConstants.nodeAddrMin + 3]),
      ));
    }

    _frameController.add(Frame(
      srcAddr: 0x01,
      destAddr: FrameConstants.gatewayAddr,
      cmd: UpCmd.lightStateReport.value,
      data: Uint8List.fromList([
        _boolInt(d['light_on']),
        _int(d['brightness']).clamp(0, 100),
        _int(d['cct']).clamp(0, 100),
        _boolInt(d['rgb_on']),
        _int(d['rgb_brightness']).clamp(0, 100),
        _int(d['rgb_r']).clamp(0, 255),
        _int(d['rgb_g']).clamp(0, 255),
        _int(d['rgb_b']).clamp(0, 255),
        _int(d['rgb_effect']).clamp(0, 255),
      ]),
    ));
  }

  static int _int(Object? value) {
    if (value is int) return value;
    if (value is double) return value.round();
    if (value is String) return int.tryParse(value) ?? 0;
    return 0;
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

  void _setState(TransportState s) {
    _state = s;
    _stateController.add(s);
  }

  void dispose() {
    _pollTimer?.cancel();
    _stateController.close();
    _frameController.close();
  }
}

class _HttpRequest {
  final String path;
  final String body;

  const _HttpRequest(this.path, this.body);
}
