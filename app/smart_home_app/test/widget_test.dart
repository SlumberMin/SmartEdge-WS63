// This is a basic Flutter widget test for SmartHomeApp.

import 'package:flutter_test/flutter_test.dart';
import 'package:flutter_riverpod/flutter_riverpod.dart';
import 'package:smart_home_app/app.dart';

void main() {
  testWidgets('App renders home page', (WidgetTester tester) async {
    await tester.pumpWidget(
      const ProviderScope(child: SmartHomeApp()),
    );

    // Verify the home page renders
    expect(find.text('SmartEdge 智能家居'), findsOneWidget);
  });
}
