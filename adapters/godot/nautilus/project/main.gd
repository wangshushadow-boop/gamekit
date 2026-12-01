extends Node3D
# 唯一调度入口：输入 -> C++ 固定步 -> 快照 -> 渲染。Godot 不维护独立角色位置。
const WorldView = preload("res://world_view.gd")
const Hud = preload("res://hud.gd")
const SAVE_PATH := "user://nautilus.yaml"
var game = NautilusBridge.new()
var view = WorldView.new()
var hud = Hud.new()
var active_planet: int = -1
var pending: Array[int] = []
var ready_to_play := false

func _ready() -> void:
	add_child(view)
	add_child(hud)
	var result: int = game.start(ProjectSettings.globalize_path("res://data"),42,1)
	if result != 0:
		push_error("Nautilus 初始化失败：%s" % result)
		hud.feedback.text = "初始化失败：%s" % result
		return
	hud.action_requested.connect(func(action): pending.append(action))
	hud.travel_requested.connect(travel)
	hud.save_requested.connect(save_game)
	hud.load_requested.connect(load_game)
	hud.set_planets(game.planets())
	ready_to_play = true
	refresh(true)

func _input(event: InputEvent) -> void:
	if not ready_to_play: return
	if event is InputEventKey and event.pressed and not event.echo:
		match event.physical_keycode:
			KEY_I,KEY_TAB:
				hud.bag.visible = not hud.bag.visible
				game.pause_input()
			KEY_E: pending.append(1)
			KEY_R: pending.append(2)
			KEY_SPACE: pending.append(4)
			KEY_F5: save_game()
			KEY_F9: load_game()
	if event is InputEventMouseButton and event.pressed and event.button_index==MOUSE_BUTTON_LEFT and not hud.bag.visible:
		pending.append(3)

func _physics_process(delta: float) -> void:
	if not ready_to_play: return
	var walk := 0
	var steer := 0
	var flags := 0
	if not hud.bag.visible and get_window().has_focus():
		walk = int(Input.is_physical_key_pressed(KEY_W))-int(Input.is_physical_key_pressed(KEY_S))
		steer = int(Input.is_physical_key_pressed(KEY_A))-int(Input.is_physical_key_pressed(KEY_D))
		flags = int(Input.is_physical_key_pressed(KEY_SHIFT)) | (int(Input.is_physical_key_pressed(KEY_CTRL))<<1) | (int(Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT))<<2)
	# 单次动作按顺序提交，连续输入只表示意图；C++ 自行累积 20ms 步长。
	if game.submit(walk,steer,flags,0)!=0:
		return
	for action in pending:
		var result: int = game.submit(walk,steer,flags,action)
		if result != 0: hud.feedback.text = "命令失败：%s" % result
	pending.clear()
	var steps: int = game.advance(delta*1000.0)
	if steps < 0:
		push_error("模拟失败：%s" % steps)
		ready_to_play = false
	elif steps > 0:
		refresh(false)

func refresh(force: bool) -> void:
	var state: Dictionary = game.snapshot()
	if state.is_empty():
		push_error("无法读取快照")
		ready_to_play = false
		return
	if force or active_planet != state.planet_id:
		var data: Dictionary = game.terrain()
		if data.is_empty():
			ready_to_play = false
			push_error("无法读取地形")
			return
		view.rebuild(state,data,game.scenery())
		active_planet = state.planet_id
	view.draw_state(state)
	hud.draw_state(state)
	if hud.bag.visible: hud.draw_inventory(game.inventory())

func travel(id: int, action: int) -> void:
	game.pause_input()
	pending.clear()
	var result: int = game.travel(id,action)
	hud.feedback.text = "旅行结果：%s" % result
	if result==0:
		hud.set_planets(game.planets())
		refresh(true)

func save_game() -> void:
	var bytes: PackedByteArray = game.save_data()
	if bytes.is_empty():
		hud.feedback.text = "存档失败"
		return
	var file := FileAccess.open(SAVE_PATH,FileAccess.WRITE)
	if file==null:
		hud.feedback.text = "无法写入存档"
		return
	file.store_buffer(bytes)
	hud.feedback.text = "已保存"

func load_game() -> void:
	if not FileAccess.file_exists(SAVE_PATH):
		hud.feedback.text = "没有存档"
		return
	var result: int = game.restore_data(FileAccess.get_file_as_bytes(SAVE_PATH))
	hud.feedback.text = "读取结果：%s" % result
	if result==0:
		game.pause_input()
		pending.clear()
		hud.set_planets(game.planets())
		refresh(true)
