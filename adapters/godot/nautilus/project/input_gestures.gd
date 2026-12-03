extends RefCounted
# 输入时间识别独立于 Godot 场景与游戏业务；测试可注入时间，不依赖真实等待。
var double_tap_window_ms:int=250
var lock_range_m:=18.0
var taps:Dictionary={}
var sprinting:bool=false
var attack_key:String=""

func load_config(path:String)->bool:
	var lines:=PackedStringArray()
	for line in FileAccess.get_file_as_string(path).split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	var data:Variant=JSON.parse_string("\n".join(lines))
	if not data is Dictionary or data.size()!=2 or not data.has("lock_range_m") or not (data.lock_range_m is float or data.lock_range_m is int) or float(data.lock_range_m)<=0:return false
	for key in ["double_tap_window_s"]:
		if not data.has(key) or not (data[key] is float or data[key] is int) or float(data[key])<.05 or float(data[key])>1:return false
	lock_range_m=float(data.lock_range_m)
	double_tap_window_ms=roundi(float(data.double_tap_window_s)*1000)
	return true

func direction_pressed(action:String,now_ms:int)->bool:
	var previous:int=int(taps.get(action,-1))
	var double_tap:bool=previous>=0 and now_ms>=previous and now_ms-previous<=double_tap_window_ms
	if double_tap:
		taps.erase(action) # 第三次按下视为新的一组双击
		if action=="walk_forward":sprinting=true
	else:taps[action]=now_ms
	return double_tap

func direction_released(action:String)->void:
	if action=="walk_forward":sprinting=false

func attack_pressed(key:String)->bool:
	if attack_key!="":return false
	attack_key=key
	return true

func attack_released(key:String)->int:
	if key!=attack_key or attack_key=="":return 0
	cancel_attack()
	return 23 # 仅释放意图，轻重击由 C++ 权威时间判断

func cancel_attack()->void:
	attack_key=""

func reset()->void:
	taps.clear()
	sprinting=false
	cancel_attack()
