extends VBoxContainer

signal operation_requested(action:int,target:int,rights:int)

var summary:=Label.new()
var target_input:=LineEdit.new()
var rights:=SpinBox.new()
var snapshot:Dictionary={}

func _ready()->void:
	add_child(summary)
	var row:=HBoxContainer.new()
	add_child(row)
	target_input.placeholder_text="玩家ID/组织ID"
	row.add_child(target_input)
	rights.min_value=0
	rights.max_value=127
	rights.value=27
	rights.tooltip_text="查看1 存入2 取出4 使用8 领取16 拆除32 管理64"
	row.add_child(rights)
	for entry in [[1,"创建组织"],[2,"邀请"],[3,"接受"],[4,"离开"],[5,"成员权限"]]:
		var button:=Button.new()
		button.text=entry[1]
		button.focus_mode=Control.FOCUS_NONE
		button.pressed.connect(request_operation.bind(int(entry[0])))
		row.add_child(button)

func refresh(organization:Dictionary)->void:
	snapshot=organization
	summary.text="组织 %d · 权限 %d · 邀请 %d"%[int(organization.get("id",0)),int(organization.get("rights",0)),int(organization.get("invite",0))]

func request_operation(action:int)->void:
	var target:=target_input.text.to_int()
	if action==3:target=int(snapshot.get("invite",target))
	operation_requested.emit(action,target,int(rights.value))
