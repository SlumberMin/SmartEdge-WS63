import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/frame.dart';
import '../pages/home_page.dart';
import '../services/transport.dart';

class EnvironmentPage extends ConsumerStatefulWidget {
  const EnvironmentPage({super.key});

  @override
  ConsumerState<EnvironmentPage> createState() => _EnvironmentPageState();
}

class _EnvironmentPageState extends ConsumerState<EnvironmentPage> {
  double _temperature = 0;
  double _humidity = 0;
  int _lightLux = 0;
  int _pm25 = 0;
  int _uvIndex = 0;
  int _pressurePa = 0;
  bool _hasData = false;

  final List<double> _tempHistory = List.filled(30, 0);
  final List<double> _humiHistory = List.filled(30, 0);

  @override
  void initState() {
    super.initState();
    ref.read(bleServiceProvider).frameStream.listen(_handleFrame);
    ref.read(httpTransportProvider).frameStream.listen(_handleFrame);
    ref.read(mqttTransportProvider).frameStream.listen(_handleFrame);

    WidgetsBinding.instance.addPostFrameCallback((_) {
      _requestSensorData();
    });
  }

  void _handleFrame(Frame frame) {
    if (frame.cmd == UpCmd.sensorReadReply.value) {
      _parseSensorReply(frame);
    } else if (frame.cmd == UpCmd.pm25Report.value) {
      _parsePm(frame);
    } else if (frame.cmd == UpCmd.uvReport.value) {
      _parseUv(frame);
    } else if (frame.cmd == UpCmd.pressureReport.value) {
      _parsePressure(frame);
    }
  }

  void _parseSensorReply(Frame frame) {
    final data = EnvSensorData.parse(frame.srcAddr, frame.data);
    if (data == null || !mounted) return;
    setState(() {
      _hasData = true;
      _temperature = data.temperature;
      _humidity = data.humidity;
      _lightLux = data.lightLux;

      _tempHistory.add(_temperature);
      _tempHistory.removeAt(0);
      _humiHistory.add(_humidity);
      _humiHistory.removeAt(0);
    });
  }

  void _parsePm(Frame frame) {
    final data = EnvPmData.parse(frame.srcAddr, frame.data);
    if (data == null || !mounted) return;
    setState(() {
      _hasData = true;
      _pm25 = data.pm25;
    });
  }

  void _parseUv(Frame frame) {
    final data = EnvUvData.parse(frame.srcAddr, frame.data);
    if (data == null || !mounted) return;
    setState(() {
      _hasData = true;
      _uvIndex = data.uvIndex;
    });
  }

  void _parsePressure(Frame frame) {
    final data = EnvPressureData.parse(frame.srcAddr, frame.data);
    if (data == null || !mounted) return;
    setState(() {
      _hasData = true;
      _pressurePa = data.pressurePa;
    });
  }

  void _requestSensorData() {
    final frame = FrameBuilder.sensorRead(FrameConstants.groupEnv);
    switch (ref.read(activeTransportProvider)) {
      case TransportType.http:
        ref.read(httpTransportProvider).sendFrame(frame);
        break;
      case TransportType.mqtt:
        ref.read(mqttTransportProvider).sendFrame(frame);
        break;
      case TransportType.ble:
      case null:
        ref.read(bleServiceProvider).sendFrame(frame);
        break;
    }
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('环境监测'),
        actions: [
          IconButton(
            icon: const Icon(Icons.refresh),
            onPressed: _requestSensorData,
          ),
        ],
      ),
      body: ListView(
        padding: const EdgeInsets.all(16),
        children: [
          _nodeState(),
          const SizedBox(height: 16),
          GridView.count(
            crossAxisCount: 2,
            mainAxisSpacing: 12,
            crossAxisSpacing: 12,
            shrinkWrap: true,
            physics: const NeverScrollableScrollPhysics(),
            childAspectRatio: 1.3,
            children: [
              _sensorCard(
                Icons.thermostat,
                '温度',
                '${_temperature.toStringAsFixed(1)} °C',
                const Color(0xFFFF453A),
              ),
              _sensorCard(
                Icons.water_drop,
                '湿度',
                '${_humidity.toStringAsFixed(1)} %',
                const Color(0xFF0A84FF),
              ),
              _sensorCard(
                Icons.light_mode,
                '光照',
                '$_lightLux lux',
                const Color(0xFFFFD60A),
              ),
              _sensorCard(
                Icons.blur_on,
                'PM2.5',
                '$_pm25 μg/m³',
                const Color(0xFFFF9F0A),
              ),
              _sensorCard(
                Icons.wb_sunny,
                '紫外线',
                'UV $_uvIndex',
                const Color(0xFFFF375F),
              ),
              _sensorCard(
                Icons.compress,
                '气压',
                _pressurePa == 0
                    ? '-- hPa'
                    : '${(_pressurePa / 100).round()} hPa',
                const Color(0xFF64D2FF),
              ),
            ],
          ),
          const SizedBox(height: 24),
          const Text('温度历史', style: TextStyle(fontWeight: FontWeight.w600)),
          const SizedBox(height: 8),
          _lineChart(_tempHistory, const Color(0xFFFF453A)),
          const SizedBox(height: 16),
          const Text('湿度历史', style: TextStyle(fontWeight: FontWeight.w600)),
          const SizedBox(height: 8),
          _lineChart(_humiHistory, const Color(0xFF0A84FF)),
        ],
      ),
    );
  }

  Widget _nodeState() {
    return Row(
      children: [
        Icon(
          _hasData ? Icons.check_circle : Icons.hourglass_empty,
          size: 14,
          color: _hasData ? Colors.green : Colors.grey,
        ),
        const SizedBox(width: 6),
        Text(
          _hasData ? '环境节点在线' : '等待数据...',
          style: TextStyle(
            color: _hasData ? Colors.green : Colors.grey,
            fontSize: 12,
          ),
        ),
      ],
    );
  }

  Widget _lineChart(List<double> values, Color color) {
    return SizedBox(
      height: 180,
      child: LineChart(
        LineChartData(
          gridData: const FlGridData(show: false),
          titlesData: const FlTitlesData(show: false),
          borderData: FlBorderData(show: false),
          lineTouchData: const LineTouchData(enabled: false),
          lineBarsData: [
            LineChartBarData(
              spots: values
                  .asMap()
                  .entries
                  .map((e) => FlSpot(e.key.toDouble(), e.value))
                  .toList(),
              isCurved: true,
              color: color,
              barWidth: 2,
              isStrokeCapRound: true,
              dotData: const FlDotData(show: false),
              belowBarData: BarAreaData(
                show: true,
                color: color.withValues(alpha: 0.15),
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _sensorCard(IconData icon, String label, String value, Color color) {
    return Container(
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: color.withValues(alpha: 0.1),
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: color.withValues(alpha: 0.2)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        mainAxisAlignment: MainAxisAlignment.center,
        children: [
          Icon(icon, color: color, size: 24),
          const SizedBox(height: 8),
          Text(
            label,
            style: TextStyle(color: color.withValues(alpha: 0.7), fontSize: 12),
          ),
          const SizedBox(height: 4),
          Text(
            value,
            style: TextStyle(
              color: color,
              fontSize: 16,
              fontWeight: FontWeight.w700,
            ),
          ),
        ],
      ),
    );
  }
}
