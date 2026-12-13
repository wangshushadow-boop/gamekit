extends PanelContainer
# 通用按键设置面板：修改草稿，保存后一次性替换实际绑定。
signal closed
var config
var draft:Dictionary={}
var capture_action:=""
var capture_slot:=0
var conflict_key:=""
var status:=Label.new()
var rows:=VBoxContainer.new()
var transfer:=TextEdit.new()

func _ready()->void:
	var column:=VBoxContainer.new()
	add_child(column)
	var title:=Label.new()
	title.text="按键设置"
	column.add_child(title)
	column.add_child(status)
	var scroll:=ScrollContainer.new()
	scroll.custom_minimum_size=Vector2(0,260)
	scroll.size_flags_vertical=Control.SIZE_EXPAND_FILL
	column.add_child(scroll)
	rows.size_flags_horizontal=Control.SIZE_EXPAND_FILL
	scroll.add_child(rows)
	transfer.custom_minimum_size.y=72
	transfer.placeholder_text="复制或粘贴跨客户端 YAML 配置"
	column.add_child(transfer)
	var bar:=HBoxContainer.new()
	column.add_child(bar)
	button(bar,"导出",func():transfer.text=JSON.stringify(draft,"  "))
	button(bar,"导入",import_text)
	button(bar,"恢复默认",func():draft=config.defaults.duplicate(true);cancel_capture();render())
	button(bar,"取消",close)
	button(bar,"保存应用",save)
	hide()

func button(parent:Control,title:String,handler:Callable)->Button:
	var b:=Button.new()
	b.text=title
	b.pressed.connect(handler)
	parent.add_child(b)
	return b

func open()->void:
	draft=config.current.duplicate(true)
	cancel_capture()
	status.text=config.warning
	transfer.text=""
	render()
	show()
	focus_mode=Control.FOCUS_ALL
	grab_focus()

func close()->void:
	cancel_capture()
	hide()
	closed.emit()

func cancel_capture()->void:
	capture_action=""
	conflict_key=""

func render()->void:
	for child in rows.get_children():
		rows.remove_child(child)
		child.queue_free()
	for action in config.defaults:
		var row:=HBoxContainer.new()
		rows.add_child(row)
		var label:=Label.new()
		label.text=config.labels[action]
		label.size_flags_horizontal=Control.SIZE_EXPAND_FILL
		row.add_child(label)
		for i in 2:
			var b:=button(row,draft[action][i] if i<draft[action].size() else "—",begin_capture.bind(action,i))
			b.custom_minimum_size.x=100
			button(row,"×",remove.bind(action,i))
		button(row,"重置",reset_one.bind(action))

func begin_capture(action:String,index:int)->void:
	capture_action=action
	capture_slot=index
	conflict_key=""
	status.text="请按新键，Esc 取消捕获"

func remove(action:String,index:int)->void:
	cancel_capture()
	if index<draft[action].size():draft[action].remove_at(index)
	render()

func reset_one(action:String)->void:
	cancel_capture()
	var next:=draft.duplicate(true)
	next[action]=[]
	for key in config.defaults[action]:
		next=config.assign(next,action,next[action].size(),key)
		if next.is_empty():
			status.text="默认键被其他动作占用，请先解除冲突"
			return
	draft=next
	render()

func handle(event:InputEvent)->bool:
	if not visible:return false
	if event is InputEventKey and event.pressed and not event.echo and event.physical_keycode==KEY_ESCAPE:
		if capture_action.is_empty():close()
		else:cancel_capture();status.text="已取消绑定"
		return true
	if capture_action.is_empty():return false
	if not (event is InputEventKey or event is InputEventMouseButton) or not event.is_pressed() or event.is_echo():return false
	var key:String=config.token(event)
	if not config.valid_key(key):
		status.text="不支持此按键"
		return true
	var next:Dictionary=config.assign(draft,capture_action,capture_slot,key,conflict_key==key)
	if next.is_empty():
		conflict_key=key
		status.text=key+" 已占用，再按一次确认替换，Esc 取消"
		return true
	draft=next
	cancel_capture()
	status.text="绑定已修改"
	render()
	return true

func import_text()->void:
	var value:Variant=config.parse(transfer.text)
	if not config.valid(value):status.text="配置格式、动作或键位无效";return
	draft=value
	cancel_capture()
	render()
	status.text="已导入，保存后生效"

func save()->void:
	if config.save(draft):close()
	else:status.text="保存失败，原键位未修改"
