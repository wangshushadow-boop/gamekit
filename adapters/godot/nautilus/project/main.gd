extends Node3D

const WorldView=preload("res://world_view.gd")
const HUD=preload("res://hud.gd")
var save_path:="user://nautilus.yaml"
const MOTION={
	"walk_forward":[KEY_W,KEY_UP], "walk_back":[KEY_S,KEY_DOWN],
	"steer_left":[KEY_A,KEY_LEFT], "steer_right":[KEY_D,KEY_RIGHT],
	"sprint":[KEY_SHIFT], "crouch":[KEY_CTRL], "guard":[KEY_G],
	"interact":[KEY_E], "plant":[KEY_R], "jump":[KEY_SPACE]
}
var game=NautilusBridge.new()
var view=WorldView.new()
var hud=HUD.new()
var active_planet:=-1
var pending:Array[int]=[]
var ready_to_play:=false
var save_elapsed:=0.0
var capture:=false

static func data_root()->String:
	# 导出后 C++ 的文件系统读取 exe 旁的数据目录；编辑器工程使用构建时复制的模板。
	return ProjectSettings.globalize_path("res://data") if OS.has_feature("editor") else OS.get_executable_path().get_base_dir().path_join("data")

func _ready()->void:
	for action in MOTION:
		if InputMap.has_action(action): continue
		InputMap.add_action(action)
		for code in MOTION[action]:
			var binding:=InputEventKey.new()
			binding.physical_keycode=code
			InputMap.action_add_event(action,binding)
	add_child(view)
	add_child(hud)
	hud.setup_preview(view.art)
	hud.intro.home_requested.connect(new_home)
	hud.intro.continue_requested.connect(continue_game)
	hud.action_requested.connect(func(action):pending.append(action))
	hud.travel_requested.connect(travel)
	hud.show_start(FileAccess.file_exists(save_path))

func continue_game()->void:
	# 等玩家选择继续后再读档，停留在启动菜单时不推进模拟或写入存档。
	if game.start(data_root(),42,1)==0 and game.restore_data(FileAccess.get_file_as_bytes(save_path))==0:
		enter_world()
	else:
		game=NautilusBridge.new()
		hud.intro.title.text="存档读取失败，请检查存档或创建新家园。"

func new_home(seed:int,style:int)->void:
	var result:int=game.start(data_root(),seed,style,int(seed)+2)
	if result!=0:
		hud.notice("创建星球失败：%s" % result)
		return
	if save_game():
		enter_world()
	else:
		game=NautilusBridge.new()

func enter_world()->void:
	hud.intro.hide()
	ready_to_play=true
	refresh(true)
	hud.feedback.hide()

func release_input()->void:
	capture=false
	Input.mouse_mode=Input.MOUSE_MODE_VISIBLE
	pending.clear()
	if ready_to_play: game.pause_input()

func _notification(what:int)->void:
	if what==NOTIFICATION_APPLICATION_FOCUS_OUT and ready_to_play:
		release_input()
		save_game()
	if what==NOTIFICATION_WM_CLOSE_REQUEST and ready_to_play: save_game()

func _input(event:InputEvent)->void:
	# 优先处理 Esc，背包内有控件焦点时也能返回游戏。
	if ready_to_play and event is InputEventKey and event.pressed and event.physical_keycode==KEY_ESCAPE:
		hud.panel.hide()
		release_input()
		get_viewport().set_input_as_handled()

func _unhandled_input(event:InputEvent)->void:
	if not ready_to_play:return
	if event is InputEventKey and event.pressed and not event.echo:
		var key:int=event.physical_keycode
		var panels:={KEY_B:0,KEY_TAB:0,KEY_H:1,KEY_T:2,KEY_M:3}
		if panels.has(key):
			release_input()
			hud.show_tab(panels[key])
			if hud.panel.visible:
				hud.bag.draw_inventory(game.inventory())
				hud.set_planets(game.planets())
			return
		if key==KEY_V or key==KEY_HOME:
			release_input()
			hud.panel.hide()
			if key==KEY_V:view.overview()
			else:view.wanted=WorldView.HOME_DISTANCE
			return
		if not hud.panel.visible:
			for action in {"interact":1,"plant":2,"jump":4}:
				if event.is_action_pressed(action): pending.append({"interact":1,"plant":2,"jump":4}[action])
	if hud.panel.visible:return
	if event is InputEventMouseMotion and capture:view.rotate_view(event.relative)
	if event is InputEventMouseButton and event.pressed:
		match event.button_index:
			MOUSE_BUTTON_WHEEL_UP:view.zoom(.82)
			MOUSE_BUTTON_WHEEL_DOWN:view.zoom(1/.82)
			MOUSE_BUTTON_LEFT:
				if not capture:
					var id:int=view.pick_star(event.position)
					if id:
						hud.show_tab(3)
						hud.set_planets(game.planets())
						for i in hud.worlds.size():
							if hud.worlds[i].id==id: hud.select_planet(i)
						return
					capture=true
					Input.mouse_mode=Input.MOUSE_MODE_CAPTURED
				elif view.distance<60:pending.append(3)

func _physics_process(delta:float)->void:
	if not ready_to_play:return
	var walk:=0
	var steer:=0
	var flags:=0
	# 鼠标捕获只控制环视；关闭面板后，键盘可立即操作角色。
	if get_window().has_focus() and not hud.panel.visible:
		walk=int(Input.is_action_pressed("walk_forward"))-int(Input.is_action_pressed("walk_back"))
		steer=int(Input.is_action_pressed("steer_right"))-int(Input.is_action_pressed("steer_left"))
		flags=int(Input.is_action_pressed("sprint")) | (int(Input.is_action_pressed("crouch"))<<1) | (int(Input.is_action_pressed("guard") or (capture and Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT)))<<2)
	game.submit(walk,steer,flags,0)
	var acted:=not pending.is_empty()
	for action in pending:
		var result:int=game.submit(walk,steer,flags,action)
		if result!=0:hud.notice("操作失败：%d"%result)
	pending.clear()
	var steps:int=game.advance(delta*1000)
	if steps<0:
		ready_to_play=false
		hud.notice("模拟失败：%d"%steps)
	elif steps>0:
		refresh(false,steps*.02)
		save_elapsed+=steps*.02
		if acted or save_elapsed>=3:
			save_game()
			save_elapsed=0

func refresh(force:bool,dt:float=.02)->void:
	var state:Dictionary=game.snapshot()
	if force or active_planet!=state.planet_id:
		var planets:Array=game.planets()
		view.rebuild(state,game.terrain(),game.scenery(),planets)
		hud.set_planets(planets)
		active_planet=state.planet_id
	view.draw_state(state,dt)
	hud.draw_state(state)
	if hud.panel.visible and hud.tabs.current_tab==0:hud.bag.draw_inventory(game.inventory())

func travel(id:int,action:int)->void:
	release_input()
	var before:PackedByteArray=game.save_data()
	var result:int=game.travel(id,action)
	if result==0:
		if not save_game():
			game.restore_data(before)
			refresh(true)
			return
		hud.panel.hide()
		refresh(true)
	hud.notice("抵达星球" if result==0 else "旅行请求失败：%s"%result)

func save_game()->bool:
	var data:PackedByteArray=game.save_data()
	var file:=FileAccess.open(save_path+".tmp",FileAccess.WRITE)
	if data.is_empty() or not file:
		hud.notice("写入存档失败")
		return false
	file.store_buffer(data)
	file.flush()
	var ok:=file.get_error()==OK
	file.close()
	if not ok or DirAccess.rename_absolute(save_path+".tmp",save_path)!=OK:
		hud.notice("无法替换存档")
		return false
	return true
