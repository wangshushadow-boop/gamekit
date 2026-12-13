extends RefCounted

const Bindings=preload("res://input/bindings.gd")
const Jump=preload("res://jump_preparation.gd")
const Models=preload("res://models.gd")
var rebuild:=false
var error:=""

# 非地表期间保留重建标志，直到地表及背包预览都使用这一版配置。
func apply(client,changes:Dictionary)->bool:
	for key:String in changes:
		error=key
		if key=="config/battle.yaml":
			var geometry:Dictionary=client.frame.catalog.battle_geometry(changes[key])
			if geometry.is_empty():return false
			client.view.apply_combat_geometry(geometry)
		elif key=="config/runtime.yaml":
			client.view.animation_budget.configure(client.frame.catalog.lod().animation)
		elif key in preload("res://network/live_rules.gd").CLIENT_FILES:
			var data:Variant=Bindings.parse(changes[key])
			if not data is Dictionary or not apply_file(client,key,data):return false
	error=""
	return true

func apply_file(client,key:String,data:Dictionary)->bool:
	var view=client.view
	match key:
		"input_behavior.yaml":
			if not client.gestures.configure(data):return false
			view.lock_range_m=client.gestures.lock_range_m
			view.camera_look_up_deg=client.gestures.camera_look_up_deg
		"input_defaults.yaml":
			var bindings=client.bindings
			var keys:Dictionary={}
			for action in data:
				if not data[action] is Dictionary or not data[action].get("label") is String:return false
				keys[action]=data[action].get("keys")
			if not bindings.valid(keys):return false
			# 默认值只影响沿用默认设置的玩家，不改写个人键位文件。
			var follow_defaults:bool=bindings.current==bindings.defaults
			bindings.defaults=keys
			for action in data:bindings.labels[action]=data[action].label
			if follow_defaults and bindings.current!=keys:
				bindings.current=keys.duplicate(true)
				bindings.apply()
				client.gestures.reset()
		"movement_visual.yaml":
			if Jump.validate(data).is_empty():return false
			if data==view.movement_visual:return true
			if data.jump_prepare_clip!=view.movement_visual.jump_prepare_clip:return false
			view.movement_visual=data
			rebuild=true
		"render_performance.yaml":
			if data==view.render_config:return true
			if data.size()!=view.render_config.size():return false
			for field in view.render_config:
				if view.render_config[field] is bool:
					if not data.get(field) is bool:return false
				elif not Models.finite_number(data.get(field)):return false
			if data.tile_m<1 or data.mesh_lod_bias<=0 or data.shadow_distance_m<0:return false
			if data.pool_limit<0 or data.pool_limit>1024 or data.pool_limit!=floor(data.pool_limit):return false
			view.render_config=data
			view.arrow_pool.limit=int(data.pool_limit)
			view.feedback.effect_pool.limit=int(data.pool_limit)
			rebuild=true
		"combat_feedback.yaml":
			if not data.get("debug_enabled") is bool:return false
			for field in data:
				if field=="debug_enabled":continue
				if not Models.finite_number(data[field]) or (field!="impact_volume_db" and data[field]<=0):return false
			for field in ["debug_sample_limit","trail_max_samples","particle_count","max_effects_per_update"]:
				if not data.has(field) or data[field]!=floor(data[field]):return false
			if data.debug_sample_limit<8 or data.debug_sample_limit>512:return false
			if data.trail_max_samples<2 or data.trail_max_samples>64:return false
			view.feedback.config.merge(data,true)
			view.set_combat_debug(client.discovery.development and data.debug_enabled)
		"config/presentation.yaml":
			if not apply_presentation(view,data):return false
	return true

func apply_presentation(view,data:Dictionary)->bool:
	if not Models.valid_presentation(data):return false
	var art=view.art
	var baseline:Dictionary=art.source_assets
	var assets:Dictionary=data.assets
	if assets.scene_assets!=baseline.scene_assets or assets.bindings.size()!=baseline.bindings.size():return false
	if data.buildings.size()!=art.building_visuals.size() or not data.buildings.has_all(art.building_visuals.keys()):return false
	if data.equipment.size()!=art.gear_visuals.size():return false
	for index in data.equipment.size():
		var visual:Dictionary=data.equipment[index]
		var old:Dictionary=art.gear_visuals[index]
		if visual.visual!=old.visual or visual.get("role")!=old.get("role") or visual.parts.size()!=old.parts.size():return false
		for i in visual.parts.size():
			if visual.parts[i].get("role")!=old.parts[i].get("role"):return false
	var entries:Dictionary=art.entries.duplicate(true)
	var grips:Array[String]=[]
	if data.equipment!=art.gear_visuals or data.buildings!=art.building_visuals:rebuild=true
	for id:String in assets.bindings:
		if not baseline.bindings.has(id) or not entries.has(id):return false
		var row:Dictionary=assets.bindings[id]
		var source:Dictionary=baseline.bindings[id]
		if row.asset_id!=source.asset_id or row.get("animations")!=source.get("animations"):return false
		if row.has("rig")!=source.has("rig"):return false
		var entry:Dictionary=entries[id]
		if entry.height!=row.height_m or entry.rotation!=row.rotation_rad:rebuild=true
		entry.height=row.height_m
		entry.rotation=row.rotation_rad
		if row.has("rig"):
			if row.rig.size()!=source.rig.size():return false
			if row.rig.grip_offset_m!=entry.rig.grip_offset_m or row.rig.grip_quaternion!=entry.rig.grip_quaternion:
				grips.append(id)
			for field in row.rig:
				if field in ["grip_offset_m","grip_quaternion"]:entry.rig[field]=row.rig[field]
				elif row.rig[field]!=source.rig.get(field):return false
	art.entries=entries
	art.gear_visuals=data.equipment
	art.building_visuals=data.buildings
	if rebuild:art.offsets.clear()
	elif not grips.is_empty():
		for id in grips:art.update_grip(view.get_tree(),id)
		view.weapon_sweep.clear_debug()
	return true
