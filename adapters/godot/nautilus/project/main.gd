extends Node3D

const WorldView=preload("res://world_view.gd")
const HUD=preload("res://hud.gd")
const PerformancePanel=preload("res://ui/performance_panel.gd")
const InputBindings=preload("res://input/bindings.gd")
const CursorStyle=preload("res://ui/cursor.gd")
const Gestures=preload("res://input_gestures.gd")
# 键位只产生输入意图；长短按、双击识别不进入 C++ 业务。
const COMMANDS={"interact":1,"plant":2}
const DIRECTIONS=["walk_forward","walk_back","move_left","move_right"]
const MOTION=["sprint","crouch","secondary_action"]
var tuning=preload("res://ui/tuning.gd").new()
var window_layout=preload("res://ui/window_layout.gd").new()
# 两个输入通道的实际能力由 C++ 快照提供。
var primary_binding:Dictionary={}
var secondary_binding:Dictionary={}
var aim_action:String=""
var reticle:=preload("res://ui/bow_reticle.gd").new()
var gestures=Gestures.new()
var evade_direction:=Vector3.ZERO
const PANELS={"inventory":0,"home":1,"shop":2,"star_map":3}
var bindings=InputBindings.new()
var save_path:="user://nautilus.yaml"
var game=NautilusBridge.new()
var view=WorldView.new()
var hud=HUD.new()
var performance_panel=PerformancePanel.new()
var active_planet:=-1
var inventory_revision_seen:int=-1
var refresh_perf:Dictionary={}
var pending:Array[int]=[]
var ready_to_play:=false
const SAVE_INTERVAL_MS:=3000
const SAVE_BATCH_MS:=500
var next_save_ms:=0
var capture:=false

static func data_root()->String:
	# 导出后 C++ 的文件系统读取 exe 旁的数据目录；编辑器工程使用构建时复制的模板。
	return ProjectSettings.globalize_path("res://data") if OS.has_feature("editor") else OS.get_executable_path().get_base_dir().path_join("data")

func _ready()->void:
	var window:=get_window()
	if DisplayServer.get_name()!="headless":
		var area:=DisplayServer.screen_get_usable_rect(window.current_screen)
		if area.has_area() and window.mode==Window.MODE_WINDOWED:
			var frame:=window.get_size_with_decorations()-window.size
			var restored:Vector2i=window_layout.saved_size("game",window.size,window.min_size,area.size-frame)
			if window.size!=restored:
				window.size=restored
				window.move_to_center()
		window_layout.track(window,"game")
	if not bindings.load_defaults("res://input/defaults.yaml") or not gestures.load_config("res://input_behavior.yaml"):
		push_error("缺少或无效的公共输入配置")
		return
	view.lock_range_m=gestures.lock_range_m
	view.camera_look_up_deg=gestures.camera_look_up_deg
	add_child(view)
	add_child(hud)
	hud.add_child(performance_panel)
	hud.add_child(reticle)
	tuning.game_scene=self
	add_child(tuning)
	get_window().focus_exited.connect(release_input)
	CursorStyle.install()
	CursorStyle.mark_buttons(hud)
	CursorStyle.mark_buttons(tuning)
	hud.settings.config=bindings
	hud.settings_requested.connect(open_settings)
	hud.settings.closed.connect(func():bindings.clear();hud.settings_overlay.hide())
	hud.setup_preview(view.art)
	hud.intro.home_requested.connect(new_home)
	hud.intro.continue_requested.connect(continue_game)
	hud.action_requested.connect(func(action):pending.append(action))
	hud.homestead.command.connect(home_command)
	hud.bag.equip_requested.connect(func(id,slot):change_equipment(game.equip_item(id,slot)))
	hud.bag.unequip_requested.connect(func(slot,bag,cell):change_equipment(game.unequip_slot(slot,bag,cell)))
	hud.bag.move_requested.connect(func(id,bag,cell):change_equipment(game.move_item(id,bag,cell)))
	hud.bag.rename_requested.connect(func(bag,name_text):change_equipment(game.rename_bag(bag,name_text)))
	hud.bag.rename_started.connect(release_input)
	hud.quickbar.inventory=hud.bag
	hud.quickbar.bind_requested.connect(func(slot,gear):change_equipment(game.bind_quickslot(slot,gear)))
	hud.quickbar.swap_requested.connect(func(first,second):change_equipment(game.swap_quickslots(first,second)))
	hud.travel_requested.connect(travel)
	hud.show_start(FileAccess.file_exists(save_path))

func continue_game()->void:
	# 等玩家选择继续后再读档，停留在启动菜单时不推进模拟或写入存档。
	var data:=FileAccess.get_file_as_bytes(save_path)
	var overrides:Variant=tuning.DATA.decode(data)
	var root:String=tuning.prepare_start(overrides.get("base",{}),overrides.get("creation",{})) if overrides is Dictionary else ""
	if root!="" and game.start(root,42,1)==0 and game.restore_data(tuning.DATA.progress(data))==0:
		enter_world()
	else:
		game=NautilusBridge.new()
		hud.intro.title.text="存档读取失败，请检查存档或创建新家园。"

func new_home(seed:int,style:int)->void:
	var root:String=tuning.prepare_start(tuning.next_defaults())
	var result:int=game.start(root,seed,style,int(seed)+2,true) if root!="" else ERR_CANT_OPEN
	if result!=0:
		hud.notice("创建星球失败：%s" % result)
		return
	if save_game():
		enter_world()
	else:
		game=NautilusBridge.new()

func enter_world()->void:
	next_save_ms=Time.get_ticks_msec()+SAVE_INTERVAL_MS
	hud.intro.hide()
	ready_to_play=true
	tuning.reapply()
	refresh(true)
	hud.feedback.hide()

func home_command(method:String,args:Array)->void:
	var result:int=game.callv(method,args)
	if result!=0:
		var errors:={7:"需要当前星球的建造权限",9:"请靠近对应设施或家园工作台",10:"所需物品不足",11:"容器空间不足",12:"设施正在使用或存有物品",13:"尚未完成",14:"生命值已满",15:"此处无法放置"}
		hud.notice(errors.get(result,"操作失败（%d）"%result))
		return
	if method=="place_building":hud.homestead.stop_preview()
	hud.homestead.next_update=0
	refresh(false)
	hud.notice("操作完成")
	request_save()

func placing_home()->bool:
	return hud.panel.visible and hud.tabs.current_tab==1 and hud.homestead.previewing and not hud.settings.visible

func release_mouse()->void:
	view.set_bow_aim(false)
	reticle.hide()
	for key in bindings.held.keys():
		if aim_action!="" and bindings.held[key]==aim_action:bindings.up(key)
	if ready_to_play and (gestures.attack_key!="" or int(game.frame_snapshot().attack.stage)==1):game.pause_input()
	for command in [3,20,22,23,29,30,31,32]:
		while command in pending:pending.erase(command)
	capture=false
	gestures.reset()
	bindings.clear(true)
	Input.mouse_mode=Input.MOUSE_MODE_VISIBLE

func release_input()->void:
	release_mouse()
	pending.clear()
	bindings.clear()
	if ready_to_play: game.pause_input()

func _notification(what:int)->void:
	if what==NOTIFICATION_APPLICATION_FOCUS_OUT and ready_to_play:
		save_game()
	if what==NOTIFICATION_WM_CLOSE_REQUEST and ready_to_play: save_game()

func _exit_tree()->void:
	window_layout.save()

func allows_world_input()->bool:
	return not hud.settings.visible and (not hud.panel.visible or hud.tabs.current_tab==0)

func open_settings()->void:
	release_input()
	hud.settings_overlay.show()
	hud.settings.open()

func dispatch_action(action:String, key:String, repeated:bool)->bool:
	if action=="settings":
		if not repeated:open_settings()
		return true
	if PANELS.has(action):
		if not repeated:
			if PANELS[action]==0:release_mouse()
			else:release_input()
			hud.show_tab(PANELS[action])
			if hud.panel.visible:
				refresh_inventory(true)
				hud.set_planets(game.planets())
		return true
	if action in ["overview","surface_view"]:
		if not repeated:
			release_mouse()
			if hud.tabs.current_tab!=0:hud.panel.hide()
			if action=="overview":view.overview()
			else:view.wanted=WorldView.HOME_DISTANCE
		return true
	if action.begins_with("quickslot_"):
		if not repeated and not hud.panel.visible and view.distance<60:
			pending.append(24+int(action.trim_prefix("quickslot_"))-1)
		return true
	if not allows_world_input() and not (placing_home() and action in DIRECTIONS):return false
	if action=="lock_on":
		if not repeated and view.distance<60:view.toggle_lock()
		return true
	if action in DIRECTIONS:
		if not repeated and not bindings.held.has(key):
			var was_held:bool=bindings.pressed(action)
			bindings.down(key)
			if not was_held:
				if not placing_home() and action!="walk_forward" and gestures.direction_pressed(action,Time.get_ticks_msec()) and view.distance<60 and not bindings.pressed("dodge"):
					queue_evade(21,direction_for(action))
				# 翻滚键先于方向键、且尚未提交固定步时，补全本次翻滚方向。
				if bindings.pressed("dodge") and 18 in pending and evade_direction==Vector3.ZERO:
					evade_direction=movement_direction()
		return true
	if action=="dodge":
		if not repeated and not bindings.held.has(key) and view.distance<60:
			bindings.down(key)
			queue_evade(18,movement_direction())
		return true
	if action in ["primary_action","secondary_action"]:
		if action=="primary_action" and not repeated and not hud.panel.visible and view.distance<60 and game.construction_tool_equipped():
			release_input()
			hud.show_tab(1)
			return true
		if not repeated:
			var was_held:bool=bindings.pressed(action)
			bindings.down(key)
			var binding:Dictionary=primary_binding if action=="primary_action" else secondary_binding
			if not was_held and view.distance<60 and not hud.panel.visible:
				if int(binding.get("kind",0))==1:
					if bool(binding.get("info",{}).get("projectile",false)) and aim_action!="" and not bindings.pressed(aim_action):return true
					if gestures.attack_pressed(key,action=="secondary_action"):pending.append(30 if action=="secondary_action" else 22)
				elif int(binding.get("kind",0))==3:view.set_bow_aim(true)
		return true
	if action=="jump":
		# 地面松键起跳，空中再按触发第二跳；多个绑定共享同一次按压。
		if not repeated and not bindings.held.has(key) and view.distance<60:
			if not bindings.pressed("jump"):pending.append(28)
			bindings.down(key)
		return true
	if action in MOTION:
		if not repeated:
			bindings.down(key)
		return true
	if COMMANDS.has(action):
		if not repeated:pending.append(COMMANDS[action])
		return true
	return false

func queue_evade(action:int,direction:Vector3)->void:
	# 同一固定步最多发送一个闪避方向，取消未释放的蓄力和本帧攻击意图。
	if 18 in pending or 21 in pending:return
	gestures.cancel_attack()
	for command in [3,20,22,23,29,30,31,32]:
		while command in pending:pending.erase(command)
	evade_direction=direction
	pending.append(action)

func release_key(key:String)->void:
	var action:String=bindings.held.get(key,"")
	bindings.up(key)
	if action==aim_action and aim_action!="" and not bindings.pressed(action):
		view.set_bow_aim(false)
		reticle.hide()
		if gestures.attack_key!="":
			gestures.cancel_attack()
			pending.erase(22);pending.erase(30)
			game.pause_input()
	if action=="jump" and not bindings.pressed("jump") and ready_to_play and allows_world_input() and view.distance<60:
		pending.append(4)
	if key==gestures.attack_key:
		var attack:int=gestures.attack_released(key)
		if attack>0 and ready_to_play and allows_world_input() and view.distance<60:
			pending.append(attack)

func direction_for(action:String)->Vector3:
	var forward:Vector3=view.camera_forward()
	var right:=forward.cross(view.up_before)
	match action:
		"walk_forward":return forward.normalized()
		"walk_back":return -forward.normalized()
		"move_left":return -right.normalized()
		"move_right":return right.normalized()
	return Vector3.ZERO

func _input(event:InputEvent)->void:
	if not hud.settings.visible and event is InputEventKey and event.pressed and not event.echo:
		if event.physical_keycode==KEY_F8:
			if tuning.visible:tuning.hide()
			else:
				tuning.open_panel()
			get_viewport().set_input_as_handled()
			return
	if hud.settings.visible:
		if hud.settings.handle(event):get_viewport().set_input_as_handled()
		return
	var key:String=bindings.token(event)
	if not key.is_empty() and not event.is_pressed():
		release_key(key)
	if not ready_to_play:
		if event is InputEventKey and event.pressed and not event.echo and bindings.action_for(key)=="settings":
			open_settings()
			get_viewport().set_input_as_handled()
		return
	# 锁定后的鼠标位于屏幕中央，先分发按键，避免被中央的界面控件吞掉。
	if capture and event is InputEventMouseButton and event.pressed and allows_world_input():
		if dispatch_action(bindings.action_for(key),key,false):
			get_viewport().set_input_as_handled()
			return
	if event is InputEventKey:
		# 开发专用固定快捷键，独立于玩家键位配置，避免旧绑定失效。
		if event.physical_keycode==KEY_F7 and event.pressed and not event.echo:
			performance_panel.set_enabled(not performance_panel.visible)
			game.set_profiling(performance_panel.visible)
			get_viewport().set_input_as_handled()
			return
		if event.physical_keycode==KEY_F9 and event.pressed and not event.echo:
			view.set_combat_debug(not view.combat_debug.enabled)
			get_viewport().set_input_as_handled()
			return
		if hud.bag.rename_edit.has_focus():
			if event.physical_keycode==KEY_ESCAPE and event.pressed:
				hud.bag.cancel_rename()
				get_viewport().set_input_as_handled()
			return
		if event.physical_keycode==KEY_ESCAPE and event.pressed and not event.echo:
			if not capture:hud.panel.hide()
			release_mouse()
			get_viewport().set_input_as_handled()
			return
		# 键盘优先于背包焦点；按键释放始终清理持续动作。
		var action:String=bindings.action_for(key)
		if event.pressed and dispatch_action(action,key,event.echo):get_viewport().set_input_as_handled()
		elif not event.pressed and not action.is_empty():get_viewport().set_input_as_handled()

func _unhandled_input(event:InputEvent)->void:
	if not ready_to_play or not allows_world_input():return
	if event is InputEventMouseMotion and capture:view.rotate_view(event.relative)
	if event is InputEventMouseButton and event.pressed:
		if event.button_index==MOUSE_BUTTON_WHEEL_UP:view.zoom(.82);return
		if event.button_index==MOUSE_BUTTON_WHEEL_DOWN:view.zoom(1/.82);return
		if not capture and event.button_index in [MOUSE_BUTTON_LEFT,MOUSE_BUTTON_RIGHT,MOUSE_BUTTON_MIDDLE]:
			var id:int=view.pick_star(event.position) if event.button_index==MOUSE_BUTTON_LEFT else 0
			if id:
				hud.show_tab(3)
				hud.set_planets(game.planets())
				for i in hud.worlds.size():
					if hud.worlds[i].id==id:hud.select_planet(i)
				return
			capture=true
			Input.mouse_mode=Input.MOUSE_MODE_CAPTURED
			var key:String=bindings.token(event)
			dispatch_action(bindings.action_for(key),key,false)

func movement_direction() -> Vector3:
	var forward:Vector3=view.camera_forward()
	var right:=forward.cross(view.up_before)
	var x:=int(bindings.pressed("move_right"))-int(bindings.pressed("move_left"))
	var z:=int(bindings.pressed("walk_forward"))-int(bindings.pressed("walk_back"))
	return (right*x+forward*z).normalized()

func _physics_process(delta:float)->void:
	if not ready_to_play:return
	var movement:=Vector3.ZERO
	var facing:=Vector3.ZERO
	var flags:=0
	if get_window().has_focus() and allows_world_input():
		if bool(primary_binding.get("info",{}).get("projectile",false)) or bool(secondary_binding.get("info",{}).get("projectile",false)):
			var center:=get_viewport().get_visible_rect().get_center()
			if view.lock_target>=0:
				var origin:Vector3=view.actors[0].global_position+view.up_before*1.3
				game.set_aim_ray(origin,origin.direction_to(view.lock_marker.global_position))
			else:
				game.set_aim_ray(view.camera.project_ray_origin(center),view.camera.project_ray_normal(center))
		movement=movement_direction()
		var sprint:bool=bindings.pressed("sprint") and movement!=Vector3.ZERO and not view.bow_aim
		flags=int(sprint) | (int(bindings.pressed("crouch"))<<1) | (int(bindings.pressed("secondary_action"))<<2) | (int(bindings.pressed("primary_action"))<<5) | (int(view.bow_aim)<<4) | (int(bindings.pressed("jump"))<<3)
		facing=view.lock_facing() if view.lock_target>=0 and not sprint else movement
		if view.bow_aim and view.lock_target<0:facing=(-view.camera.global_basis.z).slide(view.up_before).normalized()
	if get_window().has_focus() and placing_home():
		movement=movement_direction()
		facing=movement
	for action in pending:
		var locked_id:int=view.lock_id if action in [3,20,22,29,30,32] and view.lock_target>=0 else 0
		var result:int=game.submit_motion(evade_direction if action in [18,21] else movement,facing,flags,action,locked_id)
		if result!=0:hud.notice("操作失败：%d"%result)
	pending.clear()
	game.submit_motion(movement,facing,flags,0,0)
	game.set_focus_actor(view.lock_id if view.lock_target>=0 else 0)
	if performance_panel.visible:game.set_profiling(true)
	var steps:int=game.advance(delta*1000)
	if steps<0:
		ready_to_play=false
		hud.notice("模拟失败：%d"%steps)
	elif steps>0:
		refresh(false,steps*.02)
		if performance_panel.visible:performance_panel.sample(game.performance(),delta,game.lod(),view.animation_budget.stats(),refresh_perf)
	# 攻击、移动等输入只随周期保存，避免连续战斗反复编码整个宇宙。
	if steps>=0 and Time.get_ticks_msec()>=next_save_ms:
		save_game()

func request_save()->void:
	# 从首笔家园或背包操作开始合并，后续操作不会推迟截止时间。
	next_save_ms=mini(next_save_ms,Time.get_ticks_msec()+SAVE_BATCH_MS)

func change_equipment(result:int)->void:
	if result!=0:
		hud.notice("背包操作失败：%d"%result)
		return
	refresh(false)
	request_save()

func refresh_inventory(force:bool=false)->void:
	var revision:int=game.inventory_revision()
	if revision<0 or (bool(view.render_config.get("incremental_ui",true)) and not force and revision==inventory_revision_seen):return
	var data:Dictionary=game.inventory()
	if data.is_empty():return
	hud.bag.draw_inventory(data)
	inventory_revision_seen=revision

func refresh(force:bool,dt:float=.02,keep_camera:bool=false)->void:
	var snapshot_start:int=Time.get_ticks_usec()
	var state:Dictionary=game.snapshot() if force or view.combat_debug.enabled or not bool(view.render_config.get("packed_snapshot",true)) else game.frame_snapshot()
	if state.is_empty():return
	if active_planet!=state.planet_id and state.has("actor_ids"):state=game.snapshot()
	var snapshot_ms:float=float(Time.get_ticks_usec()-snapshot_start)/1000.0
	primary_binding=state.get("primary_binding",{})
	secondary_binding=state.get("secondary_binding",{})
	aim_action="primary_action" if int(primary_binding.get("kind",0))==3 else ("secondary_action" if int(secondary_binding.get("kind",0))==3 else "")
	var guard_held:bool=(int(primary_binding.get("kind",0))==2 and bindings.pressed("primary_action")) or (int(secondary_binding.get("kind",0))==2 and bindings.pressed("secondary_action"))
	if aim_action=="" or guard_held or state.dodge_phase>=0 or state.quickbar.phase>=0:
		view.set_bow_aim(false)
	elif get_window().has_focus() and allows_world_input() and not hud.panel.visible and view.distance<60:
		view.set_bow_aim(bindings.pressed(aim_action))
	reticle.update_aim(view.bow_aim,state.attack)
	if force or active_planet!=state.planet_id:
		inventory_revision_seen=-1
		var planets:Array=game.planets()
		view.rebuild(state,game.terrain(),game.scenery(),planets,keep_camera and active_planet==state.planet_id)
		var lod:Dictionary=game.lod()
		view.animation_budget.configure(lod.get("animation",{}))
		# 隐藏骨骼采样器已就绪；回调只读传入数据，不再访问游戏 API。
		if game.set_pose_sampler(view.sample_combat_pose)!=0:
			push_error("注册武器扫掠失败");ready_to_play=false;return
		hud.set_planets(planets)
		active_planet=state.planet_id
	# 事件只在本次刷新消费，旅行/读档重建会清理旧星球反馈。
	var impacts:Array=game.read_impacts()
	view.draw_state(state,dt,impacts)
	reticle.position=Vector2.ZERO
	if view.bow_aim and view.lock_target>=0:
		var point:Vector3=view.lock_marker.global_position
		if view.camera.is_position_in_frustum(point):
			reticle.position=view.camera.unproject_position(point)-reticle.size*0.5
		else:reticle.hide()
	view.refresh_facility_visuals(game,state)
	var hud_start:int=Time.get_ticks_usec()
	hud.draw_state(state)
	for impact:Dictionary in impacts:
		if int(impact.target_id)==int(state.actors[0].id) and (int(impact.flags)&1)!=0:
			hud.notice("完美格挡" if (int(impact.flags)&128)!=0 else "格挡成功 · 损失 %.1f 点生命"%float(impact.damage))
	hud.quickbar.visible=view.distance<60 and not hud.intro.visible and not hud.settings.visible and (not hud.panel.visible or hud.tabs.current_tab==0)
	if hud.quickbar.visible:
		hud.quickbar.render(state.quickbar,bool(state.guard_capable),bindings.current,hud.panel.visible)
	if hud.panel.visible and hud.tabs.current_tab==0:refresh_inventory()
	if hud.panel.visible and hud.tabs.current_tab==1:
		hud.homestead.draw_home(game,state)
	if placing_home():
		var kind:int=hud.homestead.selected(hud.homestead.build_kind)
		var preview:Dictionary=game.building_preview(kind,hud.homestead.rotation_rad)
		view.show_placement(kind,state.style,preview)
		hud.homestead.draw_preview(bool(preview.get("allowed",false)))
	elif view.ghost_kind>=0:
		view.show_placement(0,state.style,{})
	refresh_perf=view.view_perf.duplicate()
	refresh_perf["snapshot_ms"]=snapshot_ms
	refresh_perf["hud_ms"]=float(Time.get_ticks_usec()-hud_start)/1000.0

func travel(id:int,action:int)->void:
	release_input()
	var before:PackedByteArray=game.save_data()
	if before.is_empty():
		hud.notice("无法生成旅行前存档")
		return
	var result:int=game.travel(id,action)
	if result==0:
		tuning.reapply()
		if not save_game():
			game.restore_data(before)
			tuning.reapply()
			refresh(true)
			return
		hud.panel.hide()
		refresh(true)
	hud.notice("抵达星球" if result==0 else "旅行请求失败：%s"%result)

func save_game()->bool:
	# 失败也按周期重试，避免每个物理帧重写。空快照不能覆盖有效存档。
	next_save_ms=Time.get_ticks_msec()+SAVE_INTERVAL_MS
	var progress:PackedByteArray=game.save_data()
	if progress.is_empty():
		hud.notice("生成存档失败")
		return false
	var data:PackedByteArray=tuning.DATA.encode(progress,tuning.save_config())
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
