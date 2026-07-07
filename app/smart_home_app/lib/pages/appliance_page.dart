import 'package:flutter/material.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';

import '../models/frame.dart';
import '../pages/home_page.dart';
import '../services/transport.dart';

class AppliancePage extends ConsumerStatefulWidget {
  const AppliancePage({super.key});

  @override
  ConsumerState<AppliancePage> createState() => _AppliancePageState();
}

class _AppliancePageState extends ConsumerState<AppliancePage> {
  static const int _targetAddr = FrameConstants.groupAppliance;
  final List<bool> _relayState = [false, false, false, false];
  int _irSlotMask = 0;
  bool _hasState = false;

  @override
  void initState() {
    super.initState();
    ref.read(bleServiceProvider).frameStream.listen(_handleFrame);
    ref.read(httpTransportProvider).frameStream.listen(_handleFrame);
    ref.read(mqttTransportProvider).frameStream.listen(_handleFrame);
  }

  void _handleFrame(Frame frame) {
    if (frame.cmd == UpCmd.relayStateReport.value) {
      _parseRelayState(frame);
    }
  }

  void _parseRelayState(Frame frame) {
    if (!mounted) return;
    final state = RelayState.parse(frame.srcAddr, frame.data);
    if (state == null) return;
    setState(() {
      _hasState = true;
      for (var i = 0; i < 4; i++) {
        _relayState[i] = (state.relayMask & (1 << i)) != 0;
      }
      _irSlotMask = state.irSlotMask;
    });
  }

  void _sendCmd(Frame frame) {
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

  void _toggleRelay(int channel, bool on) {
    _sendCmd(FrameBuilder.relayCtrl(_targetAddr, channel, on));
    setState(() => _relayState[channel - 1] = on);
  }

  void _startIrLearn(int slot) {
    _sendCmd(FrameBuilder.irLearn(_targetAddr, slot));
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text('红外学习已开始：槽位 ${slot + 1}，请按遥控器按钮'),
        duration: const Duration(seconds: 5),
      ),
    );
  }

  void _sendLearnedIr(int slot) {
    _sendCmd(FrameBuilder.irSendLearned(_targetAddr, slot));
    ScaffoldMessenger.of(
      context,
    ).showSnackBar(SnackBar(content: Text('已发送红外槽位 ${slot + 1}')));
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('家电控制'),
        actions: [
          if (_hasState)
            Padding(
              padding: const EdgeInsets.only(right: 12),
              child: Center(
                child: Text(
                  '红外槽位 ${_irSlotMask.toRadixString(2).padLeft(4, '0')}',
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
          const Text(
            '继电器',
            style: TextStyle(fontSize: 18, fontWeight: FontWeight.w600),
          ),
          const SizedBox(height: 12),
          ...List.generate(4, (i) => _relayCard(i + 1, _relayState[i])),
          const SizedBox(height: 32),
          const Text(
            '红外遥控',
            style: TextStyle(fontSize: 18, fontWeight: FontWeight.w600),
          ),
          const SizedBox(height: 8),
          Text(
            '已学习槽位 ${_formatSlotMask(_irSlotMask)}',
            style: const TextStyle(fontSize: 12, color: Colors.grey),
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            children: List.generate(
              IrConfig.maxSlot,
              (i) => _irSlotButton('槽位 ${i + 1}', i),
            ),
          ),
          const SizedBox(height: 24),
          const Text(
            '红外学习',
            style: TextStyle(fontSize: 18, fontWeight: FontWeight.w600),
          ),
          const SizedBox(height: 12),
          Wrap(
            spacing: 8,
            runSpacing: 8,
            children: List.generate(IrConfig.maxSlot, (i) {
              final learned = (_irSlotMask & (1 << i)) != 0;
              return OutlinedButton.icon(
                onPressed: () => _startIrLearn(i),
                icon: Icon(
                  learned ? Icons.check_circle : Icons.radio_button_unchecked,
                  size: 18,
                  color: learned ? Colors.green : null,
                ),
                label: Text(
                  '学习槽位 ${i + 1}',
                  style: const TextStyle(fontSize: 12),
                ),
              );
            }),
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
          _hasState ? '家电节点在线' : '等待节点...',
          style: TextStyle(
            color: _hasState ? Colors.green : Colors.grey,
            fontSize: 12,
          ),
        ),
      ],
    );
  }

  String _formatSlotMask(int mask) {
    final slots = <String>[];
    for (var i = 0; i < IrConfig.maxSlot; i++) {
      slots.add((mask & (1 << i)) != 0 ? 'S${i + 1} 已学' : 'S${i + 1} 空');
    }
    return slots.join('  ');
  }

  Widget _relayCard(int channel, bool isOn) {
    const labels = ['继电器 1', '继电器 2', '继电器 3', '继电器 4'];
    const icons = [
      Icons.lightbulb,
      Icons.living,
      Icons.computer,
      Icons.speaker,
    ];

    return Card(
      margin: const EdgeInsets.only(bottom: 8),
      child: ListTile(
        leading: Icon(
          icons[channel - 1],
          color: isOn ? Colors.amber : Colors.grey,
        ),
        title: Text(labels[channel - 1]),
        subtitle: Text(
          isOn ? '开' : '关',
          style: TextStyle(
            color: isOn ? Colors.green : Colors.red,
            fontWeight: FontWeight.w600,
          ),
        ),
        trailing: Switch(
          value: isOn,
          onChanged: (val) => _toggleRelay(channel, val),
        ),
      ),
    );
  }

  Widget _irSlotButton(String label, int slot) {
    final learned = (_irSlotMask & (1 << slot)) != 0;
    return ActionChip(
      avatar: Icon(
        learned ? Icons.play_arrow : Icons.block,
        size: 18,
        color: learned ? Colors.green : Colors.grey,
      ),
      label: Text(
        label + (learned ? ' 发送' : ' 空'),
        style: TextStyle(fontSize: 12, color: learned ? null : Colors.grey),
      ),
      onPressed: learned ? () => _sendLearnedIr(slot) : null,
    );
  }
}
