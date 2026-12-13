extends RefCounted
# 物理键协议与浏览器保持一致；只保存被游戏接受的按下事件，避免 UI 按键泄漏。
const NAMED={"ArrowUp":KEY_UP,"ArrowDown":KEY_DOWN,"ArrowLeft":KEY_LEFT,"ArrowRight":KEY_RIGHT,"Shift":KEY_SHIFT,"Ctrl":KEY_CTRL,"Alt":KEY_ALT,"Space":KEY_SPACE,"Tab":KEY_TAB,"Home":KEY_HOME,"End":KEY_END,"PageUp":KEY_PAGEUP,"PageDown":KEY_PAGEDOWN,"Insert":KEY_INSERT,"Delete":KEY_DELETE,"Backspace":KEY_BACKSPACE,"Minus":KEY_MINUS,"Equal":KEY_EQUAL,"BracketLeft":KEY_BRACKETLEFT,"BracketRight":KEY_BRACKETRIGHT,"Backslash":KEY_BACKSLASH,"Semicolon":KEY_SEMICOLON,"Quote":KEY_APOSTROPHE,"Comma":KEY_COMMA,"Period":KEY_PERIOD,"Slash":KEY_SLASH,"Backquote":KEY_QUOTELEFT}
const MOUSE={"MouseLeft":MOUSE_BUTTON_LEFT,"MouseRight":MOUSE_BUTTON_RIGHT,"MouseMiddle":MOUSE_BUTTON_MIDDLE,"MouseBack":MOUSE_BUTTON_XBUTTON1,"MouseForward":MOUSE_BUTTON_XBUTTON2}
var defaults:Dictionary={}
var labels:Dictionary={}
var current:Dictionary={}
var held:Dictionary={}
var path:="user://input_bindings.yaml"
var warning:=""

static func parse(raw:String)->Variant:
	var lines:=PackedStringArray()
	for line in raw.split("\n"):
		if not line.strip_edges().begins_with("#"):lines.append(line)
	return JSON.parse_string("\n".join(lines))

static func code(key:String)->int:
	if NAMED.has(key):return NAMED[key]
	if key.length()==4 and key.begins_with("Key") and key.unicode_at(3)>=65 and key.unicode_at(3)<=90:return key.unicode_at(3)
	if key.length()==6 and key.begins_with("Digit") and key.unicode_at(5)>=48 and key.unicode_at(5)<=57:return key.unicode_at(5)
	if key.begins_with("F") and key.substr(1).is_valid_int():
		var n:=key.substr(1).to_int()
		if n>=1 and n<=12 and key=="F"+str(n):return KEY_F1+n-1
	return 0

static func token(event:InputEvent)->String:
	if event is InputEventMouseButton:
		for key in MOUSE:
			if MOUSE[key]==event.button_index:return key
	if event is InputEventKey:
		var c:int=event.physical_keycode
		for key in NAMED:
			if NAMED[key]==c:return key
		if c>=KEY_A and c<=KEY_Z:return "Key"+String.chr(c)
		if c>=KEY_0 and c<=KEY_9:return "Digit"+String.chr(c)
		if c>=KEY_F1 and c<=KEY_F12:return "F"+str(c-KEY_F1+1)
	return ""

static func valid_key(key:Variant)->bool:
	return key is String and (MOUSE.has(key) or code(key)!=0)

func valid(value:Variant)->bool:
	if not value is Dictionary or value.size()!=defaults.size():return false
	var seen:Dictionary={}
	for action in defaults:
		if not value.has(action) or not value[action] is Array or value[action].size()>2:return false
		for key in value[action]:
			if not valid_key(key) or seen.has(key):return false
			seen[key]=true
	return true

func load_defaults(file:String)->bool:
	var data:Variant=parse(FileAccess.get_file_as_string(file))
	if not data is Dictionary or data.is_empty():return false
	for action in data:
		defaults[action]=data[action].keys
		labels[action]=data[action].label
	if not valid(defaults):return false
	current=defaults.duplicate(true)
	if FileAccess.file_exists(path):
		var user:Variant=parse(FileAccess.get_file_as_string(path))
		# 新动作采用尚未被玩家占用的默认键，保留已有自定义键和主动解绑的动作。
		if user is Dictionary:
			for action in user.keys():
				if not defaults.has(action):user.erase(action)
			var used:Array=[]
			for keys in user.values():
				if keys is Array:used.append_array(keys)
			for action in defaults:
				if user.has(action):continue
				user[action]=[]
				for key in defaults[action]:
					if key not in used:
						user[action].append(key)
						used.append(key)
		if valid(user):current=user
		else:warning="个人键位无效，已使用默认值"
	apply()
	return true

func apply()->void:
	clear()
	for action in current:
		if not InputMap.has_action(action):InputMap.add_action(action)
		InputMap.action_erase_events(action)
		for key in current[action]:
			var event:InputEvent
			if MOUSE.has(key):
				var mouse:=InputEventMouseButton.new()
				mouse.button_index=MOUSE[key]
				event=mouse
			else:
				var keyboard:=InputEventKey.new()
				keyboard.physical_keycode=code(key)
				event=keyboard
			InputMap.action_add_event(action,event)

func action_for(key:String)->String:
	for action in current:
		if key in current[action]:return action
	return ""

func assign(draft:Dictionary,action:String,index:int,key:String,replace:bool=false)->Dictionary:
	if not valid_key(key):return {}
	var next:=draft.duplicate(true)
	for owner in next:
		if key in next[owner]:
			if owner==action:
				# 同一动作的两个槽互换，不误删原有备用键。
				var previous:int=next[action].find(key)
				if index<next[action].size():
					next[action][previous]=next[action][index]
					next[action][index]=key
				return next
			if not replace:return {}
			next[owner].erase(key)
	if index<next[action].size():next[action][index]=key
	else:next[action].append(key)
	return next

func down(key:String)->String:
	var action:=action_for(key)
	if not action.is_empty():held[key]=action
	return action

func up(key:String)->void:
	held.erase(key)

func pressed(action:String)->bool:
	return action in held.values()

func clear(mouse_only:bool=false)->void:
	if not mouse_only:held.clear()
	else:
		for key in held.keys():
			if MOUSE.has(key):held.erase(key)

func save(value:Dictionary)->bool:
	if not valid(value):return false
	var file:=FileAccess.open(path+".tmp",FileAccess.WRITE)
	if file==null:return false
	file.store_string(JSON.stringify(value,"  "))
	file.flush()
	var ok:=file.get_error()==OK
	file.close()
	if not ok or DirAccess.rename_absolute(path+".tmp",path)!=OK:return false
	current=value.duplicate(true)
	apply()
	return true
