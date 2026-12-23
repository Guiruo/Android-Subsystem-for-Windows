import 'dart:async';
import 'dart:math' as math;
import 'package:flutter/material.dart' hide ThemeData, ColorScheme;
import 'package:prism_ui/prism_ui.dart' as prism;

const paper = Color(0xFFF6EFE1), card = Color(0xFFFFFDF6), ink = Color(0xFF26352C),
    inkSoft = Color(0xFF5C6A5E), pine = Color(0xFF1E4D38), red = Color(0xFFB0303C),
    gold = Color(0xFFB8862F), line = Color(0xFFDDD0B4);

void main() => runApp(const ChristmasApp());

class ChristmasApp extends StatelessWidget {
  const ChristmasApp({super.key});
  @override
  Widget build(BuildContext context) => prism.PrismApp(
        title: '圣诞快乐',
        debugShowCheckedModeBanner: false,
        themeMode: ThemeMode.light,
        theme: prism.ThemeData(brightness: Brightness.light),
        darkTheme: prism.ThemeData(brightness: Brightness.light),
        liquidGlass: prism.LiquidGlassQuality.standard,
        home: const Material(color: paper, child: Home()),
      );
}

const _home = prism.Glyph([prism.GlyphPath('M4 11 L12 4 L20 11 M6.5 9.5 V20 H17.5 V9.5')]);
const _mail = prism.Glyph([prism.GlyphBox(3.5, 6, 20.5, 18, 2), prism.GlyphPath('M4 7 L12 13 L20 7')]);
const _tree = prism.Glyph([prism.GlyphPath('M12 3 L17 10 H14.5 L19 16 H5 L9.5 10 H7 Z M12 16 V21')]);
const _photo = prism.Glyph([prism.GlyphBox(3.5, 5, 20.5, 19, 2), prism.GlyphCircle(8.5, 10, 1.6), prism.GlyphPath('M4 18 L10 12 L14 15.5 L17 13 L20 16')]);
const _gift = prism.Glyph([prism.GlyphBox(4, 10, 20, 20, 1.5), prism.GlyphPath('M12 10 V20 M3 10 H21 M12 10 C8 10 6.5 5.5 9 4.5 C11.5 3.5 12 7 12 10 C12 7 12.5 3.5 15 4.5 C17.5 5.5 16 10 12 10')]);

class Home extends StatefulWidget {
  const Home({super.key});
  @override
  State<Home> createState() => _HomeState();
}

class _HomeState extends State<Home> {
  int index = 0;
  bool heavySnow = false;
  @override
  Widget build(BuildContext context) {
    final pages = [
      HomePage(onLetter: () => setState(() => index = 1),
          onSnow: () => setState(() => heavySnow = !heavySnow), heavy: heavySnow),
      const LetterPage(),
      const TreePage(),
      const FramesPage(),
      const GiftsPage(),
    ];
    return Stack(children: [
      Positioned.fill(child: AnimatedSwitcher(
          duration: const Duration(milliseconds: 280),
          child: KeyedSubtree(key: ValueKey(index), child: pages[index]))),
      Positioned.fill(child: IgnorePointer(child: Snow(heavy: heavySnow))),
      Positioned(left: 0, right: 0, bottom: 0, child: prism.NavigationDock(
        destinations: const [
          prism.NavigationDockDestination(glyph: _home, label: '首页'),
          prism.NavigationDockDestination(glyph: _mail, label: '情书'),
          prism.NavigationDockDestination(glyph: _tree, label: '圣诞树'),
          prism.NavigationDockDestination(glyph: _photo, label: '相框'),
          prism.NavigationDockDestination(glyph: _gift, label: '礼物'),
        ],
        selectedIndex: index,
        onSelected: (i) => setState(() => index = i),
      )),
    ]);
  }
}

Widget page(List<Widget> children) => ListView(
    padding: const EdgeInsets.fromLTRB(22, 54, 22, 130), children: children);

TextStyle ts(double s, {Color c = ink, FontWeight w = FontWeight.normal, double h = 1.6}) =>
    TextStyle(fontSize: s, color: c, fontWeight: w, height: h, fontFamily: 'serif');

Widget btn(String label, VoidCallback onTap, {bool primary = false}) => Padding(
    padding: const EdgeInsets.symmetric(vertical: 6),
    child: GestureDetector(onTap: onTap, child: Container(
      padding: const EdgeInsets.symmetric(horizontal: 22, vertical: 13),
      decoration: BoxDecoration(color: primary ? red : card,
          borderRadius: BorderRadius.circular(999),
          border: Border.all(color: primary ? red : line)),
      child: Text(label, textAlign: TextAlign.center,
          style: ts(15, c: primary ? Colors.white : pine, w: FontWeight.w600, h: 1.2)),
    )));

Widget box(List<Widget> children) => Container(
    margin: const EdgeInsets.symmetric(vertical: 10), padding: const EdgeInsets.all(20),
    decoration: BoxDecoration(color: card, borderRadius: BorderRadius.circular(20),
        border: Border.all(color: line),
        boxShadow: const [BoxShadow(color: Color(0x245A4014), blurRadius: 30, offset: Offset(0, 12))]),
    child: Column(crossAxisAlignment: CrossAxisAlignment.stretch, children: children));

Widget head(String no, String title) => Padding(padding: const EdgeInsets.only(bottom: 8),
    child: Row(children: [Text(no, style: ts(13, c: gold, w: FontWeight.w700)),
      const SizedBox(width: 10), Text(title, style: ts(26, c: pine, w: FontWeight.w700, h: 1.2))]));

class HomePage extends StatefulWidget {
  const HomePage({super.key, required this.onLetter, required this.onSnow, required this.heavy});
  final VoidCallback onLetter, onSnow; final bool heavy;
  @override State<HomePage> createState() => _HomePageState();
}
class _HomePageState extends State<HomePage> {
  Timer? t; bool playing = false;
  @override void initState() { super.initState(); t = Timer.periodic(const Duration(seconds: 1), (_) => setState(() {})); }
  @override void dispose() { t?.cancel(); super.dispose(); }
  @override Widget build(BuildContext context) {
    final now = DateTime.now();
    final days = DateTime(now.year, now.month, now.day).difference(DateTime(2026, 2, 7)).inDays;
    var xmas = DateTime(now.year, 12, 25);
    if (now.isAfter(xmas.add(const Duration(days: 1)))) xmas = DateTime(now.year + 1, 12, 25);
    final left = xmas.difference(now);
    String p(int v) => v.toString().padLeft(2, '0');
    return page([
      Text('DEC 25 · 圣诞', style: ts(13, c: gold, w: FontWeight.w700)),
      const SizedBox(height: 10),
      Text('圣诞快乐，\n我的老婆', style: ts(44, c: pine, w: FontWeight.w800, h: 1.25)),
      Text('Merry Christmas, my love.', style: ts(16, c: red)),
      const SizedBox(height: 16),
      ClipRRect(borderRadius: BorderRadius.circular(22),
          child: Image.asset('assets/img/hero.webp', fit: BoxFit.cover)),
      const SizedBox(height: 18),
      Text('雪会落在窗台上，彩灯会亮在树梢上，而我把一整年的喜欢，都藏进了这个小小的软件里。', style: ts(16.5)),
      Text('信、礼物、许愿，还有一棵等你来装饰的圣诞树——小孩子才做选择，这次全都给你。', style: ts(16.5)),
      box([Text('❤ 我们在一起的第', textAlign: TextAlign.center, style: ts(15, c: inkSoft)),
        Text('$days 天', textAlign: TextAlign.center, style: ts(42, c: red, w: FontWeight.w800, h: 1.2)),
        Text('从 2026 年 2 月 7 日开始数', textAlign: TextAlign.center, style: ts(13, c: inkSoft))]),
      btn('拆开我的信', widget.onLetter, primary: true),
      btn(playing ? '♪ 正在播放《铃儿响叮当》' : '♪ 播放《铃儿响叮当》',
          () => setState(() => playing = !playing)),
      btn(widget.heavy ? '雪小一点' : '让雪下大一点', widget.onSnow),
      box([Text('距离圣诞还有', textAlign: TextAlign.center, style: ts(15, c: inkSoft)),
        Text('${left.inDays} 天 ${p(left.inHours % 24)} 时 ${p(left.inMinutes % 60)} 分 ${p(left.inSeconds % 60)} 秒',
            textAlign: TextAlign.center, style: ts(24, c: pine, w: FontWeight.w700))]),
    ]);
  }
}

class LetterPage extends StatefulWidget {
  const LetterPage({super.key});
  @override State<LetterPage> createState() => _LetterPageState();
}
class _LetterPageState extends State<LetterPage> {
  bool open = false;
  @override Widget build(BuildContext context) => page([
    head('No. 01', '一封圣诞信'),
    Text('有些话当面说会脸红，那就写下来，封进信封里。点一下火漆印，慢慢看。', style: ts(16)),
    const SizedBox(height: 12),
    ClipRRect(borderRadius: BorderRadius.circular(22),
        child: Image.asset('assets/img/street.webp', fit: BoxFit.cover)),
    if (!open) box([
      Text('A LETTER FOR YOU', textAlign: TextAlign.center, style: ts(12, c: gold, w: FontWeight.w700)),
      Text('给老婆 · 亲启', textAlign: TextAlign.center, style: ts(24, c: pine, w: FontWeight.w700)),
      Text('寄自 · 老公：归若', textAlign: TextAlign.center, style: ts(14, c: inkSoft)),
      const SizedBox(height: 14),
      Center(child: GestureDetector(onTap: () => setState(() => open = true),
        child: Container(width: 76, height: 76, alignment: Alignment.center,
          decoration: const BoxDecoration(color: red, shape: BoxShape.circle),
          child: Text('拆', style: ts(28, c: Colors.white, w: FontWeight.w700, h: 1))))),
      Text('点一下火漆印，拆开看看', textAlign: TextAlign.center, style: ts(13, c: inkSoft)),
    ]) else box([
      Text('亲爱的老婆：\n\n圣诞快乐。\n\n这一年好像过得特别快，快到很多话还没来得及说，就已经站在年末了。可只要想到你，那些平平无奇的日子，好像都被偷偷镀上了一层光。\n\n我不太会讲漂亮话，只会把喜欢做成具体的小事：天冷时提醒你加衣，好吃的先想到你，看到好看的晚霞，第一反应是拍下来发给你。\n\n圣诞老人负责把礼物塞进袜子，我负责把往后的每一个冬天，都陪你过完。\n\n愿你今年许的愿都实现，愿明年我们还一起看雪。\n\n—— 永远爱你的老公：归若 · 圣诞前夜', style: ts(16.5, h: 1.9)),
    ]),
  ]);
}

class TreePage extends StatefulWidget {
  const TreePage({super.key});
  @override State<TreePage> createState() => _TreePageState();
}
class _TreePageState extends State<TreePage> {
  double angle = 0; int balls = 0; bool lights = false;
  final wishes = <String>[]; final ctrl = TextEditingController();
  @override Widget build(BuildContext context) => page([
    head('No. 02', '一起装饰圣诞树'),
    Text('拖动就能转着看这棵树，轻点树身挂一颗发光彩球，再把心愿写下来——它会变成一颗小星星，挂上树梢。', style: ts(16)),
    const SizedBox(height: 12),
    GestureDetector(
      onHorizontalDragUpdate: (d) => setState(() => angle += d.delta.dx * 0.02),
      onTap: () => setState(() => balls++),
      child: Container(height: 460, decoration: BoxDecoration(
          color: const Color(0xFF143627), borderRadius: BorderRadius.circular(24)),
        child: CustomPaint(painter: TreePainter(angle, balls, lights, wishes.length),
            child: const SizedBox.expand())),
    ),
    Text('拖动环视 · 轻点挂球 · 已挂 $balls 颗', textAlign: TextAlign.center, style: ts(13, c: inkSoft)),
    btn(lights ? '熄灭彩灯' : '点亮彩灯', () => setState(() => lights = !lights)),
    btn('摘下重挂', () => setState(() => balls = 0)),
    box([Text('把心愿挂上树', style: ts(20, c: pine, w: FontWeight.w700)),
      Text('写下今年最想实现的一件事，或者一句想对我说的话。写多少都可以，树够大。', style: ts(15)),
      TextField(controller: ctrl, maxLines: 3,
          decoration: const InputDecoration(hintText: '写下你的心愿…')),
      btn('挂上去', () { if (ctrl.text.trim().isNotEmpty) {
        setState(() => wishes.add(ctrl.text.trim())); ctrl.clear(); } }, primary: true),
      if (wishes.isEmpty) Text('树下还空着，等你的第一个心愿。', style: ts(14, c: inkSoft))
      else for (final w in wishes) Text('★ $w', style: ts(15, c: gold)),
    ]),
    Text('小提示：彩球挂满 12 颗、彩灯也点亮的时候，树顶会为你闪一下。', style: ts(13, c: inkSoft)),
  ]);
}

class TreePainter extends CustomPainter {
  TreePainter(this.angle, this.balls, this.lights, this.wishes);
  final double angle; final int balls; final bool lights; final int wishes;
  @override void paint(Canvas c, Size s) {
    final rnd = math.Random(7);
    final cx = s.width / 2, top = 50.0, bottom = s.height - 60;
    for (int i = 0; i < 2600; i++) {
      final t = rnd.nextDouble();
      final y = top + t * (bottom - top);
      final r = 12 + t * (s.width * 0.36);
      final a = rnd.nextDouble() * math.pi * 2 + angle;
      final x = cx + math.cos(a) * r * rnd.nextDouble();
      final depth = (math.sin(a) + 1) / 2;
      c.drawCircle(Offset(x, y), 1.6 + depth * 1.8,
          Paint()..color = Color.lerp(const Color(0xFF1E4D38), const Color(0xFF7FC79B), depth)!);
    }
    final colors = [red, gold, const Color(0xFF7FB6D9), const Color(0xFFF2A7BB)];
    for (int i = 0; i < balls; i++) {
      final t = (i * 0.37) % 0.9 + 0.08;
      final y = top + t * (bottom - top);
      final x = cx + math.cos(i * 2.4 + angle) * (10 + t * s.width * 0.3);
      c.drawCircle(Offset(x, y), 7, Paint()..color = colors[i % 4]);
      c.drawCircle(Offset(x - 2, y - 2), 2, Paint()..color = Colors.white70);
    }
    if (lights) for (int i = 0; i < 90; i++) {
      final t = rnd.nextDouble(), y = top + t * (bottom - top);
      final x = cx + math.cos(rnd.nextDouble() * 6.28 + angle) * t * s.width * 0.34;
      c.drawCircle(Offset(x, y), 2.4, Paint()..color = const Color(0xFFFFE29A));
    }
    final star = Paint()..color = const Color(0xFFFFD76A);
    c.drawCircle(Offset(cx, top - 14), (balls >= 12 && lights) ? 13 : 9, star);
    for (int i = 0; i < wishes; i++)
      c.drawCircle(Offset(cx + math.cos(i * 1.7 + angle) * 70, top + 60 + i * 34), 5, star);
    final tp = TextPainter(text: const TextSpan(text: 'Merry Christmas!',
        style: TextStyle(color: Color(0xFFF6EFE1), fontSize: 20, fontFamily: 'serif')),
        textDirection: TextDirection.ltr)..layout();
    tp.paint(c, Offset(cx - tp.width / 2, s.height - 42));
  }
  @override bool shouldRepaint(TreePainter o) =>
      angle != o.angle || balls != o.balls || lights != o.lights || wishes != o.wishes;
}

class FramesPage extends StatelessWidget {
  const FramesPage({super.key});
  @override Widget build(BuildContext context) {
    const imgs = ['hero', 'ornament', 'gifts', 'street'];
    return page([
      head('No. 03', '树上的相框'),
      Text('圣诞树上挂着 14 个相框，平时只看得到封面，照片藏在后面，点开才看得到。', style: ts(16)),
      const SizedBox(height: 12),
      GridView.builder(shrinkWrap: true, physics: const NeverScrollableScrollPhysics(),
        gridDelegate: const SliverGridDelegateWithFixedCrossAxisCount(
            crossAxisCount: 2, mainAxisSpacing: 14, crossAxisSpacing: 14, childAspectRatio: 0.82),
        itemCount: 14,
        itemBuilder: (_, i) => GestureDetector(
          onTap: () => showDialog<void>(context: context, builder: (_) => Dialog(
            child: Column(mainAxisSize: MainAxisSize.min, children: [
              Image.asset('assets/img/${imgs[i % 4]}.webp', fit: BoxFit.cover),
              Padding(padding: const EdgeInsets.all(14),
                child: Text('相框 ${i + 1} · 把我们的照片放进来吧', style: ts(15))),
            ]))),
          child: Container(padding: const EdgeInsets.all(8),
            decoration: BoxDecoration(color: card, borderRadius: BorderRadius.circular(14),
                border: Border.all(color: gold)),
            child: Column(children: [
              Expanded(child: ClipRRect(borderRadius: BorderRadius.circular(8),
                  child: Image.asset('assets/img/${imgs[i % 4]}.webp', fit: BoxFit.cover))),
              Text('相框 ${i + 1}', style: ts(13, c: inkSoft)),
            ])))),
      Text('照片只存在这台手机里，不会上传到任何地方。', style: ts(13, c: inkSoft)),
    ]);
  }
}

class GiftsPage extends StatefulWidget {
  const GiftsPage({super.key});
  @override State<GiftsPage> createState() => _GiftsPageState();
}
class _GiftsPageState extends State<GiftsPage> {
  final opened = <int>{}; int note = 0; bool heart = false;
  static const gifts = [
    ('红色的那份', '裹得最严实，晃一晃还有轻轻的响声。', '拥抱券 · 不限次数'),
    ('绿色的那份', '带着松针的香气，像刚从雪地里抱回来。', '热可可券 · 加棉花糖'),
    ('金色的那份', '最轻的一份，却是我想了最久的。', '陪你做任何事券 · 一整天'),
  ];
  static const notes = [
    '冬天再冷，只要想到你，心里就先一步回暖了。', '圣诞老人一年只来一次，我想天天都在你身边。',
    '你笑起来的样子，是我见过最好看的彩灯。', '雪落下来的时候，我第一个想分享的人是你。',
    '不用许愿了——我最大的愿望，已经在身边了。', '热可可要加棉花糖，喜欢你要加一辈子。',
    '世界那么大，圣诞夜只想和你挤在同一条毯子里。', '明年、后年、很多年后，圣诞树下还要是我们。',
  ];
  @override Widget build(BuildContext context) => page([
    head('No. 04', '三份小礼物'),
    Text('真正的礼物要当面给，这三份先放在这个软件里——每拆开一份，就多一张可以随时向我兑换的券。', style: ts(16)),
    ClipRRect(borderRadius: BorderRadius.circular(22),
        child: Image.asset('assets/img/gifts.webp', fit: BoxFit.cover)),
    for (int i = 0; i < 3; i++)
      GestureDetector(onTap: () => setState(() => opened.add(i)), child: box([
        Text('🎀 ${gifts[i].$1}', style: ts(20, c: pine, w: FontWeight.w700)),
        Text(gifts[i].$2, style: ts(15)),
        if (opened.contains(i))
          Text(gifts[i].$3, textAlign: TextAlign.center,
              style: ts(22, c: red, w: FontWeight.w800))
        else Text('点 一 点 拆 开', textAlign: TextAlign.center, style: ts(14, c: gold)),
      ])),
    head('No. 05', '冬日小纸条'),
    Text('写给你的话，一次只给一张。点下面的按钮，抽下一张——抽到哪句，哪句就是今天的真心话。', style: ts(16)),
    box([Text('NOTE · ${(note + 1).toString().padLeft(2, '0')} / 08',
          style: ts(12, c: gold, w: FontWeight.w700)),
      Text(notes[note], style: ts(19, h: 1.8))]),
    btn('抽一张小纸条', () => setState(() => note = (note + 1) % notes.length), primary: true),
    const SizedBox(height: 24),
    Text('And one last thing —\n今年圣诞，最想见的人是你；\n往后每个冬天，也是你。',
        textAlign: TextAlign.center, style: ts(22, c: pine, w: FontWeight.w700, h: 1.7)),
    Text('雪会停，彩灯会收起来，礼物会被拆完。但只要你点开这个软件，我的喜欢就还在原地，亮着灯，等你。',
        textAlign: TextAlign.center, style: ts(15)),
    btn(heart ? '❤ 已收下' : '收下我的心意 ❤', () => setState(() => heart = true), primary: true),
    Text('—— 永远爱你的老公：归若\nMERRY CHRISTMAS · 圣诞快乐\n为老婆而作 · 愿你岁岁平安，年年有我',
        textAlign: TextAlign.center, style: ts(13, c: inkSoft)),
  ]);
}

class Snow extends StatefulWidget {
  const Snow({super.key, required this.heavy});
  final bool heavy;
  @override State<Snow> createState() => _SnowState();
}
class _SnowState extends State<Snow> with SingleTickerProviderStateMixin {
  late final AnimationController c =
      AnimationController(vsync: this, duration: const Duration(seconds: 60))..repeat();
  @override void dispose() { c.dispose(); super.dispose(); }
  @override Widget build(BuildContext context) => AnimatedBuilder(
      animation: c, builder: (_, __) => CustomPaint(
          painter: SnowPainter(c.value, widget.heavy ? 280 : 95),
          child: const SizedBox.expand()));
}

class SnowPainter extends CustomPainter {
  SnowPainter(this.t, this.count);
  final double t; final int count;
  @override void paint(Canvas c, Size s) {
    final rnd = math.Random(42);
    final paint = Paint()..color = const Color(0xFF9CC8E8).withValues(alpha: 0.85)
      ..strokeWidth = 1.4..strokeCap = StrokeCap.round;
    for (int i = 0; i < count; i++) {
      final x0 = rnd.nextDouble(), y0 = rnd.nextDouble(),
          speed = 0.5 + rnd.nextDouble(), size = 2.2 + rnd.nextDouble() * 2.6;
      final y = ((y0 + t * speed) % 1.0) * s.height;
      final x = x0 * s.width + math.sin((t * 6.28 * speed) + i) * 14;
      for (int k = 0; k < 3; k++) {
        final a = k * math.pi / 3;
        c.drawLine(Offset(x - math.cos(a) * size, y - math.sin(a) * size),
            Offset(x + math.cos(a) * size, y + math.sin(a) * size), paint);
      }
    }
  }
  @override bool shouldRepaint(SnowPainter o) => t != o.t || count != o.count;
}
