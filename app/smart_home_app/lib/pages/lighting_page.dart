import 'dart:async';
import 'dart:math' as math;

import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/frame.dart';
import '../pages/home_page.dart';
import '../services/transport.dart';

class LightingPage extends ConsumerStatefulWidget {
  const LightingPage({super.key});

  @override
  ConsumerState<LightingPage> createState() => _LightingPageState();
}

class _LightingPageState extends ConsumerState<LightingPage> {
  static const int _targetAddr = FrameConstants.groupLight;
  static const Duration _previewInterval = Duration(milliseconds: 120);
  static const Duration _localStateGuard = Duration(milliseconds: 700);

  int _brightness = 0;
  int _colorTemp = 50;
  bool _lightOn = false;
  bool _hasState = false;

  bool _rgbOn = false;
  int _rgbBrightness = 80;
  int _rgbR = 255;
  int _rgbG = 180;
  int _rgbB = 80;
  int _rgbEffect = Ws2812Config.effectStatic;

  Timer? _sendTimer;
  Frame? _pendingFrame;
  bool _sendInFlight = false;
  DateTime _lastPreviewSend = DateTime.fromMillisecondsSinceEpoch(0);
  DateTime _ignoreExternalStateUntil = DateTime.fromMillisecondsSinceEpoch(0);

  @override
  void initState() {
    super.initState();
    ref.read(bleServiceProvider).frameStream.listen(_handleFrame);
    ref.read(httpTransportProvider).frameStream.listen(_handleFrame);
    ref.read(mqttTransportProvider).frameStream.listen(_handleFrame);
  }

  @override
  void dispose() {
    _sendTimer?.cancel();
    super.dispose();
  }

  void _handleFrame(Frame frame) {
    if (frame.cmd == UpCmd.lightStateReport.value) {
      _parseLightState(frame);
    }
  }

  void _parseLightState(Frame frame) {
    final state = LightState.parse(frame.srcAddr, frame.data);
    if (state == null || !mounted) return;
    if (DateTime.now().isBefore(_ignoreExternalStateUntil)) {
      return;
    }
    setState(() {
      _hasState = true;
      _lightOn = state.isOn;
      _brightness = state.brightness;
      _colorTemp = state.colorTemp;
      if (state.rgbOnline) {
        _rgbOn = state.rgbOn;
        _rgbBrightness = state.rgbBrightness;
        _rgbR = state.rgbR;
        _rgbG = state.rgbG;
        _rgbB = state.rgbB;
        _rgbEffect = state.rgbEffect;
      }
    });
  }

  Future<bool> _sendCmdAsync(Frame frame) {
    switch (ref.read(activeTransportProvider)) {
      case TransportType.http:
        return ref.read(httpTransportProvider).sendFrame(frame);
      case TransportType.mqtt:
        return ref.read(mqttTransportProvider).sendFrame(frame);
      case TransportType.ble:
      case null:
        return ref.read(bleServiceProvider).sendFrame(frame);
    }
  }

  void _sendCmd(Frame frame) {
    _queueSend(frame, immediate: true);
  }

  void _queueSend(Frame frame, {bool immediate = false}) {
    _ignoreExternalStateUntil = DateTime.now().add(_localStateGuard);
    _pendingFrame = frame;

    if (immediate) {
      _sendTimer?.cancel();
      _sendTimer = null;
      _drainLatestFrame();
      return;
    }

    final now = DateTime.now();
    final elapsed = now.difference(_lastPreviewSend);
    if (elapsed >= _previewInterval) {
      _lastPreviewSend = now;
      _sendTimer?.cancel();
      _sendTimer = null;
      _drainLatestFrame();
      return;
    }

    _sendTimer ??= Timer(_previewInterval - elapsed, () {
      _sendTimer = null;
      _lastPreviewSend = DateTime.now();
      _drainLatestFrame();
    });
  }

  Future<void> _drainLatestFrame() async {
    if (_sendInFlight) return;
    final frame = _pendingFrame;
    if (frame == null) return;

    _pendingFrame = null;
    _sendInFlight = true;
    try {
      await _sendCmdAsync(frame);
    } finally {
      _sendInFlight = false;
    }
    if (_pendingFrame != null) {
      scheduleMicrotask(_drainLatestFrame);
    }
  }

  Frame _brightnessFrame(int value) => FrameBuilder.brightness(_targetAddr, value);
  Frame _cctFrame(int value) => FrameBuilder.colorTemp(_targetAddr, value);

  Frame _rgbFrame({int? effect}) {
    return FrameBuilder.ws2812Ctrl(
      on: _rgbOn,
      brightness: _rgbBrightness,
      red: _rgbR,
      green: _rgbG,
      blue: _rgbB,
      effect: effect ?? _rgbEffect,
    );
  }

  int _colorChannel(double channel) {
    return (channel * 255.0).round().clamp(0, 255).toInt();
  }

  void _applyRgbColor(int r, int g, int b, {bool immediate = true}) {
    setState(() {
      _rgbOn = true;
      _rgbR = r.clamp(0, 255);
      _rgbG = g.clamp(0, 255);
      _rgbB = b.clamp(0, 255);
      _rgbEffect = Ws2812Config.effectStatic;
    });
    _queueSend(_rgbFrame(effect: Ws2812Config.effectStatic), immediate: immediate);
  }

  void _applyRgbEffect(int effect) {
    setState(() {
      _rgbOn = true;
      _rgbEffect = effect;
    });
    _sendCmd(_rgbFrame(effect: effect));
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('照明控制'),
        actions: [
          if (_hasState)
            Padding(
              padding: const EdgeInsets.only(right: 12),
              child: Center(
                child: Text(
                  '亮度 $_brightness%  色温 $_colorTemp%',
                  style: const TextStyle(fontSize: 11, color: Colors.grey),
                ),
              ),
            ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          _nodeState(),
          const SizedBox(height: 24),
          _mainLightSwitch(),
          const SizedBox(height: 24),
          _buildSlider(
            icon: Icons.brightness_6,
            label: '主灯亮度',
            value: _brightness,
            display: '$_brightness%',
            color: Colors.amber,
            onChanged: (val) {
              setState(() => _brightness = val);
              _queueSend(_brightnessFrame(val));
            },
            onChangeEnd: (val) {
              setState(() => _brightness = val);
              _queueSend(_brightnessFrame(val), immediate: true);
            },
          ),
          const SizedBox(height: 16),
          _buildSlider(
            icon: Icons.thermostat,
            label: '色温',
            value: _colorTemp,
            display: '$_colorTemp%',
            subLabel: _colorTemp <= 30
                ? '冷光'
                : _colorTemp >= 70
                    ? '暖光'
                    : '中性',
            color: Color.lerp(
              const Color(0xFF64D2FF),
              const Color(0xFFFF9500),
              _colorTemp / 100,
            )!,
            onChanged: (val) {
              setState(() => _colorTemp = val);
              _queueSend(_cctFrame(val));
            },
            onChangeEnd: (val) {
              setState(() => _colorTemp = val);
              _queueSend(_cctFrame(val), immediate: true);
            },
          ),
          const SizedBox(height: 28),
          _rgbSection(),
          const SizedBox(height: 32),
          const Text('快捷操作', style: TextStyle(fontWeight: FontWeight.w600)),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            children: [
              _quickChip('开灯', Icons.lightbulb, () => _sendCmd(FrameBuilder.lightOn(_targetAddr))),
              _quickChip('关灯', Icons.lightbulb_outline, () => _sendCmd(FrameBuilder.lightOff(_targetAddr))),
              _quickChip('最亮', Icons.brightness_high, () {
                setState(() => _brightness = 100);
                _sendCmd(_brightnessFrame(100));
              }),
              _quickChip('微亮', Icons.brightness_low, () {
                setState(() => _brightness = 10);
                _sendCmd(_brightnessFrame(10));
              }),
              _quickChip('冷光', Icons.ac_unit, () {
                setState(() => _colorTemp = 0);
                _sendCmd(_cctFrame(0));
              }),
              _quickChip('暖光', Icons.wb_sunny, () {
                setState(() => _colorTemp = 100);
                _sendCmd(_cctFrame(100));
              }),
            ],
          ),
        ],
      ),
    );
  }

  Widget _nodeState() {
    return Row(
      children: [
        Icon(
          _hasState ? Icons.check_circle : Icons.hourglass_empty,
          size: 14,
          color: _hasState ? Colors.green : Colors.grey,
        ),
        const SizedBox(width: 6),
        Text(
          _hasState ? '照明节点在线' : '等待节点...',
          style: TextStyle(
            color: _hasState ? Colors.green : Colors.grey,
            fontSize: 12,
          ),
        ),
      ],
    );
  }

  Widget _mainLightSwitch() {
    return Row(
      children: [
        Icon(
          Icons.power_settings_new,
          size: 28,
          color: _lightOn ? Colors.amber : Colors.grey,
        ),
        const SizedBox(width: 12),
        Expanded(
          child: Text(
            '两组色温灯',
            style: TextStyle(
              fontSize: 18,
              color: _lightOn ? null : Colors.grey,
            ),
          ),
        ),
        Switch(
          value: _lightOn,
          onChanged: (val) {
            setState(() => _lightOn = val);
            _sendCmd(val ? FrameBuilder.lightOn(_targetAddr) : FrameBuilder.lightOff(_targetAddr));
          },
        ),
      ],
    );
  }

  Widget _rgbSection() {
    final previewColor = Color.fromARGB(255, _rgbR, _rgbG, _rgbB);
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Icon(
              Icons.auto_awesome,
              size: 28,
              color: _rgbOn ? previewColor : Colors.grey,
            ),
            const SizedBox(width: 12),
            Expanded(
              child: Text(
                'WS2812 灯带',
                style: TextStyle(
                  fontSize: 18,
                  color: _rgbOn ? null : Colors.grey,
                ),
              ),
            ),
            Switch(
              value: _rgbOn,
              onChanged: (val) {
                setState(() => _rgbOn = val);
                _sendCmd(_rgbFrame());
              },
            ),
          ],
        ),
        const SizedBox(height: 12),
        _buildSlider(
          icon: Icons.tungsten,
          label: '灯带亮度',
          value: _rgbBrightness,
          display: '$_rgbBrightness%',
          color: const Color(0xFFFF2D55),
          onChanged: (val) {
            setState(() {
              _rgbOn = val > 0;
              _rgbBrightness = val;
            });
            _queueSend(_rgbFrame());
          },
          onChangeEnd: (val) {
            setState(() {
              _rgbOn = val > 0;
              _rgbBrightness = val;
            });
            _queueSend(_rgbFrame(), immediate: true);
          },
        ),
        const SizedBox(height: 16),
        Row(
          crossAxisAlignment: CrossAxisAlignment.center,
          children: [
            _ColorWheel(
              color: previewColor,
              onChanged: (color) {
                setState(() {
                  _rgbOn = true;
                  _rgbR = _colorChannel(color.r);
                  _rgbG = _colorChannel(color.g);
                  _rgbB = _colorChannel(color.b);
                  _rgbEffect = Ws2812Config.effectStatic;
                });
                _queueSend(_rgbFrame(effect: Ws2812Config.effectStatic));
              },
              onChangeEnd: (color) => _applyRgbColor(
                _colorChannel(color.r),
                _colorChannel(color.g),
                _colorChannel(color.b),
              ),
            ),
            const SizedBox(width: 18),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text('色轮', style: TextStyle(fontWeight: FontWeight.w600)),
                  const SizedBox(height: 8),
                  Text('当前颜色 RGB($_rgbR, $_rgbG, $_rgbB)', style: const TextStyle(fontSize: 12)),
                  const SizedBox(height: 12),
                  FilledButton.tonal(
                    onPressed: () => _applyRgbColor(_rgbR, _rgbG, _rgbB),
                    child: const Text('应用颜色'),
                  ),
                ],
              ),
            ),
          ],
        ),
        const SizedBox(height: 14),
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            _rgbChip('暖白', const Color(0xFFFFB55A), 255, 180, 80),
            _rgbChip('红色', const Color(0xFFFF3B30), 255, 32, 48),
            _rgbChip('绿色', const Color(0xFF30D158), 40, 220, 90),
            _rgbChip('蓝色', const Color(0xFF0A84FF), 60, 120, 255),
            _rgbChip('白色', Colors.white, 255, 255, 255),
          ],
        ),
        const SizedBox(height: 12),
        const Text('灯效', style: TextStyle(fontWeight: FontWeight.w600)),
        const SizedBox(height: 8),
        Wrap(
          spacing: 8,
          runSpacing: 8,
          children: [
            _effectChip('纯色', Ws2812Config.effectStatic, Icons.circle),
            _effectChip('彩虹', Ws2812Config.effectRainbow, Icons.gradient),
            _effectChip('呼吸', Ws2812Config.effectBreathe, Icons.favorite_border),
            _effectChip('追逐', Ws2812Config.effectChase, Icons.double_arrow),
            _effectChip('流光', Ws2812Config.effectFlow, Icons.waves),
            _effectChip('星河', Ws2812Config.effectSparkle, Icons.auto_awesome),
          ],
        ),
      ],
    );
  }

  Widget _buildSlider({
    required IconData icon,
    required String label,
    required int value,
    required String display,
    String? subLabel,
    required Color color,
    required ValueChanged<int> onChanged,
    required ValueChanged<int> onChangeEnd,
  }) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Icon(icon, color: color, size: 20),
            const SizedBox(width: 8),
            Text(label, style: const TextStyle(fontWeight: FontWeight.w500)),
            if (subLabel != null) ...[
              const SizedBox(width: 8),
              Text(
                subLabel,
                style: TextStyle(
                  color: color.withValues(alpha: 0.7),
                  fontSize: 12,
                ),
              ),
            ],
            const Spacer(),
            Text(
              display,
              style: TextStyle(
                color: color,
                fontSize: 16,
                fontWeight: FontWeight.w600,
              ),
            ),
          ],
        ),
        SliderTheme(
          data: SliderThemeData(
            activeTrackColor: color,
            thumbColor: color,
            overlayColor: color.withValues(alpha: 0.2),
          ),
          child: Slider(
            value: value.toDouble(),
            min: 0,
            max: 100,
            onChanged: (v) => onChanged(v.round()),
            onChangeEnd: (v) => onChangeEnd(v.round()),
          ),
        ),
      ],
    );
  }

  Widget _quickChip(String label, IconData icon, VoidCallback onTap) {
    return ActionChip(
      avatar: Icon(icon, size: 18),
      label: Text(label, style: const TextStyle(fontSize: 12)),
      onPressed: onTap,
    );
  }

  Widget _rgbChip(String label, Color color, int r, int g, int b) {
    final active = _rgbOn &&
        _rgbEffect == Ws2812Config.effectStatic &&
        _rgbR == r &&
        _rgbG == g &&
        _rgbB == b;
    return ActionChip(
      avatar: CircleAvatar(backgroundColor: color, radius: 9),
      label: Text(label, style: const TextStyle(fontSize: 12)),
      side: BorderSide(color: active ? color : Colors.transparent, width: 2),
      onPressed: () => _applyRgbColor(r, g, b),
    );
  }

  Widget _effectChip(String label, int effect, IconData icon) {
    final active = _rgbOn && _rgbEffect == effect;
    return FilterChip(
      avatar: Icon(icon, size: 16),
      label: Text(label, style: const TextStyle(fontSize: 12)),
      selected: active,
      onSelected: (_) => _applyRgbEffect(effect),
    );
  }
}

class _ColorWheel extends StatelessWidget {
  const _ColorWheel({
    required this.color,
    required this.onChanged,
    required this.onChangeEnd,
  });

  final Color color;
  final ValueChanged<Color> onChanged;
  final ValueChanged<Color> onChangeEnd;

  Color _pickColor(Offset local, Size size) {
    final center = Offset(size.width / 2, size.height / 2);
    final delta = local - center;
    final radius = math.min(size.width, size.height) / 2;
    final distance = math.min(delta.distance, radius);
    var hue = math.atan2(delta.dy, delta.dx) * 180 / math.pi;
    if (hue < 0) hue += 360;
    final saturation = (distance / radius).clamp(0.0, 1.0);
    return HSVColor.fromAHSV(1, hue, saturation, 1).toColor();
  }

  void _handle(Offset local, Size size, ValueChanged<Color> callback) {
    callback(_pickColor(local, size));
  }

  @override
  Widget build(BuildContext context) {
    const size = Size.square(136);
    return GestureDetector(
      onPanDown: (details) => _handle(details.localPosition, size, onChanged),
      onPanUpdate: (details) => _handle(details.localPosition, size, onChanged),
      onPanEnd: (_) => onChangeEnd(color),
      child: CustomPaint(
        size: size,
        painter: _ColorWheelPainter(color),
      ),
    );
  }
}

class _ColorWheelPainter extends CustomPainter {
  _ColorWheelPainter(this.selected);

  final Color selected;

  @override
  void paint(Canvas canvas, Size size) {
    final center = Offset(size.width / 2, size.height / 2);
    final radius = math.min(size.width, size.height) / 2;
    final paint = Paint()..style = PaintingStyle.fill;
    const rings = 10;
    const segments = 72;

    for (var ring = rings; ring >= 1; ring--) {
      final rOuter = radius * ring / rings;
      final rInner = radius * (ring - 1) / rings;
      final sat = ring / rings;
      for (var i = 0; i < segments; i++) {
        final hue = i * 360 / segments;
        paint.color = HSVColor.fromAHSV(1, hue, sat, 1).toColor();
        final start = i * 2 * math.pi / segments;
        final sweep = 2 * math.pi / segments + 0.002;
        final path = Path()
          ..moveTo(center.dx + math.cos(start) * rInner, center.dy + math.sin(start) * rInner)
          ..arcTo(Rect.fromCircle(center: center, radius: rInner), start, sweep, false)
          ..lineTo(
            center.dx + math.cos(start + sweep) * rOuter,
            center.dy + math.sin(start + sweep) * rOuter,
          )
          ..arcTo(Rect.fromCircle(center: center, radius: rOuter), start + sweep, -sweep, false)
          ..close();
        canvas.drawPath(path, paint);
      }
    }

    paint
      ..style = PaintingStyle.stroke
      ..strokeWidth = 2
      ..color = Colors.white;
    canvas.drawCircle(center, radius - 1, paint);

    final hsv = HSVColor.fromColor(selected);
    final angle = hsv.hue * math.pi / 180;
    final selectedRadius = hsv.saturation * (radius - 8);
    final pos = Offset(
      center.dx + math.cos(angle) * selectedRadius,
      center.dy + math.sin(angle) * selectedRadius,
    );
    paint
      ..style = PaintingStyle.stroke
      ..strokeWidth = 3
      ..color = Colors.white;
    canvas.drawCircle(pos, 8, paint);
    paint
      ..style = PaintingStyle.fill
      ..color = selected;
    canvas.drawCircle(pos, 5, paint);
  }

  @override
  bool shouldRepaint(covariant _ColorWheelPainter oldDelegate) => oldDelegate.selected != selected;
}
