import 'dart:math';

import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/frame.dart';
import '../pages/home_page.dart';

/// 心率监测页：通过网关状态回包 0xF5 显示固件侧 BLE 心率结果。
class HeartRatePage extends ConsumerStatefulWidget {
  const HeartRatePage({super.key});

  @override
  ConsumerState<HeartRatePage> createState() => _HeartRatePageState();
}

class _HeartRatePageState extends ConsumerState<HeartRatePage>
    with SingleTickerProviderStateMixin {
  int _currentBpm = 0;
  int _rssi = 0;
  bool _online = false;
  String _statusText = '等待网关状态...';
  final List<_HeartRateData> _history = [];
  late AnimationController _animController;

  @override
  void initState() {
    super.initState();
    _animController = AnimationController(
      duration: const Duration(milliseconds: 600),
      vsync: this,
    )..repeat(reverse: true);

    ref.read(bleServiceProvider).frameStream.listen((frame) {
      if (frame.cmd != GatewayCmd.gatewayStatusReply.value) return;
      final status = GatewayStatus.parse(frame.data);
      if (status == null || !mounted) return;
      setState(() {
        _online = status.heartRateOnline;
        _currentBpm = status.heartRateBpm;
        _rssi = status.heartRateRssi;
        _statusText = _online
            ? '已连接，RSSI $_rssi dBm'
            : (status.bleConnected ? '手机已连接，等待心率设备' : '等待 BLE 网关连接');
        if (_currentBpm > 0) {
          _history.add(_HeartRateData(bpm: _currentBpm, time: DateTime.now()));
          if (_history.length > 32) {
            _history.removeAt(0);
          }
        }
      });
    });

    Future.microtask(() {
      ref.read(bleServiceProvider).sendFrame(FrameBuilder.gatewayStatusQuery());
    });
  }

  @override
  void dispose() {
    _animController.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(title: const Text('心率监测')),
      body: Center(
        child: Column(
          mainAxisAlignment: MainAxisAlignment.center,
          children: [
            AnimatedBuilder(
              animation: _animController,
              builder: (context, child) {
                final scale = 1.0 + _animController.value * 0.15;
                return Transform.scale(
                  scale: _currentBpm > 0 ? scale : 1.0,
                  child: Icon(
                    Icons.favorite,
                    size: 80,
                    color: _currentBpm > 0
                        ? Color.lerp(
                            const Color(0xFFFF453A),
                            const Color(0xFFFF6961),
                            _animController.value,
                          )
                        : Colors.grey,
                  ),
                );
              },
            ),
            const SizedBox(height: 16),
            Text(
              _currentBpm > 0 ? '$_currentBpm' : '--',
              style: TextStyle(
                fontSize: 72,
                fontWeight: FontWeight.w800,
                color: _currentBpm > 0
                    ? const Color(0xFFFF453A)
                    : Colors.grey,
              ),
            ),
            const Text(
              '次/分',
              style: TextStyle(fontSize: 18, color: Colors.grey),
            ),
            const SizedBox(height: 8),
            Text(
              _currentBpm > 0 ? _getHeartZone(_currentBpm) : _statusText,
              style: TextStyle(
                fontSize: 14,
                color: _currentBpm > 0
                    ? const Color(0xFF30D158)
                    : Colors.grey,
              ),
            ),
            const SizedBox(height: 24),
            Container(
              margin: const EdgeInsets.symmetric(horizontal: 32),
              padding: const EdgeInsets.all(12),
              decoration: BoxDecoration(
                color: Colors.orange.withValues(alpha: 0.1),
                borderRadius: BorderRadius.circular(8),
                border: Border.all(color: Colors.orange.withValues(alpha: 0.3)),
              ),
              child: Row(
                children: [
                  Icon(
                    _online ? Icons.favorite : Icons.info_outline,
                    color: _online ? const Color(0xFFFF453A) : Colors.orange,
                    size: 20,
                  ),
                  const SizedBox(width: 8),
                  Expanded(
                    child: Text(
                      _online
                          ? '网关已收到心率数据\n可通过 BLE 状态回包和 MQTT heart_rate_bpm 同步'
                          : '请在网关心率页附近唤醒手表/手环\n当前状态：$_statusText',
                      style: const TextStyle(fontSize: 12, color: Colors.orange),
                    ),
                  ),
                ],
              ),
            ),
            const SizedBox(height: 32),
            if (_history.isNotEmpty)
              Padding(
                padding: const EdgeInsets.symmetric(horizontal: 24),
                child: SizedBox(
                  height: 150,
                  child: LineChart(
                    LineChartData(
                      gridData: const FlGridData(show: false),
                      titlesData: const FlTitlesData(show: false),
                      borderData: FlBorderData(show: false),
                      lineTouchData: const LineTouchData(enabled: false),
                      minY: max(
                        0,
                        (_history.map((e) => e.bpm).reduce(min) - 10).toDouble(),
                      ).toDouble(),
                      maxY: (_history.map((e) => e.bpm).reduce(max) + 10).toDouble(),
                      lineBarsData: [
                        LineChartBarData(
                          spots: _history
                              .asMap()
                              .entries
                              .map((e) => FlSpot(e.key.toDouble(), e.value.bpm.toDouble()))
                              .toList(),
                          isCurved: true,
                          color: const Color(0xFFFF453A),
                          barWidth: 2.5,
                          isStrokeCapRound: true,
                          dotData: const FlDotData(show: false),
                          belowBarData: BarAreaData(
                            show: true,
                            color: const Color(0xFFFF453A).withValues(alpha: 0.1),
                          ),
                        ),
                      ],
                    ),
                  ),
                ),
              ),
          ],
        ),
      ),
    );
  }

  String _getHeartZone(int bpm) {
    if (bpm < 60) return '静息';
    if (bpm < 100) return '正常';
    if (bpm < 140) return '偏高';
    return '过高';
  }
}

class _HeartRateData {
  final int bpm;
  final DateTime time;
  _HeartRateData({required this.bpm, required this.time});
}
