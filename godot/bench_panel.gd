# The test bench's panel, as the game's own (ui/panel_test.cpp testPanel): the gun's state and what to do about it,
# muzzle loading, energy weapons' heat, details, speed and slow motion, the reliability test, bench conditions, the keys.
# It reads PolyGunBench.panel_state() a few times a second and calls the bench's own functions.
extends PanelContainer

const ORANGE := Color(0.93, 0.48, 0.13)
const GOOD := Color(0.45, 0.85, 0.45)
const WARN := Color(1.0, 0.78, 0.3)
const BAD := Color(1.0, 0.36, 0.3)
const DIM := Color(0.6, 0.62, 0.66)

var bench: PolyGunBench
var main_node: Node   # (main.gd: opening blueprints, the examples, the toast)
var release_held := false

var _col: VBoxContainer
var _name: Label
var _cheats: Label
var _head: Label
var _advice: Label
var _simple_btn: Button
var _line: Label
var _selector: Label
var _barrel: Label
var _cool_btn: Button
# muzzle loading
var _muzzle: VBoxContainer
var _bores: Label
var _cock: Label
var _load_bar: ProgressBar
var _load_doing: Label
var _load_more: Label
var _stop_load: Button
var _grains: SpinBox
var _cock_btn: Button
var _bore_pick: OptionButton
var _grains_for := -1
# energy weapons
var _energy: VBoxContainer
var _eheat: ProgressBar
var _eheat_text: Label
var _efizz: Label
var _ecool: Button
var _ehelp: Label
# the rest
var _gun_only: Array[Control] = []
var _details: Label
var _rel_rounds: OptionButton
var _rel_run: Button
var _rel_bar: ProgressBar
var _rel_stop: Button
var _rel_busy: HBoxContainer
var _rel_idle: VBoxContainer
var _hand_btn: Button
var _hand_box: VBoxContainer
var _hand_bar: ProgressBar
var _rel_text: RichTextLabel
var _rel_simple: Button
var _hand_slider: HSlider
var _hand_val: Label
var _topup_one: Button
var _mag_row: HBoxContainer
var _topup_all: Button
var _bench_round: Button
var _t := 0.0
var _loading := false   # (setting the controls from the saved file: don't save back meanwhile)
var _slow_box: VBoxContainer
var _how_slow: OptionButton
var _slow_ms: HSlider
var _slow_ms_l: Label
var _slow_on: CheckBox
var _speed: OptionButton

const SPEEDS := [1.0, 0.5, 0.25, 0.1]
const SLOWS := [0.25, 0.1, 0.05, 0.02, 0.01]
const COUNTS := [25, 50, 100, 200]

func setup(b: PolyGunBench, m: Node) -> void:
	bench = b
	main_node = m
	var sb := StyleBoxFlat.new()
	sb.bg_color = Color(0.08, 0.09, 0.11, 0.9)
	sb.border_color = ORANGE
	sb.border_width_left = 3
	sb.content_margin_left = 12; sb.content_margin_right = 10; sb.content_margin_top = 10; sb.content_margin_bottom = 10
	add_theme_stylebox_override("panel", sb)
	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	add_child(scroll)
	_col = VBoxContainer.new()
	_col.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_col.add_theme_constant_override("separation", 5)
	scroll.add_child(_col)
	_build()
	_load_settings()

# ---------------------------------------------------------------- building it
func _label(parent: Control, text := "", color := Color.WHITE, size := 14, wrap := true) -> Label:
	var l := Label.new()
	l.text = text
	if color != Color.WHITE: l.add_theme_color_override("font_color", color)
	l.add_theme_font_size_override("font_size", size)
	if wrap:
		l.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		l.custom_minimum_size.x = 300
	parent.add_child(l)
	return l

func _button(parent: Control, text: String, f: Callable, tip := "") -> Button:
	var b := Button.new()
	b.text = text
	b.focus_mode = Control.FOCUS_NONE
	b.tooltip_text = tip
	b.pressed.connect(f)
	parent.add_child(b)
	return b

func _accent(b: Button) -> Button:
	var s := StyleBoxFlat.new()
	s.bg_color = ORANGE
	s.content_margin_left = 8; s.content_margin_right = 8; s.content_margin_top = 4; s.content_margin_bottom = 4
	b.add_theme_stylebox_override("normal", s)
	var h := s.duplicate() as StyleBoxFlat
	h.bg_color = ORANGE.lightened(0.15)
	b.add_theme_stylebox_override("hover", h)
	b.add_theme_stylebox_override("pressed", h)
	b.add_theme_color_override("font_color", Color.WHITE)
	b.add_theme_color_override("font_hover_color", Color.WHITE)
	return b

func _row(parent: Control) -> HBoxContainer:
	var r := HBoxContainer.new()
	r.add_theme_constant_override("separation", 4)
	parent.add_child(r)
	return r

# A section with a header that folds it, as the game's section()
func _section(title: String, open: bool) -> VBoxContainer:
	var hdr := Button.new()
	hdr.toggle_mode = true
	hdr.button_pressed = open
	hdr.focus_mode = Control.FOCUS_NONE
	hdr.alignment = HORIZONTAL_ALIGNMENT_LEFT
	var s := StyleBoxFlat.new()
	s.bg_color = Color(0.16, 0.17, 0.2)
	s.border_color = ORANGE
	s.border_width_left = 3
	s.content_margin_left = 8; s.content_margin_top = 3; s.content_margin_bottom = 3
	for st in ["normal", "hover", "pressed", "hover_pressed"]:
		hdr.add_theme_stylebox_override(st, s)
	hdr.add_theme_color_override("font_color", Color.WHITE)
	hdr.add_theme_color_override("font_pressed_color", Color.WHITE)
	hdr.add_theme_color_override("font_hover_color", ORANGE)
	hdr.add_theme_color_override("font_hover_pressed_color", ORANGE)
	_col.add_child(hdr)
	var box := VBoxContainer.new()
	box.add_theme_constant_override("separation", 4)
	box.visible = open
	_col.add_child(box)
	var set_text := func(on: bool): hdr.text = ("▾  " if on else "▸  ") + title
	set_text.call(open)
	hdr.toggled.connect(func(on): box.visible = on; set_text.call(on))
	_gun_only.append(hdr)
	_gun_only.append(box)
	return box

func _heading(parent: Control, text: String) -> void:
	var l := _label(parent, text.to_upper(), ORANGE, 13, false)
	l.add_theme_constant_override("outline_size", 0)

func _build() -> void:
	var head := _label(_col, "POLYGUN  ·  TEST BENCH  ·  v" + PolyGunBench.version_text(), ORANGE, 13, false)
	head.tooltip_text = "GDT: the Godot test build"
	_name = _label(_col, "", Color.WHITE, 16)
	var r1 := _row(_col)
	_button(r1, "Open a blueprint...", func(): main_node.open_dialog())
	_button(r1, "Restart", func(): bench.restart(); main_node.say("Fresh and loaded."), "Backspace")
	_button(r1, "Pause", func(): bench.set_running(not bench.is_running()), "P")
	if main_node.args.has("dev"):   # (the examples are kept for testing, not offered to players)
		var ex := OptionButton.new()
		ex.focus_mode = Control.FOCUS_NONE
		ex.add_item("Example...")
		for k in bench.example_keys():
			ex.add_item(k)
		ex.item_selected.connect(func(i): if i > 0: main_node.open_result(bench.load_example(ex.get_item_text(i))))
		r1.add_child(ex)
	_col.add_child(HSeparator.new())

	_cheats = _label(_col, "", Color(1.0, 0.55, 0.3))
	_cheats.tooltip_text = "Not realistic: switch them off in Settings > Cheats."
	_head = _label(_col, "", Color.WHITE, 19)
	_advice = _label(_col, "", DIM, 13)
	_simple_btn = _button(_col, "Use simple feeding for this gun", func(): bench.simple_feeding(),
		"Rounds go straight from the magazine into the chamber once the action is open,\nand empty cases are thrown out: no lips, ramp, extractor or ejector to get right.")
	_line = _label(_col, "", DIM, 13)
	_selector = _label(_col, "", Color.WHITE, 13)
	var br := _row(_col)
	_barrel = _label(br, "", DIM, 13, false)
	_cool_btn = _button(br, "Cool the barrel", func(): bench.cool_barrel())

	# ---- a muzzle loader: what's down each bore, and loading it step by step
	_muzzle = VBoxContainer.new()
	_col.add_child(_muzzle)
	_heading(_muzzle, "Muzzle loading")
	_bore_pick = OptionButton.new()
	_bore_pick.focus_mode = Control.FOCUS_NONE
	_muzzle.add_child(_bore_pick)
	_bores = _label(_muzzle, "", DIM, 13)
	_cock = _label(_muzzle, "", DIM, 13)
	_load_bar = ProgressBar.new()
	_load_bar.max_value = 1.0
	_load_bar.show_percentage = false
	_muzzle.add_child(_load_bar)
	_load_doing = _label(_muzzle, "", Color.WHITE, 13)
	_load_more = _label(_muzzle, "", DIM, 13)
	_stop_load = _button(_muzzle, "Stop loading", func(): bench.muzzle_stop())
	_accent(_button(_muzzle, "Load it  (R)", func(): bench.reload(), "Every step in order: powder, ball, ram, cap (and cock)."))
	_label(_muzzle, "Or one step at a time (mistakes included):", DIM, 13)
	var g := _row(_muzzle)
	_grains = SpinBox.new()
	_grains.min_value = 1; _grains.max_value = 500; _grains.step = 1; _grains.suffix = "gr"
	_grains.custom_minimum_size.x = 100
	g.add_child(_grains)
	_button(g, "Pour powder", func(): _mstep(0), "Down the bore. Poured on top of a ball it sits above it: the ball won't go anywhere.")
	var s1 := _row(_muzzle)
	_button(s1, "Ball", func(): _mstep(1), "Start a ball down the bore (with its patch if it takes one). It has to be rammed home onto the powder.")
	_button(s1, "Paper cartridge", func(): _mstep(2), "Bite it open, pour the powder, ball and paper in after it. Still to be rammed.")
	_button(s1, "Ram", func(): _mstep(3), "The ramrod pushes the ball down onto the powder. Fired with a gap, the barrel can bulge.")
	var s2 := _row(_muzzle)
	_button(s2, "Cap", func(): _mstep(4), "A percussion cap on the nipple. Without one the hammer just clicks.")
	_cock_btn = _button(s2, "Cock", func(): _mstep(5), "Draw the hammer back (B).")
	_button(s2, "Pull the ball", func(): _mstep(6), "Screw a ball puller into a ball stuck down a dry bore and draw everything out (slow).")

	# ---- an energy weapon: its charge, battery and heat
	_energy = VBoxContainer.new()
	_col.add_child(_energy)
	_eheat = ProgressBar.new()
	_eheat.max_value = 1.0
	_eheat.show_percentage = false
	_eheat.custom_minimum_size.y = 20
	_energy.add_child(_eheat)
	_eheat_text = Label.new()
	_eheat_text.add_theme_font_size_override("font_size", 12)
	_eheat_text.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	_eheat_text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	_eheat_text.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	_eheat.add_child(_eheat_text)
	_efizz = _label(_energy, "", DIM, 13)
	_ecool = _button(_energy, "Cool it down (a new one if it melted)", func(): bench.cool_energy())
	_ehelp = _label(_energy, "", DIM, 13)
	_label(_energy, "Take it to the firing range to shoot at targets and NPCs.", DIM, 13)

	# ---- more numbers
	var det := _section("Details", false)
	_details = _label(det, "", Color(0.85, 0.86, 0.88), 13)

	# ---- how fast it runs, and the slow motion after each shot
	var sp := _section("Speed", true)
	var r := _row(sp)
	_label(r, "Speed", Color.WHITE, 14, false).custom_minimum_size.x = 120
	_speed = OptionButton.new()
	_speed.focus_mode = Control.FOCUS_NONE
	for t in ["Real time", "Half speed", "Quarter speed", "One tenth"]:
		_speed.add_item(t)
	_speed.tooltip_text = "How fast the bench runs between shots. The simulation is the same at any speed."
	_speed.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_speed.item_selected.connect(func(i): bench.set_speed(SPEEDS[i]); _save_settings())
	r.add_child(_speed)
	_slow_on = CheckBox.new()
	_slow_on.text = "Slow motion on shots"
	_slow_on.focus_mode = Control.FOCUS_NONE
	_slow_on.tooltip_text = "Slows right down for a moment after every shot, so you can watch the action cycle."
	_slow_on.toggled.connect(func(_on): _apply_slow(); _save_settings())
	sp.add_child(_slow_on)
	_slow_box = VBoxContainer.new()
	sp.add_child(_slow_box)
	var r2 := _row(_slow_box)
	_label(r2, "How slow", Color.WHITE, 14, false).custom_minimum_size.x = 120
	_how_slow = OptionButton.new()
	_how_slow.focus_mode = Control.FOCUS_NONE
	for t in ["1/4", "1/10", "1/20", "1/50", "1/100"]:
		_how_slow.add_item(t)
	_how_slow.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_how_slow.item_selected.connect(func(_i): _apply_slow(); _save_settings())
	r2.add_child(_how_slow)
	var r3 := _row(_slow_box)
	_label(r3, "For how long", Color.WHITE, 14, false).custom_minimum_size.x = 120
	_slow_ms = HSlider.new()
	_slow_ms.min_value = 20; _slow_ms.max_value = 400; _slow_ms.step = 1
	_slow_ms.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_slow_ms.tooltip_text = "Of simulated time after the shot."
	_slow_ms.value_changed.connect(func(_v): _apply_slow())
	_slow_ms.drag_ended.connect(func(_c): _save_settings())
	r3.add_child(_slow_ms)
	_slow_ms_l = _label(r3, "", DIM, 13, false)
	_slow_ms_l.custom_minimum_size.x = 56

	# ---- the reliability test
	var rel := _section("Reliability test", true)
	_rel_busy = HBoxContainer.new()
	rel.add_child(_rel_busy)
	_rel_bar = ProgressBar.new()
	_rel_bar.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_rel_bar.max_value = 1.0
	_rel_busy.add_child(_rel_bar)
	_rel_stop = _button(_rel_busy, "Stop", func(): bench.reliability_stop())
	_rel_idle = VBoxContainer.new()
	rel.add_child(_rel_idle)
	var rr := _row(_rel_idle)
	_rel_rounds = OptionButton.new()
	_rel_rounds.focus_mode = Control.FOCUS_NONE
	for c in COUNTS:
		_rel_rounds.add_item("%d rounds" % c)
	_rel_rounds.item_selected.connect(func(_i): _save_settings())
	rr.add_child(_rel_rounds)
	_rel_run = _button(rr, "Run reliability test", func(): bench.reliability_start(COUNTS[_rel_rounds.selected]),
		"Fires the design over and over with the differences real shooting has: ammunition a little hot\nor weak, a clean or dirty action, a firm or loose grip. Every jam is cleared the way you would\n(rack it, pick out the stuck case) and counted. Runs in the background; your test bench stays live.")
	_hand_btn = _button(_rel_idle, "Test it by hand", func(): bench.hand_record_start(COUNTS[_rel_rounds.selected]),
		"For a gun the automatic test can't work, or to test it your own way: shoot it on the bench yourself.\nLoad, fire, work the action and clear jams by hand; every shot, dry click and jam is counted.\nAfter the number of rounds chosen above (or when you press Done), your shots stand as the test's result.")
	_hand_box = VBoxContainer.new()
	rel.add_child(_hand_box)
	_hand_bar = ProgressBar.new()
	_hand_bar.max_value = 1.0
	_hand_bar.show_percentage = false
	_hand_box.add_child(_hand_bar)
	var hr := _row(_hand_box)
	_button(hr, "Done: use these shots", func(): bench.hand_record_stop(true))
	_button(hr, "Cancel", func(): bench.hand_record_stop(false))
	_rel_text = RichTextLabel.new()
	_rel_text.bbcode_enabled = true
	_rel_text.fit_content = true
	_rel_text.scroll_active = false
	_rel_text.custom_minimum_size.x = 300
	_rel_text.add_theme_font_size_override("normal_font_size", 13)
	rel.add_child(_rel_text)
	_rel_simple = _button(rel, "Use simple feeding for this gun", func(): bench.simple_feeding(),
		"Rounds go straight from the magazine into the chamber once the action is open, and empty cases are thrown out.")

	# ---- bench conditions
	var bn := _section("Bench", false)
	var hr2 := _row(bn)
	_label(hr2, "Hand strength", Color.WHITE, 14, false).custom_minimum_size.x = 120
	_hand_slider = HSlider.new()
	_hand_slider.min_value = 20; _hand_slider.max_value = 600; _hand_slider.step = 1; _hand_slider.value = 250
	_hand_slider.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_hand_slider.tooltip_text = "How hard your hand can push and pull when you work the action. A test condition, like a weak or strong shooter."
	_hand_slider.value_changed.connect(func(v): bench.set_hand_strength(v))
	hr2.add_child(_hand_slider)
	_hand_val = _label(hr2, "250 N", DIM, 13, false)
	_hand_val.custom_minimum_size.x = 56
	_topup_one = _button(bn, "Top up the magazine", func(): bench.top_up())
	_mag_row = _row(bn)
	var rel_btn := _button(_mag_row, "Hold to release magazine", func(): pass)
	rel_btn.button_down.connect(func(): release_held = true)
	rel_btn.button_up.connect(func(): release_held = false)
	_button(_mag_row, "New magazine", func(): bench.new_magazine())
	_topup_all = _button(bn, "Top up magazines", func(): bench.top_up(),
		"Fills every magazine, in the gun and on the bench.\nTo load one round at a time, drag a loose round onto the top of a magazine that's out of the gun.")
	_bench_round = _button(bn, "Put a round on the bench", func(): bench.loose_round())

	# ---- the keys
	var ks := _section("Controls", false)
	_label(ks, "Left-drag any moving part to work it by hand: rack slides, work bolts, pull magazines, pick up rounds. Drag a bolt handle to lift and pull it in one motion. Shift-drag or the wheel moves what you hold across the gun.", DIM, 13)
	_label(ks, "Space  fire          M  magazine release\nR  quick reload       N  new magazine\nL  loose round        P  pause\nBackspace  restart    1-4  your controls\nT  top up magazines   B  work the action\nI  inspect            K  slide release\nJ  selector           X  x-ray\nC  cutaway            V  side view\nF  fit the view       Numpad 1/3/7 views, 5 flat\nRight mouse: turn · Middle: pan · Wheel: zoom", Color.WHITE, 13, false)
	_label(ks, "Drag a loose round onto the top of a magazine that's out of the gun to load it. Spent cases are cleared after 10 seconds, and empty magazines left alone after 30.", DIM, 13)

func _mstep(kind: int) -> void:
	var k := 0
	if _bore_pick.item_count > 0 and _bore_pick.selected >= 0:
		k = _bore_pick.get_item_id(_bore_pick.selected)
	bench.muzzle_step(kind, k, _grains.value)

func _apply_slow() -> void:
	_slow_box.visible = _slow_on.button_pressed
	_slow_ms_l.text = "%d ms" % int(_slow_ms.value)
	bench.set_slow_motion(_slow_on.button_pressed, SLOWS[max(0, _how_slow.selected)], _slow_ms.value)

# ---------------------------------------------------------------- bench settings, kept as the game keeps them
const SETTINGS := "user://bench.cfg"
func _load_settings() -> void:
	_loading = true
	var c := ConfigFile.new()
	c.load(SETTINGS)
	var spd: float = c.get_value("bench", "speed", 1.0)
	var si := 0
	for i in SPEEDS.size():
		if abs(SPEEDS[i] - spd) < 1e-4: si = i
	_speed.select(si)
	bench.set_speed(SPEEDS[si])
	_slow_on.button_pressed = c.get_value("bench", "slow_on_shot", true)
	var ss: float = c.get_value("bench", "slow_speed", 0.02)
	var hi := 3
	for i in SLOWS.size():
		if abs(SLOWS[i] - ss) < 1e-4: hi = i
	_how_slow.select(hi)
	_slow_ms.value = c.get_value("bench", "slow_window_ms", 150.0)
	var rc: int = c.get_value("bench", "rel_rounds", 50)
	_rel_rounds.select(max(0, COUNTS.find(rc)))
	_loading = false
	_apply_slow()
	bench.set_tidy(20.0, 6)   # (Settings: magLife 20 s, maxLooseMags 6)

func _save_settings() -> void:
	if _loading:
		return
	var c := ConfigFile.new()
	c.set_value("bench", "speed", SPEEDS[_speed.selected])
	c.set_value("bench", "slow_on_shot", _slow_on.button_pressed)
	c.set_value("bench", "slow_speed", SLOWS[_how_slow.selected])
	c.set_value("bench", "slow_window_ms", _slow_ms.value)
	c.set_value("bench", "rel_rounds", COUNTS[_rel_rounds.selected])
	c.save(SETTINGS)

# ---------------------------------------------------------------- every few frames: what it shows
func _process(delta: float) -> void:
	_t -= delta
	if _t > 0 or bench == null:
		return
	_t = 0.1
	refresh()

func _colour(c: String) -> Color:
	match c:
		"good": return GOOD
		"warn": return WARN
		"bad": return BAD
		"dim": return DIM
	return Color.WHITE

func refresh() -> void:
	var D: Dictionary = bench.panel_state()
	var loaded: bool = D.get("loaded", false)
	_name.text = bench.design_name() if bench.design_name() != "" else ("(unnamed)" if loaded else "No gun loaded")
	_head.visible = loaded
	if not loaded:
		for c in [_cheats, _advice, _simple_btn, _line, _selector, _barrel, _cool_btn, _muzzle, _energy]:
			c.visible = false
		for c in _gun_only:
			c.visible = false
		return
	_head.text = D["head"]
	_head.add_theme_color_override("font_color", _colour(D["head_col"]))
	_line.text = D["line"]
	_line.visible = true
	var energy: bool = D["energy"]
	_energy.visible = energy
	if energy:
		for c in [_cheats, _advice, _simple_btn, _selector, _barrel, _cool_btn, _muzzle]:
			c.visible = false
		for c in _gun_only:
			c.visible = false
		var hp: float = D["heat"]
		var melt: float = D["melt_at"]
		_eheat.value = clamp(hp / max(100.0, melt), 0.0, 1.0)
		var fill := StyleBoxFlat.new()
		fill.bg_color = Color(0.35, 0.67, 1.0) if hp < 60 else (WARN if hp < 100 else BAD)
		_eheat.add_theme_stylebox_override("fill", fill)
		_eheat_text.text = "Heat %d%%  (cuts out at 100, melts at %d)" % [int(round(hp)), int(round(melt))]
		var fz: int = D["fizzles"]
		_efizz.visible = fz > 0
		_efizz.text = "%d shot%s fizzled from the heat" % [fz, "" if fz == 1 else "s"]
		_ecool.visible = hp > 1 or D["melted"]
		_ehelp.text = "Space fires it down the range. " + ("R changes the battery." if D["battery"] else "It recharges itself when you stop firing.")
		return
	# (the sections are folded by their own headers: show both, keep each box's fold)
	for i in range(0, _gun_only.size(), 2):
		_gun_only[i].visible = true
		_gun_only[i + 1].visible = (_gun_only[i] as Button).button_pressed
	var ch: String = D["cheats"]
	_cheats.visible = ch != ""
	_cheats.text = "Cheats on: " + ch
	_advice.text = D["advice"]
	_advice.visible = _advice.text != ""
	_simple_btn.visible = D["offer_simple"]
	var sel: String = D["selector"]
	_selector.visible = sel != ""
	_selector.text = "Selector: " + sel.to_upper()
	var bc: float = D["barrel_c"]
	var ruined: bool = D["barrel_ruined"]
	_barrel.visible = bc > 60 or ruined
	_cool_btn.visible = bc > 60
	var fails: float = D["barrel_fails"]
	var hot: float = D["barrel_hot"]
	_barrel.text = "Barrel %d°C%s" % [int(round(bc)), ": ruined (shots go wide and slow)" if ruined else (": too hot, rounds misfire" if bc > fails else (": hot, shots wander" if bc > hot else ""))]
	_barrel.add_theme_color_override("font_color", BAD if ruined or bc > fails else (WARN if bc > hot else DIM))
	_refresh_muzzle(D)
	_refresh_details(D)
	_refresh_rel(D["rel"])
	_hand_val.text = "%d N" % int(_hand_slider.value)
	var removable: bool = D["mag_removable"]
	_topup_one.visible = not removable and D["mag_any"]
	_mag_row.visible = removable
	_topup_all.visible = removable
	_bench_round.visible = D["has_face"]

func _refresh_muzzle(D: Dictionary) -> void:
	var on: bool = D["muzzle"]
	_muzzle.visible = on
	if not on:
		return
	var bores: Array = D["bores"]
	var t := ""
	if _bore_pick.item_count != bores.size():
		_bore_pick.clear()
		for b in bores:
			_bore_pick.add_item("Barrel %d" % (int(b["k"]) + 1), int(b["k"]))
	_bore_pick.visible = bores.size() > 1
	for b in bores:
		t += ("Barrel %d: " % (int(b["k"]) + 1) if bores.size() > 1 else "") + String(b["state"]) + "\n"
		if int(b["k"]) == _mstep_k() and _grains_for != int(b["k"]) and b.has("grains"):
			_grains.value = b["grains"]
			_grains_for = int(b["k"])
	_bores.text = t.strip_edges()
	var hc: bool = D["hand_cocked"]
	_cock.visible = hc
	_cock_btn.visible = hc
	_cock.text = "Hammer " + ("cocked" if D["cocked"] else "down (B cocks it)")
	var busy: bool = D["busy"]
	_load_bar.visible = busy
	_load_doing.visible = busy
	_stop_load.visible = busy
	_load_more.visible = busy and int(D.get("more_steps", 0)) > 0
	if busy:
		_load_bar.value = D["load_frac"]
		_load_doing.text = D["doing"]
		var m: int = D["more_steps"]
		_load_more.text = "Then %d more step%s." % [m, "s" if m > 1 else ""]

func _mstep_k() -> int:
	if _bore_pick.item_count > 0 and _bore_pick.selected >= 0:
		return _bore_pick.get_item_id(_bore_pick.selected)
	return 0

func _refresh_details(D: Dictionary) -> void:
	var t := ""
	for g in D["gas"]:
		t += String(g) + "\n"
	if int(D["shots"]) > 0:
		t += "Felt recoil  %.2f N s   (peak %.0f N)\n" % [D["recoil"], D["recoil_peak"]]
	var j: int = D["jams"]
	if j > 0:
		t += "Jams so far  %d\n" % j
		for line in String(D["jam_kinds"]).split("\n", false):
			t += "    " + line + "\n"
	for l in D["locks"]:
		t += String(l) + "\n"
	for p in D["parts"]:
		t += "%s   %.1f mm   %.2f m/s%s\n" % [p["name"], p["moved_mm"], p["speed"], ("   %.0f°" % p["roll_deg"]) if abs(float(p["roll_deg"])) > 0.05 else ""]
	t += "Simulated time %.1f ms" % D["sim_ms"]
	_details.text = t

func _refresh_rel(R: Dictionary) -> void:
	var running: bool = R["running"]
	_rel_busy.visible = running
	_rel_idle.visible = not running
	if running:
		var tg: int = max(1, int(R["target"]))
		_rel_bar.value = float(R["done"]) / tg
		_rel_bar.tooltip_text = "%d of %d rounds: shooting in the background..." % [R["done"], R["target"]]
	var hand: bool = R["hand_on"]
	_hand_box.visible = hand and not running
	_hand_btn.visible = not hand
	if hand:
		_hand_bar.value = float(R["hand_fired"]) / max(1, int(R["hand_target"]))
		var hj: int = R["hand_jams"]
		_hand_bar.tooltip_text = "Recording by hand: %d of %d shots, %d jam%s" % [R["hand_fired"], R["hand_target"], hj, "" if hj == 1 else "s"]
	var t := ""
	_rel_simple.visible = false
	if running:
		t = "[color=#9a9ea8]%d of %d rounds. Shooting in the background...[/color]" % [R["done"], R["target"]]
	elif hand:
		t = "Recording by hand: %d of %d shots, %d jam%s" % [R["hand_fired"], R["hand_target"], R["hand_jams"], "" if int(R["hand_jams"]) == 1 else "s"]
	elif not R["have"]:
		t = "Shoots this design many times and tells you how often it jams, and why."
	else:
		t = "%s: %d rounds fired%s\n" % [R["design"], R["fired"], " (action worked by hand)" if R["manual"] else ""]
		if String(R["cheats"]) != "":
			t += "[color=#ff8c4d]CHEATS ON (%s): not the gun's own result.[/color]\n" % R["cheats"]
		var jams: int = R["jams"]
		var rate: float = R["rate"]
		var col := "#73d973" if jams == 0 else ("#ffc74d" if rate < 2 else "#ff5c4d")
		if jams == 0:
			t += "[color=%s]No jams.[/color]\n" % col
		else:
			t += "[color=%s]%d jam%s: %.1f%% of rounds, about one every %.0f[/color]\n" % [col, jams, "" if jams == 1 else "s", rate, R["mrbf"]]
		for k in R["kinds"]:
			t += "  •  [hint=%s]%s: %d[/hint]\n" % [String(k["advice"]).replace("]", ")"), k["name"], k["n"]]
		if String(R["note"]) != "":
			t += "[color=#ff5c4d]%s[/color]\n" % R["note"]
		var ev: Array = R["events"]
		if ev.size() > 0:
			t += "[color=#9a9ea8]When they happened:[/color]\n"
			for e in ev:
				t += "[color=#9a9ea8]  %s[/color]\n" % e
		if jams > 0:
			t += "[color=#9a9ea8]Hover a jam type for what usually causes it.[/color]"
		_rel_simple.visible = R.get("offer_simple", false)
	if _rel_text.text != t:
		_rel_text.text = t
