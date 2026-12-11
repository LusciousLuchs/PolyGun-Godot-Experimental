# PolyGun on Godot: the test bench. The gun, its physics and its rounds come from the game's own core through the
# PolyGunBench node (the plug-in in bin/); this script sets the scene, the camera, the keys, the mouse and the sounds.
# The panel is bench_panel.gd.
extends Node3D

const BenchPanel := preload("res://bench_panel.gd")

var bench: PolyGunBench
var panel: PanelContainer
var cam: Camera3D
var target := Vector3.ZERO
var yaw := 0.42          # radians round the gun (0: from its right side), as the game starts
var pitch := -0.30
var dist := 0.6
var orbiting := false
var orbit_moved := false
var panning := false
var press_pos := Vector2.ZERO
var toast: Label
var toast_t := 0.0
var file_dialog: FileDialog
var table: MeshInstance3D
var floor_mi: MeshInstance3D
var env: Environment
var sun: DirectionalLight3D
var fill: DirectionalLight3D
var in_bunker := true   # (the game's Test mode stands in the test-firing bunker; --no-bunker for the old open bench)
var fire_btn_held := false
var overlay: Control      # the words over the view: magazines' rounds, the tip by the mouse, the hint line

# sounds: the game's recordings and synthesised sets, a pool of players per kind
var bank := {}
var streams := {}        # set -> Array of AudioStream
var players: Array[AudioStreamPlayer] = []
var next_player := 0
var loops := {}          # set -> AudioStreamPlayer

# the mouse's hand on the bench
var grabbing := false
var across_px := 0.0     # Shift-drag: pixels along the screen direction of the gun's z
var wheel_m := 0.0
var last_mouse := Vector2.ZERO

# screenshot and test runs: --example key | --blueprint file, --frames n, --shot file.png, --fire-at frame, --auto,
# --period n, --steps "60:fire,120:work,200:reload", --after-bang n, --cam yaw,pitch, --speed s, --dev
var args := {}
var frame := 0
var bang_frame := -1

func _ready() -> void:
	get_window().title = "PolyGun " + PolyGunBench.version_text()
	_read_args()
	_make_world()
	bench = PolyGunBench.new()
	bench.name = "Bench"
	add_child(bench)
	bench.fired.connect(_on_fired)
	bench.message.connect(say)
	bench.sound.connect(_on_sound)
	bench.sound_loop.connect(_on_sound_loop)
	_make_sounds()
	_make_ui()
	_set_look(not args.has("no-bunker"))
	if args.has("example"):
		open_result(bench.load_example(args["example"]))
	elif args.has("blueprint"):
		open_result(bench.load_blueprint(args["blueprint"]))
	else:
		open_result(bench.load_example("blank"))
		say("Open a blueprint to put it on the bench.")
	if args.has("speed"):
		bench.set_speed(float(args["speed"]))
	if args.has("slow"):   # (screenshots: no slow motion unless asked)
		bench.set_slow_motion(true, float(args["slow"]), 150)
	elif args.has("frames"):
		bench.set_slow_motion(false, 0.02, 150)
	if args.has("cam"):
		var c: PackedStringArray = String(args["cam"]).split(",")
		yaw = float(c[0]); pitch = float(c[1])
	if args.has("cutaway"): toggle_cutaway()
	if args.has("no-xray"): toggle_xray()
	if args.has("ortho"): set_ortho(true)
	if args.has("view"): snap_view(int(args["view"]))
	if args.has("zoom"):   # (screenshots) closer (< 1) or further out
		dist *= float(args["zoom"])
	if args.has("look"):   # (screenshots) "x,y,z" in mm of the design: the camera looks there
		var l: PackedStringArray = String(args["look"]).split(",")
		target = Vector3(float(l[0]), -float(l[1]), float(l[2])) * 0.001

func _read_args() -> void:
	var a := OS.get_cmdline_user_args()
	var i := 0
	while i < a.size():
		var k := a[i]
		if k.begins_with("--"):
			var key := k.substr(2)
			if i + 1 < a.size() and not a[i + 1].begins_with("--"):
				args[key] = a[i + 1]; i += 1
			else:
				args[key] = true
		i += 1

# ---------------------------------------------------------------- the room
func _make_world() -> void:
	env = Environment.new()
	var sky := Sky.new()
	var sm := ProceduralSkyMaterial.new()
	sm.sky_top_color = Color(0.32, 0.42, 0.56)
	sm.sky_horizon_color = Color(0.62, 0.66, 0.72)
	sm.ground_horizon_color = Color(0.45, 0.43, 0.40)
	sm.ground_bottom_color = Color(0.18, 0.17, 0.16)
	sky.sky_material = sm
	env.background_mode = Environment.BG_SKY
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_energy = 0.8
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_AGX
	env.tonemap_exposure = 1.0
	env.ssao_enabled = true
	env.ssao_radius = 0.02
	env.ssao_intensity = 1.6
	env.glow_enabled = true
	env.glow_intensity = 0.35
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	sun = DirectionalLight3D.new()
	sun.rotation = Vector3(deg_to_rad(-55), deg_to_rad(28), 0)
	sun.light_energy = 1.6
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 4.0
	sun.shadow_blur = 1.5
	add_child(sun)
	fill = DirectionalLight3D.new()
	fill.rotation = Vector3(deg_to_rad(-20), deg_to_rad(200), 0)
	fill.light_energy = 0.35
	add_child(fill)

	cam = Camera3D.new()
	cam.near = 0.005
	cam.far = 200
	cam.fov = 40
	add_child(cam)

	table = MeshInstance3D.new()   # the bench top, set under the gun once one is loaded
	var bm := BoxMesh.new()
	bm.size = Vector3(2.4, 0.06, 1.2)
	table.mesh = bm
	var tm := StandardMaterial3D.new()
	tm.albedo_color = Color(0.36, 0.27, 0.19)
	tm.roughness = 0.75
	table.material_override = tm
	add_child(table)
	var floor := MeshInstance3D.new()
	floor_mi = floor
	var pm := PlaneMesh.new()
	pm.size = Vector2(30, 30)
	floor.mesh = pm
	var fm := StandardMaterial3D.new()
	fm.albedo_color = Color(0.3, 0.3, 0.32)
	fm.roughness = 0.9
	floor.material_override = fm
	floor.position.y = -0.9
	add_child(floor)

# Indoors (the bunker, as app/bunker.cpp lights it): a soft light from above, a darker room; else the open bench
func _set_look(bunker: bool) -> void:
	in_bunker = bunker
	bench.set_bunker(bunker)
	table.visible = not bunker
	floor_mi.visible = not bunker
	if bunker:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color8(40, 42, 46)
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(0.62, 0.63, 0.66)
		env.ambient_light_energy = float(OS.get_environment("AMBK")) if OS.get_environment("AMBK") != "" else 1.3
		env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
		sun.light_color = Color(0.62, 0.6, 0.57)
		sun.light_energy = float(OS.get_environment("SUNK")) if OS.get_environment("SUNK") != "" else 0.6
		sun.look_at_from_position(Vector3.ZERO, Vector3(0.2, -0.9, -0.38), Vector3.FORWARD)
		sun.directional_shadow_max_distance = 3.0
		fill.visible = false
	else:
		env.background_mode = Environment.BG_SKY
		env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
		env.ambient_light_energy = 0.8
		env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
		sun.light_color = Color.WHITE
		sun.light_energy = 1.6
		sun.rotation = Vector3(deg_to_rad(-55), deg_to_rad(28), 0)
		sun.directional_shadow_max_distance = 4.0
		fill.visible = true

# The camera kept inside the bunker's walls: pulled in along its line to what it looks at, 12 cm inside (app/bunker.cpp)
func _clamp_camera() -> void:
	var box: AABB = bench.bunker_bounds()
	if box.size == Vector3.ZERO:
		return
	box = box.grow(-0.12)
	if not box.has_point(target):
		return
	var d := cam.position - target
	var l := d.length()
	if l < 1e-4:
		return
	var u := d / l
	var tmax := l
	for k in 3:
		if u[k] > 1e-6: tmax = min(tmax, (box.end[k] - target[k]) / u[k])
		elif u[k] < -1e-6: tmax = min(tmax, (box.position[k] - target[k]) / u[k])
	tmax = max(tmax, 0.01)
	cam.position = target + u * tmax

# The game's view is the space left of the panel: the camera slid to its right so what it looks at sits in the middle
# of that space, not behind the panel
func _centre_left_of_panel() -> void:
	if panel == null:
		return
	var vp := get_viewport().get_visible_rect().size
	var pw: float = vp.x - panel.get_global_rect().position.x
	if pw <= 0 or pw >= vp.x:
		return
	var d := (cam.position - target).length()
	var half_w := (cam.size / 2 if ortho else d * tan(deg_to_rad(cam.fov) / 2)) * vp.x / vp.y
	cam.position += cam.global_transform.basis.x * (half_w * pw / vp.x)

func fit_view() -> void:
	var b: AABB = bench.gun_bounds()
	target = b.get_center()   # (as the game's fitView: the drawn outline's middle, far enough to see its length)
	target.z = 0
	dist = max(b.size.x, b.size.y * 1.6) * 1.2 + 0.08
	table.position = Vector3(target.x, bench.ground_y() - 0.03, target.z)

# ---------------------------------------------------------------- the panel, the toast, the file box
func _make_ui() -> void:
	var layer := CanvasLayer.new()
	add_child(layer)
	panel = BenchPanel.new()
	panel.anchor_left = 1; panel.anchor_right = 1; panel.anchor_top = 0; panel.anchor_bottom = 1
	panel.offset_left = -380; panel.offset_right = -8; panel.offset_top = 8; panel.offset_bottom = -8
	layer.add_child(panel)
	panel.setup(bench, self)

	var fire := Button.new()   # (a fire button for touch and the mouse, bottom left)
	fire.text = "Fire (Space)"
	fire.focus_mode = Control.FOCUS_NONE
	fire.anchor_top = 1; fire.anchor_bottom = 1
	fire.offset_left = 12; fire.offset_top = -48; fire.offset_right = 130; fire.offset_bottom = -12
	fire.button_down.connect(func(): fire_btn_held = true)
	fire.button_up.connect(func(): fire_btn_held = false)
	layer.add_child(fire)
	_make_dock(layer)

	overlay = Control.new()
	overlay.set_anchors_preset(Control.PRESET_FULL_RECT)
	overlay.mouse_filter = Control.MOUSE_FILTER_IGNORE
	overlay.draw.connect(_draw_overlay)
	layer.add_child(overlay)
	layer.move_child(overlay, 0)   # (under the panel)

	toast = Label.new()
	toast.anchor_left = 0.5; toast.anchor_right = 0.5; toast.anchor_top = 1; toast.anchor_bottom = 1
	toast.offset_top = -60; toast.offset_left = -400; toast.offset_right = 200
	toast.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	toast.autowrap_mode = TextServer.AUTOWRAP_WORD
	toast.add_theme_font_size_override("font_size", 16)
	toast.add_theme_color_override("font_outline_color", Color.BLACK)
	toast.add_theme_constant_override("outline_size", 4)
	toast.mouse_filter = Control.MOUSE_FILTER_IGNORE
	layer.add_child(toast)

	file_dialog = FileDialog.new()
	file_dialog.file_mode = FileDialog.FILE_MODE_OPEN_FILE
	file_dialog.access = FileDialog.ACCESS_FILESYSTEM
	file_dialog.filters = PackedStringArray(["*.json ; Blueprints"])
	file_dialog.use_native_dialog = true
	file_dialog.title = "Open a blueprint"
	var bp := OS.get_system_dir(OS.SYSTEM_DIR_DOCUMENTS).path_join("OAB Foundry/Gunsmith/User/Blueprints")
	if DirAccess.dir_exists_absolute(bp):
		file_dialog.current_dir = bp
	file_dialog.file_selected.connect(func(p): open_result(bench.load_blueprint(p)))
	layer.add_child(file_dialog)

# The view buttons beside Fire, as the game's bottom dock in Test mode: the view menu, fit, X-ray, cutaway
var xray_btn: Button
var cut_btn: Button
var ortho := false
func _make_dock(layer: CanvasLayer) -> void:
	var dock := HBoxContainer.new()
	dock.anchor_top = 1; dock.anchor_bottom = 1
	dock.offset_left = 138; dock.offset_top = -48; dock.offset_bottom = -12
	dock.add_theme_constant_override("separation", 2)
	layer.add_child(dock)
	var view := MenuButton.new()
	view.text = "View"
	view.tooltip_text = "Side, top, front... and orthographic (V: side view)"
	view.flat = false
	var pm := view.get_popup()
	for v in [["Right side  (V, Numpad 3)", 0], ["Left side  (Ctrl+Numpad 3)", 1], ["Top  (Numpad 7)", 2], ["Bottom  (Ctrl+Numpad 7)", 3],
			["Front (muzzle)  (Numpad 1)", 4], ["Back  (Ctrl+Numpad 1)", 5]]:
		pm.add_item(v[0], v[1])
	pm.add_separator()
	pm.add_check_item("Orthographic (no perspective)  (Numpad 5)", 10)
	pm.id_pressed.connect(func(id):
		if id == 10:
			set_ortho(not ortho)
			pm.set_item_checked(pm.get_item_index(10), ortho)
		else:
			snap_view(id))
	dock.add_child(view)
	var fit := Button.new()
	fit.text = "Fit"
	fit.tooltip_text = "Fit the view (F)"
	fit.pressed.connect(fit_view)
	dock.add_child(fit)
	xray_btn = Button.new()
	xray_btn.text = "X-ray"
	xray_btn.toggle_mode = true
	xray_btn.set_pressed_no_signal(bench.get_xray())
	xray_btn.tooltip_text = "X-ray: see-through parts drawn as ghosts (X)"
	xray_btn.toggled.connect(func(on): if bench.get_xray() != on: toggle_xray())
	dock.add_child(xray_btn)
	cut_btn = Button.new()
	cut_btn.text = "Cutaway"
	cut_btn.toggle_mode = true
	cut_btn.tooltip_text = "Cutaway: near-side parts drawn as ghosts (C)"
	cut_btn.toggled.connect(func(on): if bench.get_cutaway() != on: toggle_cutaway())
	dock.add_child(cut_btn)
	for b in dock.get_children():
		b.focus_mode = Control.FOCUS_NONE

func toggle_xray() -> void:
	bench.set_xray(not bench.get_xray())
	xray_btn.set_pressed_no_signal(bench.get_xray())
	say("X-ray on: see-through parts show what's inside." if bench.get_xray() else "X-ray off.")

func toggle_cutaway() -> void:
	bench.set_cutaway(not bench.get_cutaway())
	cut_btn.set_pressed_no_signal(bench.get_cutaway())
	say("Cutaway on: the near side is see-through." if bench.get_cutaway() else "Cutaway off.")

# view.cpp snapView: 0 right side, 1 left, 2 top, 3 bottom, 4 front (muzzle), 5 back
func snap_view(v: int) -> void:
	var h := PI / 2 - 0.001   # (just short of straight up: the camera keeps its up)
	match v:
		0: yaw = 0; pitch = 0
		1: yaw = PI; pitch = 0
		2: yaw = 0; pitch = -h
		3: yaw = 0; pitch = h
		4: yaw = PI / 2; pitch = 0
		5: yaw = -PI / 2; pitch = 0

func set_ortho(on: bool) -> void:
	ortho = on
	cam.projection = Camera3D.PROJECTION_ORTHOGONAL if on else Camera3D.PROJECTION_PERSPECTIVE

func open_dialog() -> void:
	file_dialog.popup_centered(Vector2i(900, 600))

func open_result(err: String) -> void:
	if err != "":
		say(err)
		return
	fit_view()
	if panel: panel.refresh()

func say(t: String) -> void:
	if t == "":
		return
	toast.text = t
	toast_t = 4.0

# ---------------------------------------------------------------- sounds
func _make_sounds() -> void:
	bank = bench.sound_bank()
	for set_name in bank:
		var list: Array = []
		for entry in bank[set_name]:
			var d: Dictionary = entry
			if d.has("ogg"):
				var s := AudioStreamOggVorbis.load_from_buffer(d["ogg"])
				if s: list.append(s)
			elif d.has("pcm"):
				var w := AudioStreamWAV.new()
				w.format = AudioStreamWAV.FORMAT_16_BITS
				w.mix_rate = int(d["rate"])
				w.stereo = false
				w.data = d["pcm"]
				list.append(w)
		streams[set_name] = list
	for i in 16:
		var p := AudioStreamPlayer.new()
		add_child(p)
		players.append(p)

func _on_sound(set_name: String, gain: float, pitch_k: float, category: String) -> void:
	if gain <= 0.01 or not streams.has(set_name):
		return
	var list: Array = streams[set_name]
	if list.is_empty():
		return
	var p := players[next_player]
	next_player = (next_player + 1) % players.size()
	p.stream = list[randi() % list.size()]
	p.volume_db = linear_to_db(gain) + (-4.0 if category == "ui" else 0.0)
	p.pitch_scale = max(0.05, pitch_k * (randf_range(0.97, 1.03) if category != "ui" else 1.0))
	p.play()

func _on_sound_loop(set_name: String, on: bool) -> void:
	if on:
		if not streams.has(set_name) or (streams[set_name] as Array).is_empty():
			return
		var p: AudioStreamPlayer = loops.get(set_name)
		if p == null:
			p = AudioStreamPlayer.new()
			add_child(p)
			var w: AudioStream = (streams[set_name] as Array)[0].duplicate()
			if w is AudioStreamWAV:
				(w as AudioStreamWAV).loop_mode = AudioStreamWAV.LOOP_FORWARD
				(w as AudioStreamWAV).loop_end = (w as AudioStreamWAV).data.size() / 2
			p.stream = w
			loops[set_name] = p
		if not p.playing: p.play()
	elif loops.has(set_name):
		(loops[set_name] as AudioStreamPlayer).stop()

func _on_fired() -> void:
	if bang_frame < 0:
		bang_frame = frame

# ---------------------------------------------------------------- input
func _mouse_ray(m: Vector2) -> Array:
	return [cam.project_ray_origin(m), cam.project_ray_normal(m)]

func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventMouseButton:
		var mb := e as InputEventMouseButton
		if mb.button_index == MOUSE_BUTTON_LEFT:
			if mb.pressed:
				var r := _mouse_ray(mb.position)
				if bench.grab(r[0], r[1]):
					grabbing = true
					across_px = 0.0
					wheel_m = 0.0
					last_mouse = mb.position
			elif grabbing:
				bench.release()
				grabbing = false
		elif mb.button_index == MOUSE_BUTTON_RIGHT:
			orbiting = mb.pressed
			press_pos = mb.position
			orbit_moved = false
		elif mb.button_index == MOUSE_BUTTON_MIDDLE:
			panning = mb.pressed
		elif mb.pressed and (mb.button_index == MOUSE_BUTTON_WHEEL_UP or mb.button_index == MOUSE_BUTTON_WHEEL_DOWN):
			var up := mb.button_index == MOUSE_BUTTON_WHEEL_UP
			if grabbing:   # (holding something: the wheel moves it across the gun, 2 mm a click)
				wheel_m += 0.002 if up else -0.002
			else:
				dist = clamp(dist * (1.0 / 1.12 if up else 1.12), 0.03, 6.0)
	elif e is InputEventMouseMotion:
		var mm := e as InputEventMouseMotion
		if orbiting:
			if mm.position.distance_to(press_pos) > 3: orbit_moved = true
			if orbit_moved:
				yaw -= mm.relative.x * 0.006
				pitch = clamp(pitch - mm.relative.y * 0.006, -PI / 2, PI / 2)
		elif panning:
			var scale := dist * 2.0 * tan(deg_to_rad(cam.fov * 0.5)) / get_viewport().get_visible_rect().size.y
			var b := cam.global_transform.basis
			target += (-b.x * mm.relative.x + b.y * mm.relative.y) * scale
	elif e is InputEventKey:
		var k := e as InputEventKey
		if k.echo:
			return
		if k.keycode == KEY_K:
			bench.set_slide_release(k.pressed, k.pressed)
			return
		if k.keycode == KEY_J:
			bench.selector_key(k.pressed, k.pressed)
			return
		if k.keycode >= KEY_1 and k.keycode <= KEY_4:
			bench.set_control(k.keycode - KEY_1 + 1, k.pressed)
			return
		if not k.pressed:
			return
		match k.keycode:
			KEY_R: bench.reload()
			KEY_B: bench.work_action()
			KEY_I: bench.inspect()
			KEY_N: bench.new_magazine()
			KEY_L: bench.loose_round()
			KEY_T: bench.top_up()
			KEY_P: bench.set_running(not bench.is_running())
			KEY_BACKSPACE: bench.restart()
			KEY_F: fit_view()
			KEY_X: toggle_xray()
			KEY_C: toggle_cutaway()
			KEY_V: snap_view(0)
			KEY_KP_3: snap_view(1 if k.ctrl_pressed else 0)
			KEY_KP_7: snap_view(3 if k.ctrl_pressed else 2)
			KEY_KP_1: snap_view(5 if k.ctrl_pressed else 4)
			KEY_KP_5: set_ortho(not ortho)
			KEY_F12:
				var img := get_viewport().get_texture().get_image()
				var p := OS.get_system_dir(OS.SYSTEM_DIR_PICTURES).path_join("PolyGun-%d.png" % Time.get_unix_time_from_system())
				img.save_png(p)
				say("Screenshot saved: " + p)

# Holding something: the hand follows the mouse; Shift moves it across the gun along the screen direction of its z axis.
func _drag_hand() -> void:
	var m := get_viewport().get_mouse_position()
	var shift := Input.is_key_pressed(KEY_SHIFT)
	var across_m := 0.0
	if not shift:
		across_px = 0.0   # (each Shift-drag counts from where it starts)
	else:
		var gp: Vector3 = bench.grab_point()
		var a := cam.unproject_position(gp)
		var b := cam.unproject_position(gp + Vector3(0, 0, 0.05))
		var dir := b - a
		if dir.length() > 2.0:
			across_px += (m - last_mouse).dot(dir.normalized())
			across_m = across_px * 0.05 / dir.length()   # (pixels to metres along z at the hand)
	last_mouse = m
	var r := _mouse_ray(m)
	bench.drag(r[0], r[1], shift, across_m, wheel_m)
	wheel_m = 0.0   # (the wheel's clicks are a nudge each)

# app/overlay.cpp's Test mode words: a dark chip under each magazine with its rounds (red when empty), what's under
# the mouse and how to work it, and the hint line bottom left
func _chip(font: Font, at: Vector2, text: String, size: int, bg: Color, fg := Color(0.925, 0.933, 0.949)) -> void:
	var w := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, size).x
	var h := size + 8.0
	var r := Rect2(at.x, at.y, w + 14, h)
	var sb := StyleBoxFlat.new()
	sb.bg_color = bg
	sb.set_corner_radius_all(int(h * 0.3))
	overlay.draw_style_box(sb, r)
	overlay.draw_string(font, Vector2(at.x + 7, at.y + 4 + font.get_ascent(size)), text, HORIZONTAL_ALIGNMENT_LEFT, -1, size, fg)

func _draw_overlay() -> void:
	if bench == null or cam == null:
		return
	var st: Dictionary = bench.overlay_state()
	var font := overlay.get_theme_default_font()
	for m in st.get("mags", []):
		var p: Vector3 = m["at"]
		if cam.is_position_behind(p):
			continue
		var s := cam.unproject_position(p)
		var t: String = m["text"]
		var w := font.get_string_size(t, HORIZONTAL_ALIGNMENT_LEFT, -1, 13).x
		_chip(font, Vector2(s.x - w / 2 - 7, s.y + 2), t, 13, Color8(120, 30, 20, 220) if m["empty"] else Color8(20, 23, 28, 200), Color.WHITE)
	var tip: String = st.get("tip", "")
	if tip != "" and not grabbing:
		_chip(font, get_viewport().get_mouse_position() + Vector2(12, 12), tip, 12, Color8(20, 23, 28, 190))
	var hint: String = st.get("hint", "")
	if hint != "":
		_chip(font, Vector2(12, overlay.size.y - 84), hint, 12, Color8(20, 23, 28, 160), Color8(200, 205, 212))

func _process(delta: float) -> void:
	frame += 1
	if overlay != null:
		overlay.queue_redraw()
	var firing := Input.is_key_pressed(KEY_SPACE) or fire_btn_held
	var hold := int(ceil(3.0 / max(0.02, bench.get_speed())))   # a tap lasts 3 frames of game time, also in slow motion
	if args.has("fire-at"):
		var f0 := int(args["fire-at"])
		var per := int(args.get("period", "12"))
		firing = (frame >= f0 and frame < f0 + hold) or (args.has("auto") and frame >= f0 and (frame / per) % 2 == 0)
	if args.has("steps"):   # "60:fire,120:work,200:reload": one action at each frame (screenshot runs)
		for st in String(args["steps"]).split(","):
			var kv := st.split(":")
			var f := int(kv[0])
			if kv[1] == "fire" and frame >= f and frame < f + hold: firing = true
			elif frame == f:
				match kv[1]:
					"work": bench.work_action()
					"reload": bench.reload()
					"pause": bench.set_running(false)
					"newmag": bench.new_magazine()
					"round": bench.loose_round()
					"topup": bench.top_up()
					"inspect": bench.inspect()
					"rel": bench.reliability_start(25)
					"clipdemo": bench.clip_demo()
	if args.has("auto") and bench.panel_state().get("anim", false):
		firing = false   # (as the range's autofire: off the trigger while the hands work the gun)
	if args.has("auto") and frame % 90 == 45:   # (autofire runs: keep it loaded and working)
		var st: Dictionary = bench.panel_state()
		if st.get("loaded", false) and not st.get("energy", false):
			var h: String = st["head"]
			if h.begins_with("Jammed") or h == "Empty case in the chamber": bench.work_action()
			elif h == "Chamber empty" or h.begins_with("Cylinder empty"): bench.reload()
	bench.set_trigger(firing)
	bench.set_mag_release(Input.is_key_pressed(KEY_M) or (panel != null and panel.release_held))
	if args.has("grab"):   # (tests) "x,y,dx,dy,frame": press there, drag by dx,dy over 30 frames, hold 30, let go
		var g: PackedStringArray = String(args["grab"]).split(",")
		var gx := float(g[0]); var gy := float(g[1]); var gf := int(g[4])
		var u: float = clamp((frame - gf) / 30.0, 0.0, 1.0)
		var at := Vector2(gx + float(g[2]) * u, gy + float(g[3]) * u)
		var r := _mouse_ray(at)
		if frame == gf:
			grabbing = bench.grab(r[0], r[1])
			print("grabbed: ", grabbing)
		elif grabbing and frame < gf + 60:
			bench.drag(r[0], r[1], false, 0.0, 0.0)
		elif grabbing and frame == gf + 60:
			for p in bench.panel_state()["parts"]:
				print("  %s moved %.1f mm, turned %.0f" % [p["name"], p["moved_mm"], p["roll_deg"]])
			bench.release()
			grabbing = false
	elif grabbing:
		if not Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT):
			bench.release()
			grabbing = false
		else:
			_drag_hand()
	elif not orbiting and not panning:
		var r := _mouse_ray(get_viewport().get_mouse_position())
		var over := bench.hover(r[0], r[1])
		Input.set_default_cursor_shape(Input.CURSOR_POINTING_HAND if over else Input.CURSOR_ARROW)
	var off := Vector3(sin(yaw) * cos(pitch), -sin(pitch), cos(yaw) * cos(pitch)) * dist
	cam.position = target + off
	_clamp_camera()
	cam.look_at(target, Vector3.UP)
	if ortho:
		cam.size = dist * 2 * tan(deg_to_rad(cam.fov) / 2)   # (the same view at the target's distance)
	_centre_left_of_panel()
	toast_t -= delta
	toast.modulate.a = clamp(toast_t, 0.0, 1.0)
	var done := args.has("frames") and frame >= int(args["frames"])
	if args.has("after-bang") and bang_frame >= 0 and frame >= bang_frame + int(args["after-bang"]):   # (a picture n frames after the first shot)
		done = true
	if done:
		print(bench.status_text())
		var ps: Dictionary = bench.panel_state()
		var rr: Dictionary = ps.get("rel", {})
		if rr.get("have", false): print("Reliability: %d fired, %d jams %s" % [rr["fired"], rr["jams"], rr["note"]])
		elif rr.get("running", false): print("Reliability: still running, %d of %d" % [rr["done"], rr["target"]])
		if ps.get("jam_kinds", "") != "": print(String(ps["jam_kinds"]).strip_edges().replace("\n", "; "))
		if args.has("shot"):
			panel.refresh()
			var img := get_viewport().get_texture().get_image()
			img.save_png(String(args["shot"]))
		get_tree().quit()
