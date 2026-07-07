import 'dart:async';

import '../models/frame.dart';

enum TransportType {
  ble('蓝牙 BLE', 'BLE'),
  mqtt('WiFi MQTT', 'MQTT'),
  http('WiFi 局域网', 'HTTP');

  const TransportType(this.displayName, this.shortName);
  final String displayName;
  final String shortName;
}

enum TransportState {
  disconnected,
  connecting,
  connected,
  error,
}

abstract class TransportService {
  TransportType get type;
  Stream<TransportState> get stateStream;
  Stream<Frame> get frameStream;
  TransportState get state;
  bool get isConnected;

  Future<bool> connect(Map<String, dynamic> params);
  Future<void> disconnect();
  Future<bool> sendFrame(Frame frame);
}
