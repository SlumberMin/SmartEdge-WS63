// BLE Service: scan, connect, read/write frames to WS63E gateway
// Uses flutter_blue_plus. Gateway exposes SSAP service 0xFF00 with:
//   0xFF01 (write): downstream commands
//   0xFF02 (notify): upstream data/ACK
//   0xFF03 (read/notify): global broadcast

import 'dart:async';
import 'package:flutter/foundation.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import '../models/frame.dart';

class BleService {
  static const String serviceUuid = '0000ff00-0000-1000-8000-00805f9b34fb';
  static const String charWriteUuid = '0000ff01-0000-1000-8000-00805f9b34fb';
  static const String charNotifyUuid = '0000ff02-0000-1000-8000-00805f9b34fb';
  static const String charBroadcastUuid = '0000ff03-0000-1000-8000-00805f9b34fb';

  // Target gateway name prefix for auto-discovery
  static const String gatewayNamePrefix = 'SmartEdge';

  BluetoothDevice? _device;
  BluetoothCharacteristic? _writeChar;
  BluetoothCharacteristic? _notifyChar;
  BluetoothCharacteristic? _broadcastChar;
  bool _writeWithResponse = false;
  StreamSubscription<List<int>>? _notifySub;
  StreamSubscription<List<int>>? _broadcastSub;
  StreamSubscription<BluetoothConnectionState>? _connStateSub;
  Timer? _heartbeatTimer;

  final _frameController = StreamController<Frame>.broadcast();
  Stream<Frame> get frameStream => _frameController.stream;

  final _connectionController = StreamController<bool>.broadcast();
  Stream<bool> get connectionStream => _connectionController.stream;

  bool get isConnected => _device != null;

  static String _normalizeUuid(String uuid) {
    return uuid.toLowerCase().replaceAll('-', '');
  }

  static bool _uuidMatches(String actual, String expected) {
    final a = _normalizeUuid(actual);
    final e = _normalizeUuid(expected);
    if (a == e) {
      return true;
    }

    if (a.length == 4 && e.length >= 8) {
      return e.substring(4, 8) == a;
    }

    if (e.length == 4 && a.length >= 8) {
      return a.substring(4, 8) == e;
    }

    if (a.length >= 8 && e.length >= 8) {
      return a.substring(4, 8) == e.substring(4, 8);
    }

    return false;
  }

  static String _uuidText(Guid uuid) {
    return uuid.toString().toLowerCase();
  }

  static bool _scanResultLooksLikeGateway(ScanResult result) {
    final advName = result.advertisementData.advName;
    final platformName = result.device.platformName;
    if (advName.startsWith(gatewayNamePrefix) || platformName.startsWith(gatewayNamePrefix)) {
      return true;
    }
    for (final uuid in result.advertisementData.serviceUuids) {
      if (_uuidMatches(_uuidText(uuid), serviceUuid)) {
        return true;
      }
    }
    return false;
  }

  // Scan for gateway
  Future<BluetoothDevice?> scanForGateway({Duration timeout = const Duration(seconds: 8)}) async {
    await FlutterBluePlus.stopScan();

    final results = <String, ScanResult>{};
    final sub = FlutterBluePlus.onScanResults.listen((r) {
      for (final result in r) {
        if (_scanResultLooksLikeGateway(result)) {
          results[result.device.remoteId.str] = result;
        }
      }
    });

    await FlutterBluePlus.startScan(timeout: timeout);
    await FlutterBluePlus.isScanning
        .where((scanning) => scanning == false)
        .first
        .timeout(timeout + const Duration(seconds: 2), onTimeout: () => false);
    await sub.cancel();

    if (results.isEmpty) {
      return null;
    }

    final sorted = results.values.toList()..sort((a, b) => b.rssi.compareTo(a.rssi));
    return sorted.first.device;
  }

  // Connect to device and discover GATT
  Future<bool> connect(BluetoothDevice device) async {
    try {
      await disconnect();
      await device.connect(timeout: const Duration(seconds: 10));
      try {
        await device.requestMtu(251);
      } catch (_) {
        // MTU exchange is Android-only on some phones. Keep going with the default MTU.
      }

      _connStateSub = device.connectionState.listen((state) {
        final connected = state == BluetoothConnectionState.connected;
        debugPrint('[ble_app] conn state=$state');
        if (!connected) {
          _stopHeartbeat();
          _device = null;
          _writeChar = null;
          _notifyChar = null;
          _broadcastChar = null;
          _writeWithResponse = false;
          _connectionController.add(false);
        }
      });

      // Discover services
      final services = await device.discoverServices();
      debugPrint('[ble_app] discover services count=${services.length}');
      BluetoothService? matchedService;
      for (final service in services) {
        final serviceUuidText = _uuidText(service.uuid);
        debugPrint('[ble_app] service=$serviceUuidText chars=${service.characteristics.length}');
        if (_uuidMatches(serviceUuidText, serviceUuid)) {
          matchedService = service;
          BluetoothCharacteristic? firstNotifyChar;
          BluetoothCharacteristic? secondNotifyChar;

          for (final char in service.characteristics) {
            final uuid = _uuidText(char.uuid);
            debugPrint('[ble_app] char=$uuid props='
                'r=${char.properties.read} '
                'w=${char.properties.write} '
                'wwr=${char.properties.writeWithoutResponse} '
                'n=${char.properties.notify}');
            if (_uuidMatches(uuid, charWriteUuid)) {
              _writeChar = char;
            } else if (_uuidMatches(uuid, charNotifyUuid)) {
              _notifyChar = char;
            } else if (_uuidMatches(uuid, charBroadcastUuid)) {
              _broadcastChar = char;
            }

            if (char.properties.notify || char.properties.indicate) {
              firstNotifyChar ??= char;
              if (firstNotifyChar != char) {
                secondNotifyChar ??= char;
              }
            }

            if (_writeChar == null &&
                (char.properties.write || char.properties.writeWithoutResponse)) {
              _writeChar = char;
            }
          }

          _notifyChar ??= firstNotifyChar;
          if (_broadcastChar == null && secondNotifyChar != null && secondNotifyChar != _notifyChar) {
            _broadcastChar = secondNotifyChar;
          }
          break;
        }
      }

      if (matchedService != null && matchedService.characteristics.length >= 3) {
        if (_writeChar == null || _notifyChar == null) {
          debugPrint('[ble_app] hard fallback by index for ff00 service');
        }
        _writeChar ??= matchedService.characteristics[0];
        _notifyChar ??= matchedService.characteristics[1];
        _broadcastChar ??= matchedService.characteristics[2];
      }

      debugPrint('[ble_app] selected write=${_writeChar != null ? _uuidText(_writeChar!.uuid) : "null"} '
          'notify=${_notifyChar != null ? _uuidText(_notifyChar!.uuid) : "null"} '
          'broadcast=${_broadcastChar != null ? _uuidText(_broadcastChar!.uuid) : "null"}');

      if (_writeChar == null || _notifyChar == null) {
        debugPrint('[ble_app] missing chars write=${_writeChar != null} notify=${_notifyChar != null}');
        await device.disconnect();
        _connectionController.add(false);
        return false;
      }

      // Subscribe to notifications
      if (_notifyChar != null && (_notifyChar!.properties.notify || _notifyChar!.properties.indicate)) {
        await _notifyChar!.setNotifyValue(true);
        _notifySub?.cancel();
        _notifySub = _notifyChar!.onValueReceived.listen((data) {
          debugPrint('[ble_app] rx notify len=${data.length}');
          _handleRawData(data);
        });
      }

      _writeWithResponse = _writeChar!.properties.write;
      _device = device;
      _connectionController.add(true);
      _startHeartbeat();

      // FF03 is optional. Keep disabled for now to avoid extra negotiation
      // during bring-up; FF02 is enough for node status and ACK forwarding.

      return true;
    } catch (e) {
      debugPrint('[ble_app] connect failed: $e');
      _device = null;
      _connectionController.add(false);
      return false;
    }
  }

  // Disconnect
  Future<void> disconnect() async {
    _stopHeartbeat();
    await _notifySub?.cancel();
    await _broadcastSub?.cancel();
    await _connStateSub?.cancel();
    _notifySub = null;
    _broadcastSub = null;
    _connStateSub = null;
    try {
      await _device?.disconnect();
    } catch (_) {}
    _device = null;
    _writeChar = null;
    _notifyChar = null;
    _broadcastChar = null;
    _writeWithResponse = false;
    _connectionController.add(false);
  }

  // Send a frame
  Future<bool> sendFrame(Frame frame) async {
    if (_writeChar == null) return false;
    final bytes = frame.encode();
    for (var attempt = 0; attempt < 3; attempt++) {
      try {
        await _writeChar!.write(bytes, withoutResponse: !_writeWithResponse);
        return true;
      } catch (e) {
        debugPrint('[ble_app] write failed attempt=${attempt + 1}: $e');
        if (_writeWithResponse) {
          try {
            await _writeChar!.write(bytes, withoutResponse: true);
            return true;
          } catch (_) {}
        }
        await Future<void>.delayed(Duration(milliseconds: 80 + attempt * 80));
      }
    }
    return false;
  }

  void _startHeartbeat() {
    _stopHeartbeat();
    _heartbeatTimer = Timer.periodic(const Duration(seconds: 10), (_) {
      if (_writeChar == null) return;
      unawaited(sendFrame(FrameBuilder.gatewayStatusQuery()));
    });
    unawaited(sendFrame(FrameBuilder.gatewayStatusQuery()));
  }

  void _stopHeartbeat() {
    _heartbeatTimer?.cancel();
    _heartbeatTimer = null;
  }

  // Handle raw BLE data -> parse frame
  void _handleRawData(List<int> data) {
    final bytes = Uint8List.fromList(data);
    final frame = Frame.decode(bytes);
    if (frame != null) {
      _frameController.add(frame);
    }
  }

  // Request MTU exchange (prefer 251)
  Future<void> requestMtu() async {
    if (_device != null) {
      try {
        await _device!.requestMtu(251);
      } catch (_) {}
    }
  }

  void dispose() {
    _stopHeartbeat();
    _frameController.close();
    _connectionController.close();
  }
}
