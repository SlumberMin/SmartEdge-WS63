import 'dart:convert';
import 'dart:typed_data';

class FrameConstants {
  static const int header = 0xAA;
  static const int minLen = 6;
  static const int maxPayloadLen = 247;
  static const int maxLen = minLen + maxPayloadLen;
  static const int gatewayAddr = 0x00;

  static const int nodeAddrMin = 0x01;
  static const int nodeAddrMax = 0x0F;

  static const int groupMin = 0x10;
  static const int groupMax = 0x1F;
  static const int groupLight = 0x10;
  static const int groupEnv = 0x11;
  static const int groupAppliance = 0x12;
  static const int groupSecurity = 0x13;
  static const int broadcastAll = 0xFF;
}

enum DownCmd {
  lightOn(0x01),
  lightOff(0x02),
  lightBright(0x03),
  lightCct(0x04),
  relayCtrl(0x05),
  irSend(0x06),
  securityArm(0x07),
  sceneExec(0x08),
  sensorRead(0x09),
  ws2812Ctrl(0x0A);

  const DownCmd(this.value);
  final int value;
}

enum UpCmd {
  tempHumiReport(0x40),
  lightStateReport(0x43),
  relayStateReport(0x44),
  securityStateReport(0x45),
  sensorReadReply(0x46),
  pm25Report(0x47),
  uvReport(0x48),
  pressureReport(0x49);

  const UpCmd(this.value);
  final int value;
}

enum SyncCmd {
  syncScene(0x80),
  syncLightGroup(0x81),
  syncAlarm(0x82);

  const SyncCmd(this.value);
  final int value;
}

enum MaintCmd {
  heartbeatQuery(0xC0),
  heartbeatAck(0xC1),
  nodeReg(0xC2),
  regAck(0xC3),
  ack(0xC4),
  nodeOffline(0xC5),
  alarmReport(0xE0),
  paramConfig(0xF0),
  configAck(0xF1);

  const MaintCmd(this.value);
  final int value;
}

enum GatewayCmd {
  gatewayConfig(0xF2),
  gatewayConfigAck(0xF3),
  gatewayStatusQuery(0xF4),
  gatewayStatusReply(0xF5);

  const GatewayCmd(this.value);
  final int value;
}

enum SceneId {
  homeMode(0x01),
  awayMode(0x02),
  sleepMode(0x03),
  movieMode(0x04);

  const SceneId(this.value);
  final int value;
}

enum NodeType {
  lighting(0x01),
  environment(0x02),
  appliance(0x03),
  security(0x04);

  const NodeType(this.value);
  final int value;
}

class IrConfig {
  static const int learnMode = 0x01;
  static const int maxSlot = 4;
  static const int maxCodeLen = 64;
  static const int sendLearnedMarker = 0xF0;
}

class Ws2812Config {
  static const int effectStatic = 0;
  static const int effectRainbow = 1;
  static const int effectBreathe = 2;
  static const int effectChase = 3;
  static const int effectFlow = 4;
  static const int effectSparkle = 5;
}

class Frame {
  final int srcAddr;
  final int destAddr;
  final int cmd;
  final Uint8List data;

  Frame({
    required this.srcAddr,
    required this.destAddr,
    required this.cmd,
    required this.data,
  });

  static int checksum(Uint8List buf, int len) {
    var sum = 0;
    for (var i = 0; i < len; i++) {
      sum = (sum + buf[i]) & 0xFF;
    }
    return sum;
  }

  Uint8List encode() {
    final len = data.length;
    final totalLen = 5 + len + 1;
    final buf = Uint8List(totalLen);
    buf[0] = FrameConstants.header;
    buf[1] = srcAddr & 0xFF;
    buf[2] = destAddr & 0xFF;
    buf[3] = cmd & 0xFF;
    buf[4] = len & 0xFF;
    if (len > 0) {
      buf.setRange(5, 5 + len, data);
    }
    buf[5 + len] = checksum(buf, 5 + len);
    return buf;
  }

  static Frame? decode(Uint8List bytes) {
    if (bytes.length < FrameConstants.minLen) return null;
    if (bytes[0] != FrameConstants.header) return null;

    final dataLen = bytes[4];
    if (dataLen > FrameConstants.maxPayloadLen) return null;
    if (bytes.length < 5 + dataLen + 1) return null;

    final expected = bytes[5 + dataLen];
    final actual = checksum(bytes, 5 + dataLen);
    if (expected != actual) return null;

    return Frame(
      srcAddr: bytes[1],
      destAddr: bytes[2],
      cmd: bytes[3],
      data: Uint8List.fromList(bytes.sublist(5, 5 + dataLen)),
    );
  }

  @override
  String toString() {
    return 'Frame(src=0x${srcAddr.toRadixString(16)}, '
        'dst=0x${destAddr.toRadixString(16)}, '
        'cmd=0x${cmd.toRadixString(16)}, len=${data.length})';
  }
}

class FrameBuilder {
  static const int _gatewayConfigChunkLen = FrameConstants.maxPayloadLen - 3;

  static Frame lightOn(int destAddr) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.lightOn.value,
      data: Uint8List.fromList([0xFF]),
    );
  }

  static Frame lightOff(int destAddr) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.lightOff.value,
      data: Uint8List(0),
    );
  }

  static Frame brightness(int destAddr, int value) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.lightBright.value,
      data: Uint8List.fromList([value.clamp(0, 100)]),
    );
  }

  static Frame colorTemp(int destAddr, int cctPercent) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.lightCct.value,
      data: Uint8List.fromList([cctPercent.clamp(0, 100)]),
    );
  }

  static Frame relayCtrl(int destAddr, int channel, bool on) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.relayCtrl.value,
      data: Uint8List.fromList([channel.clamp(1, 4), on ? 1 : 0]),
    );
  }

  static Frame irSendLearned(int destAddr, int slot) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.irSend.value,
      data: Uint8List.fromList([
        IrConfig.sendLearnedMarker,
        slot.clamp(0, IrConfig.maxSlot - 1),
      ]),
    );
  }

  static Frame irSendRaw(int destAddr, List<int> irData) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.irSend.value,
      data: Uint8List.fromList(irData.take(IrConfig.maxCodeLen).toList()),
    );
  }

  static Frame irLearn(int destAddr, int slot) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: MaintCmd.paramConfig.value,
      data: Uint8List.fromList([
        IrConfig.learnMode,
        slot.clamp(0, IrConfig.maxSlot - 1),
      ]),
    );
  }

  static Frame sceneExec(int sceneId) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: FrameConstants.broadcastAll,
      cmd: DownCmd.sceneExec.value,
      data: Uint8List.fromList([sceneId.clamp(1, 4)]),
    );
  }

  static Frame sensorRead(int destAddr) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.sensorRead.value,
      data: Uint8List(0),
    );
  }

  static Frame securityArm({bool armed = true}) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: FrameConstants.groupSecurity,
      cmd: DownCmd.securityArm.value,
      data: Uint8List.fromList([armed ? 1 : 0]),
    );
  }

  static Frame ws2812Ctrl({
    int destAddr = FrameConstants.groupLight,
    required bool on,
    required int brightness,
    required int red,
    required int green,
    required int blue,
    int effect = Ws2812Config.effectStatic,
  }) {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: destAddr,
      cmd: DownCmd.ws2812Ctrl.value,
      data: Uint8List.fromList([
        on ? 1 : 0,
        brightness.clamp(0, 100),
        red.clamp(0, 255),
        green.clamp(0, 255),
        blue.clamp(0, 255),
        effect.clamp(0, 255),
      ]),
    );
  }

  static Frame heartbeatQuery() {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: FrameConstants.broadcastAll,
      cmd: MaintCmd.heartbeatQuery.value,
      data: Uint8List(0),
    );
  }

  static Frame gatewayStatusQuery() {
    return Frame(
      srcAddr: FrameConstants.gatewayAddr,
      destAddr: FrameConstants.gatewayAddr,
      cmd: GatewayCmd.gatewayStatusQuery.value,
      data: Uint8List(0),
    );
  }

  static List<Frame> gatewayConfigFragments(GatewayProvisioningConfig config) {
    final tlv = config.toTlvBytes();
    if (tlv.isEmpty) {
      throw ArgumentError('Gateway config TLV is empty');
    }

    final total = (tlv.length + _gatewayConfigChunkLen - 1) ~/ _gatewayConfigChunkLen;
    if (total > GatewayProvisioningConfig.maxFragments) {
      throw ArgumentError('Gateway config is too large for BLE provisioning');
    }

    final frames = <Frame>[];
    for (var seq = 0; seq < total; seq++) {
      final start = seq * _gatewayConfigChunkLen;
      final end = (start + _gatewayConfigChunkLen).clamp(0, tlv.length);
      final payload = <int>[
        seq,
        total,
        seq == 0 ? 0x01 : 0x00,
        ...tlv.sublist(start, end),
      ];
      frames.add(
        Frame(
          srcAddr: FrameConstants.gatewayAddr,
          destAddr: FrameConstants.gatewayAddr,
          cmd: GatewayCmd.gatewayConfig.value,
          data: Uint8List.fromList(payload),
        ),
      );
    }
    return frames;
  }
}

class GatewayConfigTlv {
  static const int wifiSsid = 0x01;
  static const int wifiPsk = 0x02;
  static const int mqttBroker = 0x03;
  static const int mqttClientId = 0x04;
  static const int mqttUsername = 0x05;
  static const int mqttPassword = 0x06;
  static const int reportTopic = 0x07;
  static const int commandTopic = 0x08;
  static const int qos = 0x09;
  static const int wifiIp = 0x0A;
}

class GatewayConfigAck {
  final int status;
  final int seq;
  final bool applied;

  GatewayConfigAck({
    required this.status,
    required this.seq,
    required this.applied,
  });

  bool get isOk => status == 0;

  String get statusText {
    switch (status) {
      case 0x00:
        return '成功';
      case 0x01:
        return '参数错误';
      case 0x02:
        return '分片顺序错误';
      case 0x03:
        return '配置过大';
      case 0x04:
        return '解析失败';
      case 0x05:
        return '保存失败';
      default:
        return '未知错误 $status';
    }
  }

  static GatewayConfigAck? parse(Uint8List data) {
    if (data.length < 3) return null;
    return GatewayConfigAck(
      status: data[0],
      seq: data[1],
      applied: data[2] != 0,
    );
  }
}

class GatewayStatus {
  final bool configured;
  final bool wifiOnline;
  final bool mqttOnline;
  final bool bleConnected;
  final bool gestureAutoEnabled;
  final int qos;
  final bool sdReady;
  final bool heartRateOnline;
  final int heartRateBpm;
  final int heartRateRssi;
  final String wifiSsid;
  final String wifiIp;
  final String mqttBroker;
  final String mqttClientId;

  GatewayStatus({
    required this.configured,
    required this.wifiOnline,
    required this.mqttOnline,
    required this.bleConnected,
    required this.gestureAutoEnabled,
    required this.qos,
    this.sdReady = false,
    this.heartRateOnline = false,
    this.heartRateBpm = 0,
    this.heartRateRssi = 0,
    this.wifiSsid = '',
    this.wifiIp = '',
    this.mqttBroker = '',
    this.mqttClientId = '',
  });

  static GatewayStatus? parse(Uint8List data) {
    if (data.length < 6) return null;

    final texts = <int, String>{};
    final hasExtended = data.length >= 10;
    var pos = hasExtended ? 10 : 6;
    while (pos + 2 <= data.length) {
      final type = data[pos++];
      final len = data[pos++];
      if (pos + len > data.length) break;
      texts[type] = utf8.decode(data.sublist(pos, pos + len), allowMalformed: true);
      pos += len;
    }

    return GatewayStatus(
      configured: data[0] != 0,
      wifiOnline: data[1] != 0,
      mqttOnline: data[2] != 0,
      bleConnected: data[3] != 0,
      gestureAutoEnabled: data[4] != 0,
      qos: data[5],
      sdReady: hasExtended ? data[6] != 0 : false,
      heartRateOnline: hasExtended ? data[7] != 0 : false,
      heartRateBpm: hasExtended ? data[8] : 0,
      heartRateRssi: hasExtended
          ? (data[9] >= 128 ? data[9] - 256 : data[9])
          : 0,
      wifiSsid: texts[GatewayConfigTlv.wifiSsid] ?? '',
      wifiIp: texts[GatewayConfigTlv.wifiIp] ?? '',
      mqttBroker: texts[GatewayConfigTlv.mqttBroker] ?? '',
      mqttClientId: texts[GatewayConfigTlv.mqttClientId] ?? '',
    );
  }
}

class GatewayProvisioningConfig {
  static const int maxFragments = 8;

  final String wifiSsid;
  final String wifiPsk;
  final String mqttBroker;
  final String mqttClientId;
  final String mqttUsername;
  final String mqttPassword;
  final String reportTopic;
  final String commandTopic;
  final int qos;

  GatewayProvisioningConfig({
    this.wifiSsid = '',
    this.wifiPsk = '',
    this.mqttBroker = '',
    this.mqttClientId = '',
    this.mqttUsername = '',
    this.mqttPassword = '',
    this.reportTopic = '',
    this.commandTopic = '',
    this.qos = 1,
  });

  Uint8List toTlvBytes() {
    final bytes = <int>[];
    final hasWifi = wifiSsid.trim().isNotEmpty || wifiPsk.trim().isNotEmpty;
    final hasMqtt = mqttBroker.trim().isNotEmpty ||
        mqttClientId.trim().isNotEmpty ||
        mqttUsername.trim().isNotEmpty ||
        mqttPassword.trim().isNotEmpty ||
        reportTopic.trim().isNotEmpty ||
        commandTopic.trim().isNotEmpty;

    if (hasWifi) {
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.wifiSsid, wifiSsid);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.wifiPsk, wifiPsk);
    }
    if (hasMqtt) {
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.mqttBroker, mqttBroker);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.mqttClientId, mqttClientId);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.mqttUsername, mqttUsername);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.mqttPassword, mqttPassword);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.reportTopic, reportTopic);
      _appendTextIfNotEmpty(bytes, GatewayConfigTlv.commandTopic, commandTopic);
      bytes.addAll([GatewayConfigTlv.qos, 1, qos.clamp(0, 2)]);
    }
    return Uint8List.fromList(bytes);
  }

  static void _appendTextIfNotEmpty(List<int> out, int type, String value) {
    if (value.trim().isEmpty) {
      return;
    }
    final encoded = utf8.encode(value.trim());
    if (encoded.length > 255) {
      throw ArgumentError('TLV field $type is too long');
    }
    out.add(type);
    out.add(encoded.length);
    out.addAll(encoded);
  }
}

class EnvSensorData {
  final int nodeAddr;
  final double temperature;
  final double humidity;
  final int lightLux;

  EnvSensorData({
    required this.nodeAddr,
    required this.temperature,
    required this.humidity,
    required this.lightLux,
  });

  static EnvSensorData? parse(int nodeAddr, Uint8List data) {
    if (data.length < 10) return null;
    var tempRaw = (data[0] << 8) | data[1];
    if ((tempRaw & 0x8000) != 0) {
      tempRaw -= 0x10000;
    }
    final humRaw = (data[2] << 8) | data[3];
    return EnvSensorData(
      nodeAddr: nodeAddr,
      temperature: tempRaw / 10.0,
      humidity: humRaw / 10.0,
      lightLux: (data[4] << 8) | data[5],
    );
  }
}

class EnvPmData {
  final int nodeAddr;
  final int pm25;
  final int pm10Reserved;

  EnvPmData({
    required this.nodeAddr,
    required this.pm25,
    required this.pm10Reserved,
  });

  static EnvPmData? parse(int nodeAddr, Uint8List data) {
    if (data.length < 4) return null;
    return EnvPmData(
      nodeAddr: nodeAddr,
      pm25: (data[1] << 8) | data[0],
      pm10Reserved: (data[3] << 8) | data[2],
    );
  }
}

class EnvUvData {
  final int nodeAddr;
  final int uvIndex;
  final int voltageMv;

  EnvUvData({
    required this.nodeAddr,
    required this.uvIndex,
    required this.voltageMv,
  });

  static EnvUvData? parse(int nodeAddr, Uint8List data) {
    if (data.length < 3) return null;
    return EnvUvData(
      nodeAddr: nodeAddr,
      uvIndex: data[0],
      voltageMv: (data[1] << 8) | data[2],
    );
  }
}

class EnvPressureData {
  final int nodeAddr;
  final int pressurePa;

  EnvPressureData({
    required this.nodeAddr,
    required this.pressurePa,
  });

  static EnvPressureData? parse(int nodeAddr, Uint8List data) {
    if (data.length < 4) return null;
    var raw = (data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3];
    if ((raw & 0x80000000) != 0) {
      raw -= 0x100000000;
    }
    return EnvPressureData(nodeAddr: nodeAddr, pressurePa: raw);
  }
}

class RelayState {
  final int nodeAddr;
  final int relayMask;
  final int lastLocalKey;
  final int irCodeLen;
  final int irSlotMask;

  RelayState({
    required this.nodeAddr,
    required this.relayMask,
    this.lastLocalKey = 0,
    this.irCodeLen = 0,
    this.irSlotMask = 0,
  });

  bool isOn(int channel) => (relayMask & (1 << (channel - 1))) != 0;
  bool isSlotLearned(int slot) => (irSlotMask & (1 << slot)) != 0;

  static RelayState? parse(int nodeAddr, Uint8List data) {
    if (data.isEmpty) return null;
    return RelayState(
      nodeAddr: nodeAddr,
      relayMask: data[0],
      lastLocalKey: data.length > 1 ? data[1] : 0,
      irCodeLen: data.length > 2 ? data[2] : 0,
      irSlotMask: data.length > 3 ? data[3] : 0,
    );
  }
}

class LightState {
  final int nodeAddr;
  final bool isOn;
  final int brightness;
  final int colorTemp;
  final bool rgbOnline;
  final bool rgbOn;
  final int rgbBrightness;
  final int rgbR;
  final int rgbG;
  final int rgbB;
  final int rgbEffect;

  LightState({
    required this.nodeAddr,
    required this.isOn,
    required this.brightness,
    required this.colorTemp,
    this.rgbOnline = false,
    this.rgbOn = false,
    this.rgbBrightness = 0,
    this.rgbR = 0,
    this.rgbG = 0,
    this.rgbB = 0,
    this.rgbEffect = 0,
  });

  static LightState? parse(int nodeAddr, Uint8List data) {
    if (data.length < 3) return null;
    return LightState(
      nodeAddr: nodeAddr,
      isOn: data[0] != 0,
      brightness: data[1],
      colorTemp: data[2],
      rgbOnline: data.length >= 9,
      rgbOn: data.length >= 9 ? data[3] != 0 : false,
      rgbBrightness: data.length >= 9 ? data[4] : 0,
      rgbR: data.length >= 9 ? data[5] : 0,
      rgbG: data.length >= 9 ? data[6] : 0,
      rgbB: data.length >= 9 ? data[7] : 0,
      rgbEffect: data.length >= 9 ? data[8] : 0,
    );
  }
}

class SecurityState {
  final int nodeAddr;
  final bool doorOpen;
  final bool waterAlarm;
  final bool smokeAlarm;
  final bool buttonAlarm;
  final bool armed;
  final bool alarmActive;

  SecurityState({
    required this.nodeAddr,
    required this.doorOpen,
    required this.waterAlarm,
    required this.smokeAlarm,
    required this.buttonAlarm,
    required this.armed,
    required this.alarmActive,
  });

  static SecurityState? parse(int nodeAddr, Uint8List data) {
    if (data.length < 6) return null;
    return SecurityState(
      nodeAddr: nodeAddr,
      doorOpen: data[0] != 0,
      waterAlarm: data[1] != 0,
      smokeAlarm: data[2] != 0,
      buttonAlarm: data[3] != 0,
      armed: data[4] != 0,
      alarmActive: data[5] != 0,
    );
  }
}

class NodeHeartbeat {
  final int nodeAddr;
  final int batteryPercent;

  NodeHeartbeat({required this.nodeAddr, required this.batteryPercent});

  static NodeHeartbeat? parse(Uint8List data) {
    if (data.length < 2) return null;
    return NodeHeartbeat(nodeAddr: data[0], batteryPercent: data[1]);
  }
}

class NodeRegistration {
  final int nodeAddr;
  final NodeType nodeType;
  final int version;

  NodeRegistration({
    required this.nodeAddr,
    required this.nodeType,
    required this.version,
  });

  static NodeRegistration? parse(Uint8List data) {
    if (data.length < 3) return null;
    final type = NodeType.values.where((t) => t.value == data[1]).firstOrNull;
    if (type == null) return null;
    return NodeRegistration(
      nodeAddr: data[0],
      nodeType: type,
      version: data[2],
    );
  }
}

class CommonAck {
  final int ackCmd;
  final int result;

  CommonAck({required this.ackCmd, required this.result});

  bool get isSuccess => result == 0;

  static CommonAck? parse(Uint8List data) {
    if (data.length < 2) return null;
    return CommonAck(ackCmd: data[0], result: data[1]);
  }
}
