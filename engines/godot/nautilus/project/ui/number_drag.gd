extends Button
signal released_value

# 类型由字段语义决定，坐标中的 0 和倍率中的 1 都可以拖成小数。
const EXACT_FIELDS=["schema_version","generator_version","kind","seed","required_flags","excluded_flags","max_owned_planets"]
const INTEGER_FIELDS=[
	"priority","wood","stone","wood_nodes","weight","duration_min_s","duration_max_s","max_stack",
	"merchant_berries","merchant_seeds","player_gold","merchant_gold","home_type_id","style","scenery_stride","min_planet_distance",
	"sector_radius","sector_size","min_planets_per_sector","max_planets_per_sector","sweep_substeps",
	"debug_sample_limit","trail_max_samples","max_effects_per_update","pool_limit","max_far_updates",
	"max_defer_steps","near_hz","far_hz"
]
const SIMULATION_FREQUENCIES=[1,2,5,10,25,50]
var edit:LineEdit
var key:String
var picker:OptionButton
var dragging:=false
var start_value:=0.0
var start_integer:=0
var integer_step:=0
var pixels:=0.0
var parts:=PackedStringArray()
var axis:=-1
var pointer_start:=Vector2.ZERO
var previous_mode:=Input.MOUSE_MODE_VISIBLE

static func numeric(raw:String)->bool:
	return raw.is_valid_float() and is_finite(raw.to_float())

static func components(raw:String)->PackedStringArray:
	if not raw.begins_with("[") or not raw.ends_with("]"):return []
	var tokens:=raw.substr(1,raw.length()-2).split(",")
	for token in tokens:
		if not numeric(token.strip_edges()):return []
	return tokens

static func supports(field:String,raw:String)->bool:
	return field not in EXACT_FIELDS and (numeric(raw) or not components(raw).is_empty())

func configure(field:String,input:LineEdit,line:HBoxContainer,is_array:bool)->void:
	key=field
	edit=input
	if key=="sector_size":
		integer_step=4
	elif key in INTEGER_FIELDS or key.ends_with("_count") or key.ends_with("_slots") or key.ends_with("_weight_g") or key.ends_with("_price_minor") or key.begins_with("starter_") or key.begins_with("wild_") or simulation_frequency():
		integer_step=1
	if is_array:
		picker=OptionButton.new()
		picker.tooltip_text="选择要拖动的数组分量"
		line.add_child(picker)
		edit.text_changed.connect(update_picker)
		update_picker(edit.text)
	line.add_child(self)

func simulation_frequency()->bool:
	return key.ends_with("decision_hz") or key.ends_with("perception_hz") or key=="far_motion_hz"

func update_picker(raw:String)->void:
	if dragging:return
	var count:=components(raw).size()
	# 闪避曲线的首尾点由加载器固定为 0 和 1。
	var first:=1 if key=="dodge_curve" else 0
	var end:=count-first
	var old:=picker.get_selected_id()
	if picker.item_count!=maxi(0,end-first):
		picker.clear()
		for index in range(first,end):
			picker.add_item("[%d]"%index,index)
		if picker.item_count:picker.select(clampi(old-first,0,picker.item_count-1))
	disabled=picker.item_count==0

func _ready()->void:
	text="↔ 拖动"
	tooltip_text="按住左键左右拖动，右侧可直接输入数值。"
	mouse_default_cursor_shape=Control.CURSOR_HSIZE
	focus_mode=Control.FOCUS_NONE
	set_process_input(false)
	get_window().focus_exited.connect(stop_drag)
	get_window().visibility_changed.connect(stop_drag)

func _gui_input(event:InputEvent)->void:
	if event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT and event.pressed:
		var raw:=edit.text
		if picker:
			parts=components(raw)
			axis=picker.get_selected_id()
			if axis<0 or axis>=parts.size():return
			raw=parts[axis].strip_edges()
		if not numeric(raw):return
		if integer_step:
			if not raw.is_valid_int():return
			start_integer=raw.to_int()
		start_value=raw.to_float()
		pixels=0
		pointer_start=get_viewport().get_mouse_position()
		previous_mode=Input.mouse_mode
		dragging=true
		set_process_input(true)
		Input.mouse_mode=Input.MOUSE_MODE_CAPTURED
		accept_event()

func _input(event:InputEvent)->void:
	if not dragging:return
	if event is InputEventMouseMotion:
		pixels+=event.screen_relative.x
		var next:=drag_value()
		if picker:
			var token:=parts[axis]
			parts[axis]=token.replace(token.strip_edges(),next)
			next="["+ ",".join(parts)+"]"
		if next!=edit.text:
			edit.text=next
			edit.text_changed.emit(next)
	elif event is InputEventMouseButton and event.button_index==MOUSE_BUTTON_LEFT and not event.pressed:
		stop_drag()
		get_viewport().warp_mouse(pointer_start)
		released_value.emit()
	else:return
	get_viewport().set_input_as_handled()

func drag_value()->String:
	if simulation_frequency():
		var index:=SIMULATION_FREQUENCIES.find(start_integer)
		return str(SIMULATION_FREQUENCIES[clampi(index+roundi(pixels/8),0,SIMULATION_FREQUENCIES.size()-1)])
	if integer_step:return str(start_integer+roundi(pixels/8)*integer_step)
	return String.num(start_value+pixels*maxf(0.005,absf(start_value)*0.002),12)

func stop_drag()->void:
	if not dragging:return
	dragging=false
	set_process_input(false)
	Input.mouse_mode=previous_mode

func _exit_tree()->void:
	stop_drag()
